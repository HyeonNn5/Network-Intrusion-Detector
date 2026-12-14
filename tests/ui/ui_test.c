#include <assert.h>
#include <errno.h>
#include <fcntl.h>
#include <stdarg.h>
#include <stdio.h>
#include <string.h>
#include <unistd.h>

#include "ui.h"
#include "dotmatrix_ioctl.h"
#include "fnd_ioctl.h"
#include "ledbar_ioctl.h"

enum { BUZZER = 10, FND, LEDBAR, MATRIX, ROTARY };
static const char *paths[] = {
    "/dev/buzzer", "/dev/fnd", "/dev/ledbar", "/dev/dotmatrix", "/dev/rotary"
};
static int opens;
static int closes;
static int busy;
static int failed_output;
static int reads;
static int short_read;
static unsigned char fnd_value;
static unsigned char buzzer_value;
static unsigned int led_level;
static unsigned int bar_level;
static unsigned long matrix_command;
static int fnd_cleared;
static unsigned int fnd_raw;

int open(const char *path, int flags, ...)
{
    assert(opens < 5 && strcmp(path, paths[opens]) == 0);
    if (busy) {
        assert(strcmp(path, "/dev/buzzer") == 0);
        errno = EBUSY;
        return -1;
    }
    if (strcmp(path, "/dev/rotary") == 0)
        assert(flags & O_NONBLOCK);
    return BUZZER + opens++;
}

int close(int fd)
{
    assert(fd >= BUZZER && fd <= ROTARY);
    if (fd == BUZZER)
        assert(closes == opens - 1);
    closes++;
    return 0;
}

ssize_t read(int fd, void *buffer, size_t length)
{
    assert(fd == ROTARY && length == sizeof(rotary_event_t));
    if (short_read)
        return 1;
    switch (reads++) {
    case 0:
        errno = EINTR;
        return -1;
    case 1:
        *(rotary_event_t *)buffer = ROTARY_EVENT_CW;
        return sizeof(rotary_event_t);
    case 2:
        *(rotary_event_t *)buffer = ROTARY_EVENT_PRESS;
        return sizeof(rotary_event_t);
    default:
        errno = EAGAIN;
        return -1;
    }
}

ssize_t write(int fd, const void *buffer, size_t length)
{
    assert(length == 1);
    if (fd == failed_output) {
        errno = EIO;
        return -1;
    }
    if (fd == FND) {
        fnd_value = *(const unsigned char *)buffer;
        fnd_raw = 0;
    } else if (fd == BUZZER)
        buzzer_value = *(const unsigned char *)buffer;
    else
        assert(0);
    return 1;
}

int ioctl(int fd, unsigned long request, ...)
{
    va_list args;
    unsigned long value = 0;

    if (fd == failed_output) {
        errno = EIO;
        return -1;
    }
    va_start(args, request);
    if (request == LEDBAR_SET_LEVEL || request == DOTMATRIX_PUSH_BAR ||
        request == FND_SET_RAW)
        value = va_arg(args, unsigned int);
    va_end(args);
    if (fd == FND) {
        assert(request == FND_CLEAR || request == FND_SET_RAW);
        if (request == FND_CLEAR)
            fnd_cleared++;
        else
            fnd_raw = (unsigned int)value;
    } else if (fd == LEDBAR) {
        assert(request == LEDBAR_CLEAR || request == LEDBAR_SET_LEVEL);
        led_level = request == LEDBAR_CLEAR ? 0 : (unsigned int)value;
    } else if (fd == MATRIX) {
        assert(request == DOTMATRIX_CLEAR || request == DOTMATRIX_WARNING ||
               request == DOTMATRIX_PUSH_BAR);
        matrix_command = request;
        if (request == DOTMATRIX_PUSH_BAR)
            bar_level = (unsigned int)value;
    } else {
        assert(0);
    }
    return 0;
}

static void check_buzzer_timeout(ui_t *ui, const ui_stats_t *stats)
{
    for (int tick = 1; tick <= 3; tick++) {
        assert(ui_on_tick(ui, stats) == 0);
        assert(ui->buzzer_on && buzzer_value == 1);
        assert(ui->alert_pending && matrix_command == DOTMATRIX_WARNING);
    }
    assert(ui_on_tick(ui, stats) == 0);
    assert(!ui->buzzer_on && buzzer_value == 0);
    assert(ui->alert_pending && matrix_command == DOTMATRIX_WARNING);
    assert(led_level == LEDBAR_MAX_LEVEL);
}

static void check_open_failures(void)
{
    ui_t ui;

    busy = 1;
    assert(ui_open(&ui) == -1 && errno == EBUSY);
    ui_close(&ui);
    assert(opens == 0 && closes == 0 && fnd_cleared == 0);
    busy = 0;

    short_read = 1;
    assert(ui_open(&ui) == -1 && errno == EIO);
    assert(ui_rotary_fd(&ui) == -1);
    ui_close(&ui);
    assert(opens == 5 && closes == 5);
    opens = closes = 0;
    short_read = 0;
}

static void check_output_failures(ui_t *ui, ui_stats_t *stats)
{
    for (int fd = FND; fd <= MATRIX; fd++) {
        failed_output = fd;
        stats->detection_count++;
        assert(ui_on_alert(ui, ui->last_attacker, stats->detection_count) == -1);
        assert(errno == EIO && buzzer_value == 1 && ui->alert_pending);
        if (fd != LEDBAR)
            assert(led_level == LEDBAR_MAX_LEVEL);
        if (fd != MATRIX)
            assert(matrix_command == DOTMATRIX_WARNING);
        for (int tick = 1; tick <= 4; tick++) {
            int result = ui_on_tick(ui, stats);
            assert(result == (fd == MATRIX ? 0 : -1));
            assert(buzzer_value == (tick < 4));
        }
        failed_output = 0;
        assert(ui_ack_alert(ui, stats->threat_level) == 0);
    }

    /* A failed OFF write is retried on the next tick, even after a press. */
    stats->detection_count++;
    assert(ui_on_alert(ui, ui->last_attacker, stats->detection_count) == 0);
    failed_output = BUZZER;
    assert(ui_ack_alert(ui, 2) == -1 && errno == EIO);
    assert(!ui->alert_pending && matrix_command == DOTMATRIX_CLEAR && led_level == 2);
    failed_output = 0;
    assert(ui_on_tick(ui, stats) == 0 && buzzer_value == 0);
}

int main(void)
{
    ui_t ui;
    ui_stats_t stats = { .packets_per_second = 25, .threat_level = 3 };
    const uint32_t attacker = 0x2a0200c0u; /* 192.0.2.42, little-endian host */
    const uint32_t next_attacker = 0x2b0200c0u; /* 192.0.2.43 */

    check_open_failures();
    assert(ui_open(&ui) == 0 && opens == 5);
    assert(ui_rotary_fd(&ui) == ROTARY && fnd_value == 0);
    assert(reads == 4 && ui.mode == UI_TRAFFIC && !ui.alert_pending);
    stats.threat_level = UINT8_MAX;
    assert(ui_on_tick(&ui, &stats) == 0 && led_level == LEDBAR_MAX_LEVEL);
    stats.threat_level = 3;
    assert(ui_on_tick(&ui, &stats) == 0);
    assert(fnd_value == 25 && led_level == 3);
    assert(matrix_command == DOTMATRIX_PUSH_BAR && bar_level == 4);

    assert(ui_on_rotary(&ui, ROTARY_EVENT_CW) == 0);
    assert(ui.mode == UI_DETECTIONS && fnd_value == 0);
    int clears = fnd_cleared;
    assert(ui_on_rotary(&ui, ROTARY_EVENT_CW) == 0);
    assert(ui.mode == UI_ATTACKER && fnd_cleared == clears + 1);

    assert(ui_on_rotary(&ui, ROTARY_EVENT_CCW) == 0);
    stats.detection_count = 1;
    assert(ui_on_alert(&ui, attacker, stats.detection_count) == 0);
    assert(ui.mode == UI_DETECTIONS && fnd_value == 1);
    assert(ui.alert_pending && buzzer_value == 1 && led_level == LEDBAR_MAX_LEVEL);
    assert(ui_on_rotary(&ui, ROTARY_EVENT_PRESS) == -1 && errno == EINVAL);
    assert(ui.alert_pending && buzzer_value == 1);
    assert(ui_on_rotary(&ui, ROTARY_EVENT_CW) == 0);
    assert(fnd_value == 42 && matrix_command == DOTMATRIX_WARNING);
    check_buzzer_timeout(&ui, &stats);
    assert(ui_on_tick(&ui, &stats) == 0 && buzzer_value == 0);
    assert(ui.alert_pending && matrix_command == DOTMATRIX_WARNING);

    assert(ui_ack_alert(&ui, 2) == 0);
    assert(!ui.alert_pending && led_level == 2 && ui.stats.threat_level == 2);
    assert(ui.stats.detection_count == 1 && ui.last_attacker == attacker);
    assert(matrix_command == DOTMATRIX_CLEAR);
    assert(ui_on_tick(&ui, &stats) == 0);
    assert(matrix_command == DOTMATRIX_PUSH_BAR);

    /* A new detection just before timeout starts a fresh countdown. */
    stats.detection_count = 2;
    assert(ui_on_alert(&ui, attacker, stats.detection_count) == 0);
    for (int i = 0; i < 3; i++)
        assert(ui_on_tick(&ui, &stats) == 0 && buzzer_value == 1);
    stats.detection_count = 3;
    assert(ui_on_alert(&ui, next_attacker, stats.detection_count) == 0);
    assert(ui.stats.detection_count == 3 && ui.last_attacker == next_attacker);
    assert(fnd_value == 43 && buzzer_value == 1);
    check_buzzer_timeout(&ui, &stats);

    /* Pressing while the buzzer sounds acknowledges the alert immediately. */
    stats.detection_count = 4;
    assert(ui_on_alert(&ui, attacker, stats.detection_count) == 0);
    assert(ui_on_tick(&ui, &stats) == 0 && buzzer_value == 1);
    assert(ui_ack_alert(&ui, 1) == 0);
    assert(!ui.buzzer_on && buzzer_value == 0 && !ui.alert_pending);
    assert(matrix_command == DOTMATRIX_CLEAR && led_level == 1);
    assert(ui_on_tick(&ui, &stats) == 0 && buzzer_value == 0);
    assert(ui_ack_alert(&ui, 0) == 0);
    assert(matrix_command == DOTMATRIX_PUSH_BAR);

    stats.detection_count = 123;
    assert(ui_on_rotary(&ui, ROTARY_EVENT_CCW) == 0);
    assert(ui_on_tick(&ui, &stats) == 0 && fnd_raw == 0x6FEF);
    stats.detection_count = 100;
    assert(ui_on_tick(&ui, &stats) == 0 && fnd_raw == 0x6FEF);
    stats.detection_count = 99;
    assert(ui_on_tick(&ui, &stats) == 0 && fnd_raw == 0 && fnd_value == 99);
    assert(ui_on_rotary(&ui, ROTARY_EVENT_CCW) == 0 && ui.mode == UI_TRAFFIC);
    stats.packets_per_second = 1537;
    assert(ui_on_tick(&ui, &stats) == 0 && fnd_raw == 0x6FEF);
    stats.packets_per_second = 25;
    assert(ui_on_tick(&ui, &stats) == 0 && fnd_raw == 0 && fnd_value == 25);
    assert(ui_on_rotary(&ui, ROTARY_EVENT_CCW) == 0 && ui.mode == UI_ATTACKER);
    assert(ui_on_alert(&ui, 0x690200c0u, stats.detection_count) == 0);
    assert(fnd_raw == 0 && fnd_value == 5);
    assert(ui_ack_alert(&ui, 0) == 0);
    check_output_failures(&ui, &stats);
    ui_close(&ui);
    assert(closes == 5 && buzzer_value == 0);
    puts("ui state test passed");
    return 0;
}
