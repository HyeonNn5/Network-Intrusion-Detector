#include <linux/delay.h>
#include <linux/device.h>
#include <linux/fs.h>
#include <linux/hrtimer.h>
#include <linux/init.h>
#include <linux/io.h>
#include <linux/kernel.h>
#include <linux/module.h>
#include <linux/spinlock.h>
#include <linux/string.h>
#include <linux/types.h>
#include <linux/uaccess.h>
#include <linux/version.h>

#include "dotmatrix_ioctl.h"

#define DEVICE_NAME "dotmatrix"

#define GPIO_BASE_ADDR 0xFE200000
#define GPIO_MAP_SIZE  0x30

#define GPFSEL(n) (gpio + (n) * 4)
#define GPSET0    (gpio + 0x1C)
#define GPCLR0    (gpio + 0x28)

#define PIN_DS   5
#define PIN_SHCP 6
#define PIN_STCP 13

#define SCAN_PERIOD_NS (1000 * 1000)

static bool common_anode = true;
module_param(common_anode, bool, 0444);
MODULE_PARM_DESC(common_anode, "1: 1088BS/788BS (default), 0: 1088AS");

static int major;
static struct class *cls;
static struct device *dev;

static void __iomem *gpio;

static struct hrtimer scan_timer;
static int scan_row;

static uint8_t frame[DOTMATRIX_ROWS];
static DEFINE_SPINLOCK(frame_lock);

static const uint8_t warning_icon[DOTMATRIX_ROWS] = {
    0x18, 0x24, 0x5A, 0x5A, 0x81, 0x99, 0x81, 0xFF
};

static void gpio_set_output(int pin)
{
    void __iomem *reg = GPFSEL(pin / 10);
    int shift = (pin % 10) * 3;
    uint32_t val = readl(reg);

    val &= ~(0x7 << shift);
    val |= 0x1 << shift;
    writel(val, reg);
}

static void gpio_write(int pin, int value)
{
    writel(1 << pin, value ? GPSET0 : GPCLR0);
}

static void gpio_pulse(int pin)
{
    gpio_write(pin, 1);
    ndelay(100);
    gpio_write(pin, 0);
    ndelay(100);
}

static void shift_byte(uint8_t val)
{
    int i;

    for (i = 7; i >= 0; i--) {
        gpio_write(PIN_DS, (val >> i) & 0x1);
        gpio_pulse(PIN_SHCP);
    }
}

static void matrix_output(uint8_t row_sel, uint8_t col_data)
{
    if (common_anode)
        col_data = ~col_data;
    else
        row_sel = ~row_sel;

    shift_byte(row_sel);
    shift_byte(col_data);
    gpio_pulse(PIN_STCP);
}

static enum hrtimer_restart scan_callback(struct hrtimer *timer)
{
    unsigned long flags;
    uint8_t col_data;

    spin_lock_irqsave(&frame_lock, flags);
    col_data = frame[scan_row];
    spin_unlock_irqrestore(&frame_lock, flags);

    matrix_output(1 << scan_row, col_data);
    scan_row = (scan_row + 1) % DOTMATRIX_ROWS;

    hrtimer_forward_now(timer, ns_to_ktime(SCAN_PERIOD_NS));
    return HRTIMER_RESTART;
}

static void frame_set(const uint8_t *src)
{
    unsigned long flags;

    spin_lock_irqsave(&frame_lock, flags);
    memcpy(frame, src, DOTMATRIX_ROWS);
    spin_unlock_irqrestore(&frame_lock, flags);
}

static void frame_fill(uint8_t value)
{
    unsigned long flags;

    spin_lock_irqsave(&frame_lock, flags);
    memset(frame, value, DOTMATRIX_ROWS);
    spin_unlock_irqrestore(&frame_lock, flags);
}

static void frame_push_bar(unsigned int level)
{
    unsigned long flags;
    int row;

    spin_lock_irqsave(&frame_lock, flags);
    for (row = 0; row < DOTMATRIX_ROWS; row++) {
        frame[row] >>= 1;
        if (row >= DOTMATRIX_ROWS - level)
            frame[row] |= 0x80;
    }
    spin_unlock_irqrestore(&frame_lock, flags);
}

static int dotmatrix_open(struct inode *inode, struct file *file)
{
    return 0;
}

static int dotmatrix_release(struct inode *inode, struct file *file)
{
    return 0;
}

static ssize_t dotmatrix_write(struct file *filep, const char __user *buf,
                               size_t len, loff_t *off)
{
    uint8_t tmp[DOTMATRIX_ROWS];

    if (len != DOTMATRIX_ROWS)
        return -EINVAL;

    if (copy_from_user(tmp, buf, DOTMATRIX_ROWS))
        return -EFAULT;

    frame_set(tmp);

    return len;
}

static long dotmatrix_ioctl(struct file *filep, unsigned int cmd,
                            unsigned long arg)
{
    switch (cmd) {
    case DOTMATRIX_CLEAR:
        frame_fill(0x00);
        break;
    case DOTMATRIX_ALL_ON:
        frame_fill(0xFF);
        break;
    case DOTMATRIX_WARNING:
        frame_set(warning_icon);
        break;
    case DOTMATRIX_PUSH_BAR:
        if (arg > DOTMATRIX_MAX_LEVEL)
            return -EINVAL;
        frame_push_bar(arg);
        break;
    default:
        return -ENOTTY;
    }

    return 0;
}

static const struct file_operations dotmatrix_fops = {
    .owner = THIS_MODULE,
    .open = dotmatrix_open,
    .release = dotmatrix_release,
    .write = dotmatrix_write,
    .unlocked_ioctl = dotmatrix_ioctl,
};

static void scan_start(void)
{
#if LINUX_VERSION_CODE >= KERNEL_VERSION(6, 13, 0)
    hrtimer_setup(&scan_timer, scan_callback, CLOCK_MONOTONIC,
                  HRTIMER_MODE_REL);
#else
    hrtimer_init(&scan_timer, CLOCK_MONOTONIC, HRTIMER_MODE_REL);
    scan_timer.function = scan_callback;
#endif
    hrtimer_start(&scan_timer, ns_to_ktime(SCAN_PERIOD_NS), HRTIMER_MODE_REL);
}

static void scan_stop(void)
{
    hrtimer_cancel(&scan_timer);
    matrix_output(0x00, 0x00);
}

static int __init dotmatrix_init(void)
{
    int ret;

    gpio = ioremap(GPIO_BASE_ADDR, GPIO_MAP_SIZE);
    if (!gpio) {
        pr_err("%s: ioremap failed\n", DEVICE_NAME);
        return -ENOMEM;
    }

    gpio_set_output(PIN_DS);
    gpio_set_output(PIN_SHCP);
    gpio_set_output(PIN_STCP);
    gpio_write(PIN_DS, 0);
    gpio_write(PIN_SHCP, 0);
    gpio_write(PIN_STCP, 0);

    matrix_output(0x00, 0x00);
    scan_start();

    major = register_chrdev(0, DEVICE_NAME, &dotmatrix_fops);
    if (major < 0) {
        pr_err("%s: register_chrdev failed %d\n", DEVICE_NAME, major);
        ret = major;
        goto err_timer;
    }

    cls = class_create(DEVICE_NAME);
    if (IS_ERR(cls)) {
        ret = PTR_ERR(cls);
        goto err_chrdev;
    }

    dev = device_create(cls, NULL, MKDEV(major, 0), NULL, DEVICE_NAME);
    if (IS_ERR(dev)) {
        ret = PTR_ERR(dev);
        goto err_class;
    }

    pr_info("%s: /dev/%s created (major %d, common_anode %d)\n",
            DEVICE_NAME, DEVICE_NAME, major, common_anode);
    return 0;

err_class:
    class_destroy(cls);
err_chrdev:
    unregister_chrdev(major, DEVICE_NAME);
err_timer:
    scan_stop();
    iounmap(gpio);
    return ret;
}

static void __exit dotmatrix_exit(void)
{
    device_destroy(cls, MKDEV(major, 0));
    class_destroy(cls);
    unregister_chrdev(major, DEVICE_NAME);

    scan_stop();
    iounmap(gpio);
}

module_init(dotmatrix_init);
module_exit(dotmatrix_exit);

MODULE_LICENSE("GPL");
MODULE_DESCRIPTION("8x8 dot matrix driver via 74HC595 chain");
