#include <linux/delay.h>
#include <linux/device.h>
#include <linux/fs.h>
#include <linux/init.h>
#include <linux/io.h>
#include <linux/kernel.h>
#include <linux/module.h>
#include <linux/mutex.h>
#include <linux/types.h>
#include <linux/uaccess.h>

#include "fnd_ioctl.h"

#define DEVICE_NAME "fnd"

#define GPIO_BASE_ADDR 0xFE200000
#define GPIO_MAP_SIZE  0x30

#define GPFSEL(n) (gpio + (n))
#define GPSET0    (gpio + 0x1C / 4)
#define GPCLR0    (gpio + 0x28 / 4)

#define PIN_DS   17
#define PIN_SHCP 27
#define PIN_STCP 18

static int major;
static struct class *cls;
static struct device *dev;

static volatile uint32_t __iomem *gpio;

static DEFINE_MUTEX(fnd_lock);

static const uint8_t digit_to_seg[10] = {
    0x3F, 0x06, 0x5B, 0x4F, 0x66, 0x6D, 0x7D, 0x07, 0x7F, 0x6F
};

static void gpio_set_output(int pin)
{
    volatile uint32_t __iomem *reg = GPFSEL(pin / 10);
    int shift = (pin % 10) * 3;

    *reg = (*reg & ~(0x7 << shift)) | (0x1 << shift);
}

static void gpio_write(int pin, int value)
{
    if (value)
        *GPSET0 = 1 << pin;
    else
        *GPCLR0 = 1 << pin;
}

static void gpio_pulse(int pin)
{
    gpio_write(pin, 1);
    udelay(1);
    gpio_write(pin, 0);
    udelay(1);
}

static void shift_byte(uint8_t val)
{
    int i;

    for (i = 7; i >= 0; i--) {
        gpio_write(PIN_DS, (val >> i) & 0x1);
        gpio_pulse(PIN_SHCP);
    }
}

static void fnd_show(uint8_t tens_seg, uint8_t ones_seg)
{
    mutex_lock(&fnd_lock);
    shift_byte(ones_seg);
    shift_byte(tens_seg);
    gpio_pulse(PIN_STCP);
    mutex_unlock(&fnd_lock);
}

static int fnd_open(struct inode *inode, struct file *file)
{
    return 0;
}

static int fnd_release(struct inode *inode, struct file *file)
{
    return 0;
}

static ssize_t fnd_write(struct file *filep, const char __user *buf,
                         size_t len, loff_t *off)
{
    uint8_t val, tens_seg;

    if (len < 1)
        return -EINVAL;

    if (get_user(val, (const uint8_t __user *)buf))
        return -EFAULT;

    if (val > 99)
        return -EINVAL;

    tens_seg = (val >= 10) ? digit_to_seg[val / 10] : FND_SEG_BLANK;

    fnd_show(tens_seg, digit_to_seg[val % 10]);

    return len;
}

static long fnd_ioctl(struct file *filep, unsigned int cmd, unsigned long arg)
{
    switch (cmd) {
    case FND_CLEAR:
        fnd_show(FND_SEG_BLANK, FND_SEG_BLANK);
        break;
    case FND_ALL_ON:
        fnd_show(0xFF, 0xFF);
        break;
    case FND_SET_RAW:
        fnd_show((arg >> 8) & 0xFF, arg & 0xFF);
        break;
    default:
        return -ENOTTY;
    }

    return 0;
}

static const struct file_operations fnd_fops = {
    .owner = THIS_MODULE,
    .open = fnd_open,
    .release = fnd_release,
    .write = fnd_write,
    .unlocked_ioctl = fnd_ioctl,
};

static int __init fnd_init(void)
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

    fnd_show(FND_SEG_BLANK, FND_SEG_BLANK);

    major = register_chrdev(0, DEVICE_NAME, &fnd_fops);
    if (major < 0) {
        pr_err("%s: register_chrdev failed %d\n", DEVICE_NAME, major);
        ret = major;
        goto err_iounmap;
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

    pr_info("%s: /dev/%s created (major %d)\n", DEVICE_NAME, DEVICE_NAME, major);
    return 0;

err_class:
    class_destroy(cls);
err_chrdev:
    unregister_chrdev(major, DEVICE_NAME);
err_iounmap:
    iounmap(gpio);
    return ret;
}

static void __exit fnd_exit(void)
{
    device_destroy(cls, MKDEV(major, 0));
    class_destroy(cls);
    unregister_chrdev(major, DEVICE_NAME);

    fnd_show(FND_SEG_BLANK, FND_SEG_BLANK);
    iounmap(gpio);
}

module_init(fnd_init);
module_exit(fnd_exit);

MODULE_LICENSE("GPL");
MODULE_DESCRIPTION("2-digit 7-segment driver via 74HC595 chain");
