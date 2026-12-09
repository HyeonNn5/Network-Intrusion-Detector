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

#include "ledbar_ioctl.h"

#define DEVICE_NAME "ledbar"

#define GPIO_BASE_ADDR 0xFE200000
#define GPIO_MAP_SIZE  0x30

#define GPFSEL(n) (gpio + (n))
#define GPSET0    (gpio + 0x1C / 4)
#define GPCLR0    (gpio + 0x28 / 4)

#define PIN_DS   16
#define PIN_SHCP 20
#define PIN_STCP 21

static int major;
static struct class *cls;
static struct device *dev;

static volatile uint32_t __iomem *gpio;

static DEFINE_MUTEX(ledbar_lock);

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

static void ledbar_show(uint8_t pattern)
{
    int i;

    mutex_lock(&ledbar_lock);
    for (i = 7; i >= 0; i--) {
        gpio_write(PIN_DS, (pattern >> i) & 0x1);
        gpio_pulse(PIN_SHCP);
    }
    gpio_pulse(PIN_STCP);
    mutex_unlock(&ledbar_lock);
}

static uint8_t level_to_pattern(unsigned int level)
{
    return (uint8_t)((1u << level) - 1);
}

static int ledbar_open(struct inode *inode, struct file *file)
{
    return 0;
}

static int ledbar_release(struct inode *inode, struct file *file)
{
    return 0;
}

static ssize_t ledbar_write(struct file *filep, const char __user *buf,
                            size_t len, loff_t *off)
{
    uint8_t pattern;

    if (len < 1)
        return -EINVAL;

    if (get_user(pattern, (const uint8_t __user *)buf))
        return -EFAULT;

    ledbar_show(pattern);

    return len;
}

static long ledbar_ioctl(struct file *filep, unsigned int cmd, unsigned long arg)
{
    switch (cmd) {
    case LEDBAR_CLEAR:
        ledbar_show(0x00);
        break;
    case LEDBAR_SET_LEVEL:
        if (arg > LEDBAR_MAX_LEVEL)
            return -EINVAL;
        ledbar_show(level_to_pattern(arg));
        break;
    default:
        return -ENOTTY;
    }

    return 0;
}

static const struct file_operations ledbar_fops = {
    .owner = THIS_MODULE,
    .open = ledbar_open,
    .release = ledbar_release,
    .write = ledbar_write,
    .unlocked_ioctl = ledbar_ioctl,
};

static int __init ledbar_init(void)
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

    ledbar_show(0x00);

    major = register_chrdev(0, DEVICE_NAME, &ledbar_fops);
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

static void __exit ledbar_exit(void)
{
    device_destroy(cls, MKDEV(major, 0));
    class_destroy(cls);
    unregister_chrdev(major, DEVICE_NAME);

    ledbar_show(0x00);
    iounmap(gpio);
}

module_init(ledbar_init);
module_exit(ledbar_exit);

MODULE_LICENSE("GPL");
MODULE_DESCRIPTION("8-LED gauge driver via 74HC595");
