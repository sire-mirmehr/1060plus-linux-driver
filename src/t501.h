#ifndef T501_H
#define T501_H

#include <stdint.h>
#include <stdbool.h>

#define T501_VID 0x08f2
#define T501_PID 0x6811

/* 16-bit key word: low byte = packet[12], high byte = packet[11].
 * Real keys: high-byte bits 0..7 (global 8..15) + low-byte bits 0,1,4,5.
 * Low-byte bits 2,3,6,7 are nonexistent (stuck 0) -> idle mask 0x00CC. */
#define T501_MAX_KEYMAP 16
#define T501_KEYS_IDLE_MASK 0x00CC
#define T501_LINE_MAX 512

/* status nibble (packet[10]) */
#define T501_STAT_TOUCH 0x05
#define T501_STAT_HOVER 0x0a
#define T501_STAT_OOR   0x0f

typedef struct {
    char usb_path[256];
    int if_data;
    int if_ctrl;
    int ep_data;
    int do_reset;
    int keys_enabled;   /* create the express-key/pen-button keyboard device */

    uint8_t ms_report[64];
    int ms_len;
    int ms_wvalue;
    int ms_windex;

    int x_max_raw;
    int y_max_raw;
    int area_x0, area_y0, area_x1, area_y1;
    double width_mm, height_mm;
    int out_max_x, out_max_y;
    double smoothing;
    int proximity_timeout_ms;

    int pressure_invert;
    int pressure_base;
    int pressure_min_raw;
    int pressure_deadzone;
    int pressure_max;
    double pressure_gamma;

    int pen_none_raw;
    int pen_btn1_raw;
    int pen_btn2_raw;
    char pen_btn1_action[64];
    char pen_btn2_action[64];

    char key_map[T501_MAX_KEYMAP][128];
} t501_config;

typedef struct {
    int valid;
    uint8_t id;
    int x_raw, y_raw;
    int pressure_raw;
    int pen_buttons;
    uint16_t tablet_buttons;
    int status;      /* packet[10]: T501_STAT_* */
} t501_packet;

void t501_config_defaults(t501_config *cfg);
int t501_config_load(t501_config *cfg, const char *path);

int t501_decode(const uint8_t *buf, int len, t501_packet *pkt);
int t501_pressure_norm(const t501_config *cfg, int raw);

#endif
