#include <linux/atomic.h>
#include <linux/device.h>
#include <linux/fs.h>
#include <linux/init.h>
#include <linux/io.h>
#include <linux/kernel.h>
#include <linux/module.h>
#include <linux/types.h>
#include <linux/uaccess.h>
#include <linux/version.h>

#define DEVICE_NAME "buzzer"
#define GPIO_BASE_ADDR 0xFE200000 /* Raspberry Pi 4B */
#define BUZZER_GPIO 12

#define GPFSEL1_OFFSET 0x04
#define GPSET0_OFFSET  0x1C
#define GPCLR0_OFFSET  0x28
#define GPFSEL1_SHIFT  ((BUZZER_GPIO - 10) * 3)
#define GPFSEL1_MASK   (0x7 << GPFSEL1_SHIFT)

static int major;
static struct class *cls;
static struct device *dev;
static void __iomem *gpfsel1;
static void __iomem *gpset0;
static void __iomem *gpclr0;
static u32 old_fsel;
static atomic_t opened = ATOMIC_INIT(0);

static int buzzer_open(struct inode *, struct file *);
static int buzzer_release(struct inode *, struct file *);
static ssize_t buzzer_write(struct file *, const char __user *, size_t, loff_t *);

static const struct file_operations buzzer_fops = {
    .owner = THIS_MODULE,
    .open = buzzer_open,
    .release = buzzer_release,
    .write = buzzer_write,
};

static void buzzer_off(void)
{
    writel(1U << BUZZER_GPIO, gpclr0);
}

static int buzzer_open(struct inode *inode, struct file *file)
{
    if (atomic_cmpxchg(&opened, 0, 1) != 0)
        return -EBUSY;

    pr_info("Device driver %s is opened.\n", DEVICE_NAME);
    return 0;
}

static int buzzer_release(struct inode *inode, struct file *file)
{
    buzzer_off();
    atomic_set(&opened, 0);
    pr_info("Device driver %s is closed.\n", DEVICE_NAME);
    return 0;
}

static ssize_t buzzer_write(struct file *file, const char __user *buff,
                            size_t len, loff_t *off)
{
    u8 byteval;

    if (len != 1)
        return -EINVAL;

    if (get_user(byteval, buff) != 0)
        return -EFAULT;

    if (byteval > 1)
        return -EINVAL;

    if (byteval == 0)
        buzzer_off();
    else
        writel(1U << BUZZER_GPIO, gpset0);

    return len;
}

static int __init buzzer_init(void)
{
    u32 fsel;
    int ret;

    gpfsel1 = ioremap(GPIO_BASE_ADDR + GPFSEL1_OFFSET, 4);
    gpset0 = ioremap(GPIO_BASE_ADDR + GPSET0_OFFSET, 4);
    gpclr0 = ioremap(GPIO_BASE_ADDR + GPCLR0_OFFSET, 4);
    if (!gpfsel1 || !gpset0 || !gpclr0) {
        ret = -ENOMEM;
        goto err_iomap;
    }

    fsel = readl(gpfsel1);
    old_fsel = fsel & GPFSEL1_MASK;
    writel((fsel & ~GPFSEL1_MASK) | (0x1 << GPFSEL1_SHIFT), gpfsel1);
    buzzer_off();

    major = register_chrdev(0, DEVICE_NAME, &buzzer_fops);
    if (major < 0) {
        ret = major;
        goto err_gpio;
    }

#if LINUX_VERSION_CODE < KERNEL_VERSION(6, 4, 0)
    cls = class_create(THIS_MODULE, DEVICE_NAME);
#else
    cls = class_create(DEVICE_NAME);
#endif
    if (IS_ERR(cls)) {
        ret = PTR_ERR(cls);
        goto err_chrdev;
    }

    dev = device_create(cls, NULL, MKDEV(major, 0), NULL, DEVICE_NAME);
    if (IS_ERR(dev)) {
        ret = PTR_ERR(dev);
        goto err_class;
    }

    pr_info("Device created on /dev/%s (major %d).\n", DEVICE_NAME, major);
    return 0;

err_class:
    class_destroy(cls);
err_chrdev:
    unregister_chrdev(major, DEVICE_NAME);
err_gpio:
    buzzer_off();
    writel((readl(gpfsel1) & ~GPFSEL1_MASK) | old_fsel, gpfsel1);
err_iomap:
    if (gpfsel1)
        iounmap(gpfsel1);
    if (gpset0)
        iounmap(gpset0);
    if (gpclr0)
        iounmap(gpclr0);
    return ret;
}

static void __exit buzzer_exit(void)
{
    device_destroy(cls, MKDEV(major, 0));
    class_destroy(cls);
    unregister_chrdev(major, DEVICE_NAME);

    buzzer_off();
    writel((readl(gpfsel1) & ~GPFSEL1_MASK) | old_fsel, gpfsel1);
    iounmap(gpfsel1);
    iounmap(gpset0);
    iounmap(gpclr0);
}

module_init(buzzer_init);
module_exit(buzzer_exit);

MODULE_LICENSE("GPL");
MODULE_DESCRIPTION("Raspberry Pi 4 active buzzer driver");
