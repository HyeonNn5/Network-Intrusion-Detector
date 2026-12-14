#ifndef NETWATCH_UI_H
#define NETWATCH_UI_H

#include <stdbool.h>
#include <stdint.h>

#include "rotary_event.h"

typedef enum {
    UI_TRAFFIC = 0,
    UI_DETECTIONS,
    UI_ATTACKER,
    UI_MODE_COUNT
} ui_mode_t;

/* Supplied by main once per second. threat_level is 0..8. */
typedef struct {
    uint32_t packets_per_second;
    uint32_t detection_count;
    uint8_t threat_level;
} ui_stats_t;

typedef struct {
    int fnd_fd;
    int ledbar_fd;
    int dotmatrix_fd;
    int buzzer_fd;
    int rotary_fd;
    ui_mode_t mode;
    ui_stats_t stats;
    bool has_attacker;
    uint32_t last_attacker; /* IPv4, network byte order */
    bool alert_pending;
    bool buzzer_on;
    unsigned int buzzer_ticks;
} ui_t;

/* Open all five devices and discard queued rotary events before returning. */
int ui_open(ui_t *ui);
int ui_rotary_fd(const ui_t *ui);

/* Pass CW/CCW here. Handle PRESS separately with ui_ack_alert(). */
int ui_on_rotary(ui_t *ui, rotary_event_t event);

/* Call once per second. Tick four silences the buzzer; the warning stays until press. */
int ui_on_tick(ui_t *ui, const ui_stats_t *stats);

/* One call per new detection. Pass IPv4 in network byte order and the total count.
 * State is updated even if an output fails. Do not replay the same detection. */
int ui_on_alert(ui_t *ui, uint32_t attacker_ip, uint32_t detection_count);

/* Pass the current threat level after acknowledging the detector's alarm. */
int ui_ack_alert(ui_t *ui, uint8_t threat_level);

/* Turns outputs off and closes all devices. Safe after a failed ui_open(). */
void ui_close(ui_t *ui);

#endif
