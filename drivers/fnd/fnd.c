/*
 * fnd.c - 7세그먼트 2자리 드라이버 (/dev/fnd)
 *
 * 회로: 74HC595 두 개를 체인으로 연결
 *   GPIO17 -> 595 #1 DS, 595 #1 Q7' -> 595 #2 DS
 *   GPIO27 -> 두 칩 SH_CP (시프트 클럭)
 *   GPIO18 -> 두 칩 ST_CP (래치 클럭)
 *   595 #1 Q0~Q7 -> 왼쪽 표시기(십의 자리) A~G, DP
 *   595 #2 Q0~Q7 -> 오른쪽 표시기(일의 자리) A~G, DP
 *   표시기는 공통 캐소드: 출력 1이면 세그먼트 켜짐
 *
 * 사용
 *   write: 1바이트 0~99 -> 두 자리 숫자 표시 (10 미만이면 십의 자리 끔)
 *   ioctl: FND_CLEAR, FND_ALL_ON, FND_SET_RAW (include/fnd_ioctl.h)
 */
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

#include "fnd_ioctl.h"  /* 경로는 Makefile의 ccflags-y에서 지정 */

#define DEVICE_NAME "fnd"

#define GPIO_BASE_ADDR 0xFE200000 /* 라즈베리파이 4 (BCM2711) */
#define GPIO_MAP_SIZE  0x30       /* GPFSEL0(0x00) ~ GPCLR1(0x2C) */

/* 레지스터 오프셋 (32비트 단위 인덱스로 사용) */
#define GPFSEL(n) (gpio + (n))          /* 0x00, 0x04, 0x08 ... */
#define GPSET0    (gpio + 0x1C / 4)
#define GPCLR0    (gpio + 0x28 / 4)

/* 핀 번호 (BCM) */
#define PIN_DS   17
#define PIN_SHCP 27
#define PIN_STCP 18

static int major;
static struct class *cls;
static struct device *dev;

static volatile uint32_t __iomem *gpio;

/* 여러 프로세스가 동시에 write하면 비트가 섞이므로 전송 구간을 보호 */
static DEFINE_MUTEX(fnd_lock);

/* 숫자 -> 세그먼트 값 (bit0=A ... bit6=G) */
static const uint8_t digit_to_seg[10] = {
    0x3F, 0x06, 0x5B, 0x4F, 0x66, 0x6D, 0x7D, 0x07, 0x7F, 0x6F
};

/* 핀을 출력 모드로: GPFSEL(pin/10)의 (pin%10)*3 위치 3비트를 001로 */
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

/* 클럭 핀에 상승 에지 한 번 */
static void gpio_pulse(int pin)
{
    gpio_write(pin, 1);
    udelay(1);
    gpio_write(pin, 0);
    udelay(1);
}

/* 1바이트를 MSB부터 시프트: 마지막에 들어간 bit0이 Q0에 위치 */
static void shift_byte(uint8_t val)
{
    int i;

    for (i = 7; i >= 0; i--) {
        gpio_write(PIN_DS, (val >> i) & 0x1);
        gpio_pulse(PIN_SHCP);
    }
}

/*
 * 두 자리 출력. 먼저 보낸 바이트가 Q7'을 거쳐 595 #2(일의 자리)로 밀려나므로
 * 일의 자리 -> 십의 자리 순서로 16비트를 보낸 뒤 래치는 한 번만.
 */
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

    /* 10 미만이면 "05" 대신 " 5" */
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
        return -ENOTTY; /* 모르는 명령 */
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

    fnd_show(FND_SEG_BLANK, FND_SEG_BLANK); /* 전원 투입 시 남은 값 지우기 */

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

    fnd_show(FND_SEG_BLANK, FND_SEG_BLANK); /* 모듈 제거 후 숫자가 남지 않도록 */
    iounmap(gpio);
}

module_init(fnd_init);
module_exit(fnd_exit);

MODULE_LICENSE("GPL");
MODULE_DESCRIPTION("2-digit 7-segment driver via 74HC595 chain");
