#define _GNU_SOURCE
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <ctype.h>
#include <errno.h>
#include <math.h>
#include "t501.h"

void t501_config_defaults(t501_config *cfg)
{
    memset(cfg, 0, sizeof(*cfg));
    snprintf(cfg->usb_path, sizeof(cfg->usb_path), "auto");
    cfg->if_data = 2;
    cfg->if_ctrl = 1;
    cfg->ep_data = 0x85;
    cfg->do_reset = 0;
    cfg->keys_enabled = 1;

    static const uint8_t ms[8] = {0x08, 0x03, 0x00, 0xFF, 0xF0, 0x00, 0xFF, 0xF0};
    memcpy(cfg->ms_report, ms, sizeof(ms));
    cfg->ms_len = sizeof(ms);
    cfg->ms_wvalue = 0x0308;
    cfg->ms_windex = 2;

    cfg->x_max_raw = 4095;
    cfg->y_max_raw = 4095;
    cfg->area_x0 = 0;
    cfg->area_y0 = 0;
    cfg->area_x1 = 4095;
    cfg->area_y1 = 4095;
    cfg->width_mm = 203.2;
    cfg->height_mm = 135.6;
    cfg->out_max_x = 4095;
    cfg->out_max_y = 4095;
    cfg->smoothing = 0.40;
    cfg->proximity_timeout_ms = 250;

    cfg->pressure_invert = 1;
    cfg->pressure_base = 1740;
    cfg->pressure_min_raw = 800;
    cfg->pressure_deadzone = 60;
    cfg->pressure_max = 8191;
    cfg->pressure_gamma = 1.0;

    cfg->pen_none_raw = 2;
    cfg->pen_btn1_raw = 4;
    cfg->pen_btn2_raw = 6;
    snprintf(cfg->pen_btn1_action, sizeof(cfg->pen_btn1_action), "stylus1");
    snprintf(cfg->pen_btn2_action, sizeof(cfg->pen_btn2_action), "stylus2");

    /* indexed by GLOBAL bit: low byte [12] = bits 0..7, high byte [11] = bits 8..15.
     * Physical key order (from left): 1->bit1, 2->bit4, 3->bit15, 4->bit0, 5->bit14,
     * 6->bit5, 7->bit13, 8->bit8, 9->bit12, 10->bit9, 11->bit11, 12->bit10.
     * Bits 2,3,6,7 do not exist (masked). */
    static const char *def[T501_MAX_KEYMAP] = {
        /* 0 */ "ctrl",   /* 1 */ "tab",     /* 2 */ "",       /* 3 */ "",
        /* 4 */ "space",  /* 5 */ "wheel_up",/* 6 */ "",      /* 7 */ "",
        /* 8 */ "ctrl+minus", /* 9 */ "e",  /* 10 */ "]",    /* 11 */ "b",
        /* 12 */ "ctrl+equal", /* 13 */ "[",/* 14 */ "wheel_down", /* 15 */ "alt",
    };
    for (int i = 0; i < T501_MAX_KEYMAP; i++)
        snprintf(cfg->key_map[i], sizeof(cfg->key_map[i]), "%s", def[i]);
}

static int hex2int(int c)
{
    if (c >= '0' && c <= '9') return c - '0';
    if (c >= 'a' && c <= 'f') return c - 'a' + 10;
    if (c >= 'A' && c <= 'F') return c - 'A' + 10;
    return -1;
}

static void set_hex_report(t501_config *cfg, const char *v)
{
    int n = 0;
    while (*v && n < (int)sizeof(cfg->ms_report)) {
        while (*v == ' ' || *v == ',') v++;
        int hi = hex2int((unsigned char)v[0]);
        int lo = v[1] ? hex2int((unsigned char)v[1]) : -1;
        if (hi < 0) break;
        cfg->ms_report[n++] = (uint8_t)((hi << 4) | (lo >= 0 ? lo : 0));
        v += lo >= 0 ? 2 : 1;
    }
    cfg->ms_len = n;
}

static void parse_num_list(const char *v, int out[4])
{
    int idx = 0;
    char tmp[T501_LINE_MAX];
    snprintf(tmp, sizeof(tmp), "%s", v);
    char *save = NULL;
    for (char *tok = strtok_r(tmp, ", \t", &save); tok && idx < 4; tok = strtok_r(NULL, ", \t", &save))
        out[idx++] = (int)strtol(tok, NULL, 0);
    while (idx < 4)
        out[idx] = out[idx - 1];
}

int t501_config_load(t501_config *cfg, const char *path)
{
    FILE *f = fopen(path, "r");
    if (!f)
        return -errno;

    char line[T501_LINE_MAX];
    char section[64] = "";

    while (fgets(line, sizeof(line), f)) {
        char *p = line;
        while (isspace((unsigned char)*p)) p++;
        if (*p == '#' || *p == ';' || *p == '\0')
            continue;
        char *end = p + strlen(p);
        while (end > p && isspace((unsigned char)end[-1])) *--end = '\0';
        if (*p == '[') {
            char *close = strchr(p, ']');
            if (close) {
                *close = '\0';
                snprintf(section, sizeof(section), "%s", p + 1);
            }
            continue;
        }
        char *eq = strchr(p, '=');
        if (!eq)
            continue;
        *eq = '\0';
        char *key = p;
        char *val = eq + 1;
        char *kend = key + strlen(key);
        while (kend > key && isspace((unsigned char)kend[-1])) *--kend = '\0';
        while (isspace((unsigned char)*val)) val++;

        if (!strcmp(section, "device")) {
            if (!strcmp(key, "usb_path")) snprintf(cfg->usb_path, sizeof(cfg->usb_path), "%s", val);
            else if (!strcmp(key, "data_interface")) cfg->if_data = (int)strtol(val, NULL, 0);
            else if (!strcmp(key, "ctrl_interface")) cfg->if_ctrl = (int)strtol(val, NULL, 0);
            else if (!strcmp(key, "endpoint")) cfg->ep_data = (int)strtol(val, NULL, 0);
            else if (!strcmp(key, "usb_reset")) cfg->do_reset = (int)strtol(val, NULL, 0);
            else if (!strcmp(key, "keys_enabled")) cfg->keys_enabled = (int)strtol(val, NULL, 0);
        } else if (!strcmp(section, "mode_switch")) {
            if (!strcmp(key, "report")) set_hex_report(cfg, val);
            else if (!strcmp(key, "wvalue")) cfg->ms_wvalue = (int)strtol(val, NULL, 0);
            else if (!strcmp(key, "windex")) cfg->ms_windex = (int)strtol(val, NULL, 0);
        } else if (!strcmp(section, "tablet")) {
            int v4[4];
            if (!strcmp(key, "x_max_raw")) cfg->x_max_raw = (int)strtol(val, NULL, 0);
            else if (!strcmp(key, "y_max_raw")) cfg->y_max_raw = (int)strtol(val, NULL, 0);
            else if (!strcmp(key, "area")) { parse_num_list(val, v4); cfg->area_x0 = v4[0]; cfg->area_y0 = v4[1]; cfg->area_x1 = v4[2]; cfg->area_y1 = v4[3]; }
            else if (!strcmp(key, "width_mm")) cfg->width_mm = strtod(val, NULL);
            else if (!strcmp(key, "height_mm")) cfg->height_mm = strtod(val, NULL);
            else if (!strcmp(key, "out_max_x")) cfg->out_max_x = (int)strtol(val, NULL, 0);
            else if (!strcmp(key, "out_max_y")) cfg->out_max_y = (int)strtol(val, NULL, 0);
            else if (!strcmp(key, "smoothing")) cfg->smoothing = strtod(val, NULL);
            else if (!strcmp(key, "proximity_timeout_ms")) cfg->proximity_timeout_ms = (int)strtol(val, NULL, 0);
        } else if (!strcmp(section, "pressure")) {
            if (!strcmp(key, "invert")) cfg->pressure_invert = (int)strtol(val, NULL, 0);
            else if (!strcmp(key, "base_raw")) cfg->pressure_base = (int)strtol(val, NULL, 0);
            else if (!strcmp(key, "min_raw")) cfg->pressure_min_raw = (int)strtol(val, NULL, 0);
            else if (!strcmp(key, "deadzone")) cfg->pressure_deadzone = (int)strtol(val, NULL, 0);
            else if (!strcmp(key, "max")) cfg->pressure_max = (int)strtol(val, NULL, 0);
            else if (!strcmp(key, "gamma")) cfg->pressure_gamma = strtod(val, NULL);
        } else if (!strcmp(section, "pen_buttons")) {
            if (!strcmp(key, "none_raw")) cfg->pen_none_raw = (int)strtol(val, NULL, 0);
            else if (!strcmp(key, "button1_raw")) cfg->pen_btn1_raw = (int)strtol(val, NULL, 0);
            else if (!strcmp(key, "button2_raw")) cfg->pen_btn2_raw = (int)strtol(val, NULL, 0);
            else if (!strcmp(key, "button1")) snprintf(cfg->pen_btn1_action, sizeof(cfg->pen_btn1_action), "%s", val);
            else if (!strcmp(key, "button2")) snprintf(cfg->pen_btn2_action, sizeof(cfg->pen_btn2_action), "%s", val);
        } else if (!strcmp(section, "express_keys")) {
            int bit = (int)strtol(key, NULL, 0);
            if (bit >= 0 && bit < T501_MAX_KEYMAP)
                snprintf(cfg->key_map[bit], sizeof(cfg->key_map[bit]), "%s", val);
        }
    }
    fclose(f);
    return 0;
}

/* id-6 record 1 (verified 2026-09-06 against /tmp/stock.csv):
 * [0]=06 [1:3]=X BE [3:5]=Y BE (bit15=top-margin flag, mask it)
 * [5:7]=pressure BE inverted [7],[8]=tilt? [9]=pen buttons [10]=status
 * [11]=keys hi [12]=keys lo [13:17]=? [17]=00 [18:20]=ffff [20:22]=0d0a */
int t501_decode(const uint8_t *buf, int len, t501_packet *pkt)
{
    if (len < 13)
        return -1;
    memset(pkt, 0, sizeof(*pkt));
    pkt->id = buf[0];
    pkt->x_raw = ((int)buf[1] << 8) | buf[2];
    pkt->y_raw = (((int)buf[3] << 8) | buf[4]) & 0x7FFF;
    pkt->pressure_raw = ((int)buf[5] << 8) | buf[6];
    pkt->pen_buttons = buf[9];
    pkt->tablet_buttons = ((uint16_t)buf[11] << 8) | buf[12];
    pkt->status = buf[10];
    pkt->valid = 1;
    return 0;
}

int t501_pressure_norm(const t501_config *cfg, int raw)
{
    int span = cfg->pressure_base - cfg->pressure_min_raw;
    if (span <= 0)
        span = 1;
    int p = cfg->pressure_invert ? cfg->pressure_base - raw : raw;
    if (p <= cfg->pressure_deadzone)
        return 0;
    if (p > span)
        p = span;
    double t = (double)(p - cfg->pressure_deadzone) / (double)(span - cfg->pressure_deadzone);
    if (t < 0) t = 0;
    if (t > 1) t = 1;
    if (cfg->pressure_gamma != 1.0)
        t = pow(t, cfg->pressure_gamma);
    return (int)(t * cfg->pressure_max + 0.5);
}
