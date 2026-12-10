#include <linux/device.h>
#include <linux/fs.h>
#include <linux/init.h>
#include <linux/interrupt.h>
#include <linux/io.h>
#include <linux/irqdomain.h>
#include <linux/ktime.h>
#include <linux/module.h>
#include <linux/mutex.h>
#include <linux/of.h>
#include <linux/poll.h>
#include <linux/spinlock.h>
#include <linux/uaccess.h>
#include <linux/version.h>
#include <linux/wait.h>

#include "rotary_event.h"

#define DEVICE_NAME "rotary"
#define GPIO_BASE_ADDR 0xFE200000 /* Raspberry Pi 4 / BCM2711 */
#define GPIO_INTC_NAME "brcm,bcm2711-gpio"
#define CLK_GPIO 23
#define DT_GPIO  24
#define SW_GPIO  25

#define GPFSEL2  0x08
#define GPPUPPDN1 0xE8
#define FSEL_MASK ((7U << 9) | (7U << 12) | (7U << 15))
#define PULL_MASK ((3U << 14) | (3U << 16) | (3U << 18))
#define PULL_UP ((1U << 14) | (1U << 16) | (1U << 18))

#define QUEUE_SIZE 64
#define ROTATION_DEBOUNCE_NS (3ULL * NSEC_PER_MSEC)
#define SW_DEBOUNCE_NS  (30ULL * NSEC_PER_MSEC)

static bool clk_first_is_cw = true;
module_param(clk_first_is_cw, bool, 0644);
module_param_named(dt_high_is_cw, clk_first_is_cw, bool, 0644);
MODULE_PARM_DESC(clk_first_is_cw, "Whether a CLK falling edge means clockwise");
MODULE_PARM_DESC(dt_high_is_cw, "Legacy alias for clk_first_is_cw");

static u8 __iomem *gpio_regs;
static u32 old_fsel;
static u32 old_pull;
static int major;
static struct class *rotary_class;
static struct device *rotary_device;
static int clk_irq = -1;
static int dt_irq = -1;
static int sw_irq = -1;
static int irq_cookie;

static rotary_event_t events[QUEUE_SIZE];
static unsigned int head;
static unsigned int tail;
static unsigned int count;
static u64 last_rotation_ns;
static u64 last_sw_ns;
static DEFINE_SPINLOCK(queue_lock);
static DEFINE_MUTEX(read_lock);
static DECLARE_WAIT_QUEUE_HEAD(read_wait);

static bool queue_has_event(void)
{
    return READ_ONCE(count) != 0;
}

/* Called only from hard IRQ context. The IRQ handler never touches user memory. */
static bool enqueue_event(rotary_event_t event)
{
    if (count == QUEUE_SIZE)
        return false; /* Drop the newest event when the queue is full. */

    events[tail] = event;
    tail = (tail + 1) % QUEUE_SIZE;
    count++;
    return true;
}

/* The measured encoder produces a CLK fall for CW and a DT fall for CCW. */
static irqreturn_t rotation_irq_handler(unsigned int pin)
{
    unsigned long flags;
    u64 now = ktime_get_ns();
    bool queued = false;

    spin_lock_irqsave(&queue_lock, flags);
    if (!last_rotation_ns ||
        now - last_rotation_ns >= ROTATION_DEBOUNCE_NS) {
        bool clockwise = (pin == CLK_GPIO) ==
                         READ_ONCE(clk_first_is_cw);

        last_rotation_ns = now;
        queued = enqueue_event(clockwise ? ROTARY_EVENT_CW :
                                           ROTARY_EVENT_CCW);
    }
    spin_unlock_irqrestore(&queue_lock, flags);

    if (queued)
        wake_up_interruptible(&read_wait);
    return IRQ_HANDLED;
}

static irqreturn_t clk_irq_handler(int irq, void *dev_id)
{
    return rotation_irq_handler(CLK_GPIO);
}

static irqreturn_t dt_irq_handler(int irq, void *dev_id)
{
    return rotation_irq_handler(DT_GPIO);
}

static irqreturn_t sw_irq_handler(int irq, void *dev_id)
{
    unsigned long flags;
    u64 now = ktime_get_ns();
    bool queued = false;

    spin_lock_irqsave(&queue_lock, flags);
    if (!last_sw_ns || now - last_sw_ns >= SW_DEBOUNCE_NS) {
        last_sw_ns = now;
        queued = enqueue_event(ROTARY_EVENT_PRESS);
    }
    spin_unlock_irqrestore(&queue_lock, flags);

    if (queued)
        wake_up_interruptible(&read_wait);
    return IRQ_HANDLED;
}

static ssize_t rotary_read(struct file *file, char __user *buf,
                           size_t len, loff_t *offset)
{
    unsigned long flags;
    rotary_event_t event;
    int ret;

    if (!len)
        return 0;
    if (len < sizeof(event))
        return -EINVAL;

    ret = mutex_lock_interruptible(&read_lock);
    if (ret)
        return ret;

    while (!queue_has_event()) {
        if (file->f_flags & O_NONBLOCK) {
            ret = -EAGAIN;
            goto out_unlock;
        }
        ret = wait_event_interruptible(read_wait, queue_has_event());
        if (ret)
            goto out_unlock;
    }

    spin_lock_irqsave(&queue_lock, flags);
    event = events[head];
    spin_unlock_irqrestore(&queue_lock, flags);

    /* Keep the event in the queue if the user buffer is invalid. */
    if (copy_to_user(buf, &event, sizeof(event))) {
        ret = -EFAULT;
        goto out_unlock;
    }

    spin_lock_irqsave(&queue_lock, flags);
    head = (head + 1) % QUEUE_SIZE;
    count--;
    spin_unlock_irqrestore(&queue_lock, flags);
    ret = sizeof(event);

out_unlock:
    mutex_unlock(&read_lock);
    return ret;
}

static __poll_t rotary_poll(struct file *file, poll_table *wait)
{
    poll_wait(file, &read_wait, wait);
    return queue_has_event() ? EPOLLIN | EPOLLRDNORM : 0;
}

static const struct file_operations rotary_fops = {
    .owner = THIS_MODULE,
    .read = rotary_read,
    .poll = rotary_poll,
};

/* Same GPIO interrupt-domain lookup used by the course button driver. */
static int register_gpio_irq(unsigned int pin, irq_handler_t handler,
                             const char *name)
{
    struct device_node *node;
    struct irq_domain *domain;
    struct irq_fwspec spec = {
        .param_count = 2,
        .param = { pin, IRQ_TYPE_EDGE_FALLING },
    };
    int virq;
    int ret;

    node = of_find_compatible_node(NULL, NULL, GPIO_INTC_NAME);
    if (!node)
        return -ENODEV;
    domain = irq_find_host(node);
    of_node_put(node);
    if (!domain)
        return -ENODEV;

    spec.fwnode = domain->fwnode;
    virq = irq_create_fwspec_mapping(&spec);
    if (virq <= 0)
        return -EINVAL;

    ret = request_irq(virq, handler, IRQF_TRIGGER_FALLING, name,
                      &irq_cookie);
    if (ret) {
        irq_dispose_mapping(virq);
        return ret;
    }
    return virq;
}

static void unregister_gpio_irq(int virq)
{
    free_irq(virq, &irq_cookie);
    irq_dispose_mapping(virq);
}

static void restore_gpio(void)
{
    u32 value;

    value = readl(gpio_regs + GPPUPPDN1);
    writel((value & ~PULL_MASK) | old_pull, gpio_regs + GPPUPPDN1);
    value = readl(gpio_regs + GPFSEL2);
    writel((value & ~FSEL_MASK) | old_fsel, gpio_regs + GPFSEL2);
}

static int __init rotary_init(void)
{
    u32 value;
    int ret;

    gpio_regs = ioremap(GPIO_BASE_ADDR, 0x1000);
    if (!gpio_regs)
        return -ENOMEM;

    value = readl(gpio_regs + GPFSEL2);
    old_fsel = value & FSEL_MASK;
    writel(value & ~FSEL_MASK, gpio_regs + GPFSEL2);
    value = readl(gpio_regs + GPPUPPDN1);
    old_pull = value & PULL_MASK;
    writel((value & ~PULL_MASK) | PULL_UP, gpio_regs + GPPUPPDN1);
    clk_irq = register_gpio_irq(CLK_GPIO, clk_irq_handler, "rotary_clk");
    if (clk_irq < 0) {
        ret = clk_irq;
        goto err_gpio;
    }
    dt_irq = register_gpio_irq(DT_GPIO, dt_irq_handler, "rotary_dt");
    if (dt_irq < 0) {
        ret = dt_irq;
        goto err_clk_irq;
    }
    sw_irq = register_gpio_irq(SW_GPIO, sw_irq_handler, "rotary_sw");
    if (sw_irq < 0) {
        ret = sw_irq;
        goto err_dt_irq;
    }

    major = register_chrdev(0, DEVICE_NAME, &rotary_fops);
    if (major < 0) {
        ret = major;
        goto err_sw_irq;
    }
#if LINUX_VERSION_CODE < KERNEL_VERSION(6, 4, 0)
    rotary_class = class_create(THIS_MODULE, DEVICE_NAME);
#else
    rotary_class = class_create(DEVICE_NAME);
#endif
    if (IS_ERR(rotary_class)) {
        ret = PTR_ERR(rotary_class);
        goto err_chrdev;
    }

    rotary_device = device_create(rotary_class, NULL, MKDEV(major, 0),
                                  NULL, DEVICE_NAME);
    if (IS_ERR(rotary_device)) {
        ret = PTR_ERR(rotary_device);
        goto err_class;
    }

    pr_info("rotary: /dev/%s ready (CLK=%d DT=%d SW=%d; falling-edge rotation)\n",
            DEVICE_NAME, CLK_GPIO, DT_GPIO, SW_GPIO);
    return 0;

err_class:
    class_destroy(rotary_class);
err_chrdev:
    unregister_chrdev(major, DEVICE_NAME);
err_sw_irq:
    unregister_gpio_irq(sw_irq);
err_dt_irq:
    unregister_gpio_irq(dt_irq);
err_clk_irq:
    unregister_gpio_irq(clk_irq);
err_gpio:
    restore_gpio();
    iounmap(gpio_regs);
    return ret;
}

static void __exit rotary_exit(void)
{
    device_destroy(rotary_class, MKDEV(major, 0));
    class_destroy(rotary_class);
    unregister_chrdev(major, DEVICE_NAME);
    unregister_gpio_irq(sw_irq);
    unregister_gpio_irq(dt_irq);
    unregister_gpio_irq(clk_irq);
    restore_gpio();
    iounmap(gpio_regs);
}

module_init(rotary_init);
module_exit(rotary_exit);

MODULE_LICENSE("GPL");
MODULE_DESCRIPTION("Raspberry Pi 4 rotary encoder with queued pollable events");
