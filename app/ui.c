#include "ui.h"

#include <arpa/inet.h>
#include <errno.h>
#include <fcntl.h>
#include <stddef.h>
#include <sys/ioctl.h>
#include <unistd.h>

#include "dotmatrix_ioctl.h"
#include "fnd_ioctl.h"
#include "ledbar_ioctl.h"

#define FND_MAX      99
#define FND_SEG_NINE 0x6F
#define FND_OVERFLOW ((FND_SEG_NINE << 8) | FND_SEG_NINE | FND_SEG_DP)

/* Attempt all outputs even when one device fails. Keep the first error. */
static void record_error(int *error, int result)
{
    if (result < 0 && !*error)
        *error = errno;
}

static int output_result(int error)
{
    if (!error)
        return 0;
    errno = error;
    return -1;
}

static int write_byte(int fd, unsigned char value)
{
    ssize_t n = write(fd, &value, 1);

    if (n == 0)
        errno = EIO;
    return n == 1 ? 0 : -1;
}

static int buzzer_set(ui_t *ui, bool on)
{
    if (write_byte(ui->buzzer_fd, on ? 1 : 0) < 0)
        return -1;
    ui->buzzer_on = on;
    return 0;
}

static int fnd_show(ui_t *ui)
{
    unsigned int value;

    switch (ui->mode) {
    case UI_TRAFFIC:
        value = ui->stats.packets_per_second;
        break;
    case UI_DETECTIONS:
        value = ui->stats.detection_count;
        break;
    case UI_ATTACKER:
        if (!ui->has_attacker)
            return ioctl(ui->fnd_fd, FND_CLEAR);
        /* The physical FND has two digits; the full IP belongs in the log. */
        value = (ntohl(ui->last_attacker) & 0xffu) % 100u;
        break;
    default:
        errno = EINVAL;
        return -1;
    }

    if (value > FND_MAX)
        return ioctl(ui->fnd_fd, FND_SET_RAW, FND_OVERFLOW);
    return write_byte(ui->fnd_fd, (unsigned char)value);
}

static int ledbar_show(ui_t *ui)
{
    unsigned int level = ui->stats.threat_level;

    if (ui->alert_pending || level > LEDBAR_MAX_LEVEL)
        level = LEDBAR_MAX_LEVEL;
    return ioctl(ui->ledbar_fd, LEDBAR_SET_LEVEL, level);
}

/* Fixed bands keep the graph useful from idle traffic to hundreds of pps. */
static unsigned int graph_level(uint32_t pps)
{
    static const uint32_t bands[8] = { 1, 5, 10, 25, 50, 100, 250, 500 };
    unsigned int level = 0;

    while (level < 8 && pps >= bands[level])
        level++;
    return level;
}

static int drain_rotary(int fd)
{
    rotary_event_t event;

    for (;;) {
        ssize_t n = read(fd, &event, sizeof(event));

        if (n == (ssize_t)sizeof(event) || (n < 0 && errno == EINTR))
            continue;
        if (n < 0 && (errno == EAGAIN || errno == EWOULDBLOCK))
            return 0;
        if (n >= 0)
            errno = EIO;
        return -1;
    }
}

int ui_open(ui_t *ui)
{
    int saved_errno;

    if (!ui) {
        errno = EINVAL;
        return -1;
    }
    *ui = (ui_t) {
        .fnd_fd = -1, .ledbar_fd = -1, .dotmatrix_fd = -1,
        .buzzer_fd = -1, .rotary_fd = -1, .mode = UI_TRAFFIC
    };

    /* Acquire the exclusive device before touching any shared displays. */
    ui->buzzer_fd = open("/dev/buzzer", O_WRONLY | O_CLOEXEC);
    if (ui->buzzer_fd < 0)
        goto fail;
    ui->fnd_fd = open("/dev/fnd", O_WRONLY | O_CLOEXEC);
    if (ui->fnd_fd < 0)
        goto fail;
    ui->ledbar_fd = open("/dev/ledbar", O_WRONLY | O_CLOEXEC);
    if (ui->ledbar_fd < 0)
        goto fail;
    ui->dotmatrix_fd = open("/dev/dotmatrix", O_WRONLY | O_CLOEXEC);
    if (ui->dotmatrix_fd < 0)
        goto fail;
    ui->rotary_fd = open("/dev/rotary", O_RDONLY | O_NONBLOCK | O_CLOEXEC);
    if (ui->rotary_fd < 0)
        goto fail;

    if (ioctl(ui->fnd_fd, FND_CLEAR) < 0 ||
        ioctl(ui->ledbar_fd, LEDBAR_CLEAR) < 0 ||
        ioctl(ui->dotmatrix_fd, DOTMATRIX_CLEAR) < 0 ||
        buzzer_set(ui, false) < 0 || fnd_show(ui) < 0 ||
        drain_rotary(ui->rotary_fd) < 0)
        goto fail;
    return 0;

fail:
    saved_errno = errno;
    ui_close(ui);
    errno = saved_errno;
    return -1;
}

int ui_rotary_fd(const ui_t *ui)
{
    return ui ? ui->rotary_fd : -1;
}

int ui_on_rotary(ui_t *ui, rotary_event_t event)
{
    if (!ui) {
        errno = EINVAL;
        return -1;
    }
    if (event == ROTARY_EVENT_CW)
        ui->mode = (ui->mode + 1) % UI_MODE_COUNT;
    else if (event == ROTARY_EVENT_CCW)
        ui->mode = (ui->mode + UI_MODE_COUNT - 1) % UI_MODE_COUNT;
    else {
        errno = EINVAL;
        return -1;
    }
    return fnd_show(ui);
}

int ui_on_tick(ui_t *ui, const ui_stats_t *stats)
{
    int error = 0;

    if (!ui || !stats) {
        errno = EINVAL;
        return -1;
    }
    ui->stats = *stats;
    /* The first tick may follow the alert immediately. Allow three full intervals. */
    if (ui->buzzer_on && (!ui->alert_pending || ++ui->buzzer_ticks >= 4))
        record_error(&error, buzzer_set(ui, false));
    record_error(&error, fnd_show(ui));
    record_error(&error, ledbar_show(ui));
    if (!ui->alert_pending)
        record_error(&error, ioctl(ui->dotmatrix_fd, DOTMATRIX_PUSH_BAR,
                                   graph_level(stats->packets_per_second)));
    return output_result(error);
}

int ui_on_alert(ui_t *ui, uint32_t attacker_ip, uint32_t detection_count)
{
    int error = 0;

    if (!ui) {
        errno = EINVAL;
        return -1;
    }
    ui->last_attacker = attacker_ip;
    ui->has_attacker = true;
    ui->stats.detection_count = detection_count;
    ui->alert_pending = true;
    ui->buzzer_ticks = 0;
    record_error(&error, buzzer_set(ui, true));
    record_error(&error, ioctl(ui->dotmatrix_fd, DOTMATRIX_WARNING));
    record_error(&error, ledbar_show(ui));
    record_error(&error, fnd_show(ui));
    return output_result(error);
}

int ui_ack_alert(ui_t *ui, uint8_t threat_level)
{
    int error = 0;

    if (!ui) {
        errno = EINVAL;
        return -1;
    }
    if (!ui->alert_pending && !ui->buzzer_on)
        return 0;

    ui->stats.threat_level = threat_level;
    ui->alert_pending = false;
    ui->buzzer_ticks = 0;
    if (ui->buzzer_on)
        record_error(&error, buzzer_set(ui, false));
    record_error(&error, ioctl(ui->dotmatrix_fd, DOTMATRIX_CLEAR));
    record_error(&error, ledbar_show(ui));
    return output_result(error);
}

void ui_close(ui_t *ui)
{
    if (!ui)
        return;
    if (ui->buzzer_fd >= 0)
        (void)buzzer_set(ui, false);
    if (ui->fnd_fd >= 0) {
        (void)ioctl(ui->fnd_fd, FND_CLEAR);
        close(ui->fnd_fd);
    }
    if (ui->ledbar_fd >= 0) {
        (void)ioctl(ui->ledbar_fd, LEDBAR_CLEAR);
        close(ui->ledbar_fd);
    }
    if (ui->dotmatrix_fd >= 0) {
        (void)ioctl(ui->dotmatrix_fd, DOTMATRIX_CLEAR);
        close(ui->dotmatrix_fd);
    }
    if (ui->rotary_fd >= 0)
        close(ui->rotary_fd);
    /* Keep exclusive access until all shared outputs have been cleared. */
    if (ui->buzzer_fd >= 0)
        close(ui->buzzer_fd);
    ui->fnd_fd = ui->ledbar_fd = ui->dotmatrix_fd = -1;
    ui->buzzer_fd = ui->rotary_fd = -1;
    ui->buzzer_on = false;
    ui->buzzer_ticks = 0;
    ui->alert_pending = false;
}
