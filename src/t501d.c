#define _GNU_SOURCE
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <unistd.h>
#include <signal.h>
#include <fcntl.h>
#include <errno.h>
#include <time.h>
#include <dirent.h>
#include <math.h>
#include <linux/input.h>
#include <linux/uinput.h>
#include <sys/ioctl.h>
#include "t501.h"
#include "uinput.h"
#include "device.h"

static volatile sig_atomic_t g_stop = 0;
static void on_signal(int sig)
{
    (void)sig;
    g_stop = 1;
}

static double now_ms(void)
{
    struct timespec ts;
    clock_gettime(CLOCK_MONOTONIC, &ts);
    return ts.tv_sec * 1000.0 + ts.tv_nsec / 1e6;
}

typedef struct {
    char name[64];
    int codes[8];
    int n_codes;
} keycombo;

static keycombo g_keymap[T501_MAX_KEYMAP];
static keycombo g_penmap[2];

static int resolve_combo(const char *spec, keycombo *kc)
{
    snprintf(kc->name, sizeof(kc->name), "%s", spec);
    kc->n_codes = 0;
    char tmp[128];
    snprintf(tmp, sizeof(tmp), "%s", spec);
    char *save = NULL;
    for (char *tok = strtok_r(tmp, "+", &save); tok; tok = strtok_r(NULL, "+", &save)) {
        int c = t501_keycode_by_name(tok);
        if (c == -1) {
            fprintf(stderr, "t501d: unknown key '%s' in '%s'\n", tok, spec);
            return -1;
        }
        if (kc->n_codes < 8)
            kc->codes[kc->n_codes++] = c;
    }
    return 0;
}

static void press_combo(int fd, keycombo *kc, int down)
{
    if (fd < 0)
        return;
    int emitted = 0;
    for (int i = 0; i < kc->n_codes; i++) {
        int c = kc->codes[i];
        if (c == -2) {
            if (down)
                t501_uinput_wheel(fd, strstr(kc->name, "wheel_up") ? 1 : -1);
            emitted = 1;
        } else {
            t501_uinput_key(fd, c, down);
            emitted = 1;
        }
    }
    if (emitted)
        t501_uinput_syn(fd);
}

/* release every key we may have pressed, so the daemon can never leave the
 * user's keyboard with stuck modifiers (this killed the keyboard once) */
static void release_all_keys(int fd)
{
    if (fd < 0)
        return;
    for (int i = 0; i < T501_MAX_KEYMAP; i++) {
        for (int j = 0; j < g_keymap[i].n_codes; j++) {
            int c = g_keymap[i].codes[j];
            if (c != -2)
                t501_uinput_key(fd, c, 0);
        }
    }
    for (int i = 0; i < 2; i++) {
        for (int j = 0; j < g_penmap[i].n_codes; j++) {
            int c = g_penmap[i].codes[j];
            if (c != -2)
                t501_uinput_key(fd, c, 0);
        }
    }
    t501_uinput_syn(fd);
}

static void build_maps(const t501_config *cfg)
{
    for (int i = 0; i < T501_MAX_KEYMAP; i++)
        resolve_combo(cfg->key_map[i], &g_keymap[i]);
    resolve_combo(cfg->pen_btn1_action, &g_penmap[0]);
    resolve_combo(cfg->pen_btn2_action, &g_penmap[1]);
}

static int map_raw(int v, int raw0, int raw1, int out_max)
{
    if (raw1 <= raw0)
        return 0;
    if (v < raw0) v = raw0;
    if (v > raw1) v = raw1;
    return (int)((int64_t)(v - raw0) * out_max / (raw1 - raw0));
}

static void pen_release(int pen_fd, int *touch_state)
{
    t501_uinput_key(pen_fd, BTN_TOOL_PEN, 0);
    if (*touch_state) {
        t501_uinput_key(pen_fd, BTN_TOUCH, 0);
        *touch_state = 0;
    }
    t501_uinput_key(pen_fd, BTN_STYLUS, 0);
    t501_uinput_key(pen_fd, BTN_STYLUS2, 0);
    t501_uinput_syn(pen_fd);
}

static void rebind_all(char ifsysfs[][32], size_t n)
{
    for (size_t i = 0; i < n; i++)
        t501_rebind_interface(ifsysfs[i]);
}

static int list_interfaces(char ifsysfs[][32], size_t max)
{
    size_t n = 0;
    DIR *d = opendir("/sys/bus/usb/devices");
    if (!d)
        return 0;
    struct dirent *e;
    while ((e = readdir(d)) && n < max) {
        if (!strchr(e->d_name, ':'))
            continue;
        snprintf(ifsysfs[n++], 32, "%s", e->d_name);
    }
    closedir(d);
    return (int)n;
}

static int run(const t501_config *cfg)
{
    char usbnode[256];
    char ifsysfs[8][32];
    size_t nifs = 0;

    if (strcmp(cfg->usb_path, "auto") == 0) {
        nifs = 8;
        if (t501_find_device(usbnode, sizeof(usbnode), ifsysfs, nifs) < 0) {
            fprintf(stderr, "t501d: tablet 08f2:6811 not found\n");
            return 1;
        }
        nifs = 8;
        for (size_t i = 0; i < 8; i++)
            ifsysfs[i][0] = '\0';
        nifs = (size_t)list_interfaces(ifsysfs, 8);
    } else {
        snprintf(usbnode, sizeof(usbnode), "%s", cfg->usb_path);
        nifs = (size_t)list_interfaces(ifsysfs, 8);
    }

    int fd = open(usbnode, O_RDWR);
    if (fd < 0) {
        fprintf(stderr, "t501d: open %s: %s\n", usbnode, strerror(errno));
        return 1;
    }
    printf("t501d: using %s\n", usbnode);

    if (cfg->do_reset) {
        if (t501_usb_reset(fd) < 0)
            fprintf(stderr, "t501d: usb reset failed: %s\n", strerror(errno));
        usleep(150000);
    }

    if (t501_claim_interface(fd, cfg->if_ctrl) < 0)
        fprintf(stderr, "t501d: claim if%d: %s\n", cfg->if_ctrl, strerror(errno));
    if (t501_claim_interface(fd, cfg->if_data) < 0) {
        fprintf(stderr, "t501d: claim if%d: %s\n", cfg->if_data, strerror(errno));
        close(fd);
        return 1;
    }
    printf("t501d: interfaces %d,%d claimed\n", cfg->if_ctrl, cfg->if_data);

    if (cfg->ms_len > 0) {
        int r = t501_send_mode_switch(fd, cfg);
        if (r < 0)
            fprintf(stderr, "t501d: mode switch failed: %s\n", strerror(errno));
        else
            printf("t501d: mode switch sent (%d bytes)\n", r);
    }

    int pen_fd = t501_uinput_create_pen(cfg);
    if (pen_fd < 0) {
        fprintf(stderr, "t501d: cannot create uinput pen: %s\n", strerror(errno));
        t501_release_interface(fd, cfg->if_data);
        t501_release_interface(fd, cfg->if_ctrl);
        close(fd);
        rebind_all(ifsysfs, nifs);
        return 1;
    }
    int keys_fd = -1;
    if (cfg->keys_enabled) {
        keys_fd = t501_uinput_create_keys(cfg);
        if (keys_fd < 0) {
            fprintf(stderr, "t501d: cannot create uinput keys: %s\n", strerror(errno));
            ioctl(pen_fd, UI_DEV_DESTROY);
            close(pen_fd);
            t501_release_interface(fd, cfg->if_data);
            t501_release_interface(fd, cfg->if_ctrl);
            close(fd);
            rebind_all(ifsysfs, nifs);
            return 1;
        }
    } else {
        printf("t501d: express-key device disabled (keys_enabled=0)\n");
    }
    printf("t501d: virtual devices created, running\n");

    build_maps(cfg);

    uint16_t last_keys = 0xFFFF;
    int pen_state = 0;
    int touch_state = 0;
    int btn_state[2] = {0, 0};
    int last_px = -1, last_py = -1, last_pp = -1;
    double last_seen = now_ms();
    int fx = -1, fy = -1;
    const double alpha = cfg->smoothing;

    uint8_t buf[64];
    int consec_errs = 0;
    while (!g_stop) {
        int r = t501_read_packet(fd, cfg->ep_data, buf, 64, 25);
        if (r < 0) {
            fprintf(stderr, "t501d: read error (%s), retrying\n", strerror(errno));
            if (++consec_errs >= 5) {
                fprintf(stderr, "t501d: giving up after repeated read errors\n");
                break;
            }
            usleep(200000);
            continue;
        }
        consec_errs = 0;
        double tnow = now_ms();

        if (r == 0) {
            if (pen_state && tnow - last_seen > cfg->proximity_timeout_ms) {
                pen_release(pen_fd, &touch_state);
                pen_state = 0;
                btn_state[0] = btn_state[1] = 0;
                fx = fy = -1;
                last_pp = -1;
            }
            continue;
        }

        t501_packet pkt;
        if (t501_decode(buf, r, &pkt) < 0)
            continue;

        // out of range: record carries a countdown in [5:7], not pressure.
        // do NOT refresh last_seen - let the proximity timeout release the pen.
        if (pkt.status == T501_STAT_OOR)
            continue;
        last_seen = tnow;

        uint16_t keys = (uint16_t)(pkt.tablet_buttons | T501_KEYS_IDLE_MASK);
        for (int i = 0; i < T501_MAX_KEYMAP; i++) {
            int was = (last_keys >> i) & 1;
            int is = (keys >> i) & 1;
            if (was != is)
                press_combo(keys_fd, &g_keymap[i], is ? 1 : 0);
        }
        last_keys = keys;

        int b1 = (pkt.pen_buttons == cfg->pen_btn1_raw);
        int b2 = (pkt.pen_buttons == cfg->pen_btn2_raw);
        if (b1 != btn_state[0]) {
            if (!strcmp(g_penmap[0].name, "stylus1"))
                t501_uinput_key(pen_fd, BTN_STYLUS, b1);
            else
                press_combo(keys_fd, &g_penmap[0], b1);
            btn_state[0] = b1;
            t501_uinput_syn(pen_fd);
        }
        if (b2 != btn_state[1]) {
            if (!strcmp(g_penmap[1].name, "stylus2"))
                t501_uinput_key(pen_fd, BTN_STYLUS2, b2);
            else
                press_combo(keys_fd, &g_penmap[1], b2);
            btn_state[1] = b2;
            t501_uinput_syn(pen_fd);
        }

        int p = t501_pressure_norm(cfg, pkt.pressure_raw);
        int x = map_raw(pkt.x_raw, cfg->area_x0, cfg->area_x1, cfg->out_max_x);
        int y = map_raw(pkt.y_raw, cfg->area_y0, cfg->area_y1, cfg->out_max_y);

        if (fx < 0) {
            fx = x;
            fy = y;
        }
        if (alpha > 0.0 && alpha < 1.0) {
            fx += (int)lround(alpha * (x - fx));
            fy += (int)lround(alpha * (y - fy));
        } else {
            fx = x;
            fy = y;
        }

        if (!pen_state) {
            t501_uinput_key(pen_fd, BTN_TOOL_PEN, 1);
            pen_state = 1;
            last_px = -1;
        }
        // touch requires the device's own status byte (05 = touching);
        // pressure alone wobbles below the base while hovering/key-pressing
        int touch = (pkt.status == T501_STAT_TOUCH) && p > 0;
        if (touch != touch_state) {
            t501_uinput_key(pen_fd, BTN_TOUCH, touch);
            touch_state = touch;
        }
        if (fx != last_px || fy != last_py || p != last_pp) {
            t501_uinput_pen(pen_fd, fx, fy, p);
            last_px = fx;
            last_py = fy;
            last_pp = p;
        }
        t501_uinput_syn(pen_fd);
    }

    if (pen_state)
        pen_release(pen_fd, &touch_state);
    release_all_keys(keys_fd);

    if (keys_fd >= 0) {
        ioctl(keys_fd, UI_DEV_DESTROY);
        close(keys_fd);
    }
    ioctl(pen_fd, UI_DEV_DESTROY);
    close(pen_fd);
    t501_release_interface(fd, cfg->if_data);
    t501_release_interface(fd, cfg->if_ctrl);
    close(fd);
    rebind_all(ifsysfs, nifs);
    printf("t501d: stopped\n");
    return 0;
}

int main(int argc, char **argv)
{
    setvbuf(stdout, NULL, _IOLBF, 0);
    setvbuf(stderr, NULL, _IOLBF, 0);
    t501_config cfg;
    t501_config_defaults(&cfg);
    const char *cfgpath = argc > 1 ? argv[1] : "t501.ini";
    if (t501_config_load(&cfg, cfgpath) < 0)
        fprintf(stderr, "t501d: config %s: %s (using defaults)\n", cfgpath, strerror(errno));

    signal(SIGINT, on_signal);
    signal(SIGTERM, on_signal);
    return run(&cfg);
}
