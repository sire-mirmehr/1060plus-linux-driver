#define _GNU_SOURCE
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <unistd.h>
#include <signal.h>
#include <fcntl.h>
#include <errno.h>
#include <time.h>
#include <sys/ioctl.h>
#include <linux/usbdevice_fs.h>
#include "t501.h"
#include "device.h"

static volatile sig_atomic_t g_stop = 0;
static void on_signal(int sig) { (void)sig; g_stop = 1; }

static double now_ms(void)
{
    struct timespec ts;
    clock_gettime(CLOCK_MONOTONIC, &ts);
    return ts.tv_sec * 1000.0 + ts.tv_nsec / 1e6;
}

static void dump_rdesc(int fd, int iface)
{
    // GET_DESCRIPTOR(class report) on the given interface
    static uint8_t buf[4096];
    struct usbdevfs_ctrltransfer ct = {
        .bRequestType = 0x81,
        .bRequest = 0x06,
        .wValue = 0x2200,
        .wIndex = (uint16_t)iface,
        .wLength = sizeof(buf),
        .timeout = 1000,
        .data = buf,
    };
    int r = (int)ioctl(fd, USBDEVFS_CONTROL, &ct);
    if (r < 0) {
        fprintf(stderr, "rdesc if%d: %s\n", iface, strerror(errno));
        return;
    }
    printf("=== rdesc if%d (%d bytes) ===\n", iface, r);
    for (int i = 0; i < r; i++) {
        printf("%02x%s", buf[i], (i % 16 == 15) ? "\n" : " ");
    }
    printf("\n");
}

typedef struct {
    double t;
    const char *text;
} evt;

static const evt g_events[] = {
    { 0.0,  "IDLE (5s): hands off the tablet, pen away" },
    { 5.0,  "HOVER (5s): hold pen ~5mm above the CENTER, do NOT touch" },
    { 10.0, "LIGHT TOUCH (6s): rest the pen on the CENTER, minimal pressure, still" },
    { 16.0, "HARD PRESS (6s): push down HARD on the CENTER, keep still" },
    { 22.0, "SLIDE X (8s): touch, then slowly slide LEFT edge to RIGHT edge" },
    { 30.0, "SLIDE Y (8s): touch, then slowly slide TOP edge to BOTTOM edge" },
    { 38.0, "TOP-LEFT corner (4s): touch and hold" },
    { 42.0, "TOP-RIGHT corner (4s): touch and hold" },
    { 46.0, "BOTTOM-LEFT corner (4s): touch and hold" },
    { 50.0, "BOTTOM-RIGHT corner (4s): touch and hold" },
    { 54.0, "PEN BUTTON 1 (4s): hold ONLY the 1st pen button, pen in center" },
    { 58.0, "PEN BUTTON 2 (4s): hold ONLY the 2nd pen button, pen in center" },
    { 62.0, "hover center, no buttons (3s)" },
    { 65.0,  "EXPRESS KEY 1/14 (3.5s): the LEFTMOST key — press, hold ~2s, release" },
    { 68.5,  "EXPRESS KEY 2/14 (3.5s): the next key to the right" },
    { 72.0,  "EXPRESS KEY 3/14 (3.5s): the 3rd key" },
    { 75.5,  "EXPRESS KEY 4/14 (3.5s): the 4th key" },
    { 79.0,  "EXPRESS KEY 5/14 (3.5s): the 5th key" },
    { 82.5,  "EXPRESS KEY 6/14 (3.5s): the 6th key" },
    { 86.0,  "EXPRESS KEY 7/14 (3.5s): the 7th key" },
    { 89.5,  "EXPRESS KEY 8/14 (3.5s): the 8th key" },
    { 93.0,  "EXPRESS KEY 9/14 (3.5s): the 9th key" },
    { 96.5,  "EXPRESS KEY 10/14 (3.5s): the 10th key" },
    { 100.0, "EXPRESS KEY 11/14 (3.5s): the 11th key" },
    { 103.5, "EXPRESS KEY 12/14 (3.5s): the 12th key" },
    { 107.0, "EXPRESS KEY 13/14 (3.5s): the 13th key (if it exists)" },
    { 110.5, "EXPRESS KEY 14/14 (3.5s): the 14th key (if it exists)" },
    { 114.0, "IDLE (5s): hands off — finishing" },
};
#define N_EVENTS (sizeof(g_events) / sizeof(g_events[0]))
#define SCRIPT_TOTAL 119.0

static void run_script(double t_ms)
{
    static size_t cur = 0;
    while (cur < N_EVENTS && t_ms >= g_events[cur].t * 1000.0) {
        fprintf(stderr, "\n    >>> %s\n", g_events[cur].text);
        fflush(stderr);
        cur++;
    }
}

static void usage(void)
{
    fprintf(stderr,
        "t501-capture [options]\n"
        "  -c FILE   config (default t501.ini)\n"
        "  -o FILE   write CSV here (default stdout)\n"
        "  -s SECS   seconds to capture (default 30, ctrl-c to stop)\n"
        "  -e EP     override data endpoint (e.g. 0x83)\n"
        "  --dual    alternate reads between the 64B and 8B interrupt EPs, log which EP\n"
        "  --reset   send USBDEVFS_RESET after claiming (mx002 does this)\n"
        "  --rdesc   dump HID report descriptors of both interfaces and exit\n"
        "  --script  guided 54s calibration run: follow the printed on-screen steps\n"
        "  --phone   do NOT send mode switch (capture phone-mode traffic)\n"
        "  --no-claim  don't claim interfaces (uses existing state, e.g. already claimed)\n");
}

int main(int argc, char **argv)
{
    t501_config cfg;
    t501_config_defaults(&cfg);
    const char *cfgpath = "t501.ini";
    const char *outpath = NULL;
    double secs = 30;
    int do_switch = 1;
    int do_claim = 1;
    int do_dual = 0;
    int do_reset = 0;
    int do_rdesc = 0;
    int do_script = 0;
    int ep_override = -1;

    for (int i = 1; i < argc; i++) {
        if (!strcmp(argv[i], "-c") && i + 1 < argc) cfgpath = argv[++i];
        else if (!strcmp(argv[i], "-o") && i + 1 < argc) outpath = argv[++i];
        else if (!strcmp(argv[i], "-s") && i + 1 < argc) secs = atof(argv[++i]);
        else if (!strcmp(argv[i], "-e") && i + 1 < argc) ep_override = (int)strtol(argv[++i], NULL, 0);
        else if (!strcmp(argv[i], "--dual")) do_dual = 1;
        else if (!strcmp(argv[i], "--reset")) do_reset = 1;
        else if (!strcmp(argv[i], "--rdesc")) do_rdesc = 1;
        else if (!strcmp(argv[i], "--script")) do_script = 1;
        else if (!strcmp(argv[i], "--phone")) do_switch = 0;
        else if (!strcmp(argv[i], "--no-claim")) do_claim = 0;
        else { usage(); return 2; }
    }
    if (do_script)
        secs = SCRIPT_TOTAL;
    t501_config_load(&cfg, cfgpath);
    if (ep_override > 0)
        cfg.ep_data = ep_override;
    if (cfg.do_reset)
        do_reset = 1;

    char usbnode[256];
    char ifsysfs[8][32];
    if (t501_find_device(usbnode, sizeof(usbnode), ifsysfs, 8) < 0) {
        fprintf(stderr, "capture: tablet not found\n");
        return 1;
    }
    printf("capture: device %s\n", usbnode);

    int fd = open(usbnode, O_RDWR);
    if (fd < 0) {
        fprintf(stderr, "capture: open: %s\n", strerror(errno));
        return 1;
    }

    if (do_rdesc) {
        t501_claim_interface(fd, 1);
        t501_claim_interface(fd, 2);
        dump_rdesc(fd, 1);
        dump_rdesc(fd, 2);
        t501_release_interface(fd, 2);
        t501_release_interface(fd, 1);
        close(fd);
        return 0;
    }
    if (do_claim) {
        if (t501_claim_interface(fd, cfg.if_ctrl) < 0)
            fprintf(stderr, "capture: claim if%d: %s\n", cfg.if_ctrl, strerror(errno));
        if (t501_claim_interface(fd, cfg.if_data) < 0) {
            fprintf(stderr, "capture: claim if%d: %s\n", cfg.if_data, strerror(errno));
            return 1;
        }
    }
    if (do_reset) {
        printf("capture: sending USB reset...\n");
        if (t501_usb_reset(fd) < 0)
            fprintf(stderr, "capture: reset failed: %s\n", strerror(errno));
        usleep(500000);
        // the reset drops our interface claims (kernel rebinds hid-generic):
        // re-claim before doing anything else, like mx002 does
        if (t501_claim_interface(fd, cfg.if_ctrl) < 0)
            fprintf(stderr, "capture: re-claim if%d: %s\n", cfg.if_ctrl, strerror(errno));
        if (t501_claim_interface(fd, cfg.if_data) < 0)
            fprintf(stderr, "capture: re-claim if%d: %s\n", cfg.if_data, strerror(errno));
        printf("capture: interfaces re-claimed after reset\n");
    }
    if (do_switch && cfg.ms_len > 0) {
        int r = t501_send_mode_switch(fd, &cfg);
        printf("capture: mode switch -> %d\n", r);
    }

    // dual mode: pair the configured EP with the other HID interrupt IN EP
    int ep_a = cfg.ep_data;
    int ep_b = (ep_a == 0x83) ? 0x85 : 0x83;

    FILE *out = outpath ? fopen(outpath, "w") : stdout;
    if (!out) {
        fprintf(stderr, "capture: open output: %s\n", strerror(errno));
        return 1;
    }
    fprintf(out, "t_ms,ep,len,id,x_raw,y_raw,p_raw,pen_btn,keys_raw,p_norm,x_map,y_map,hex\n");

    signal(SIGINT, on_signal);
    signal(SIGTERM, on_signal);

    uint8_t buf[64];
    double t0;
    long n = 0;
    long tries = 0;
    long n_err = 0;
    if (do_script) {
        fprintf(stderr, "\n=== CALIBRATION SCHEDULE — ~2 minutes, follow in real time ===\n");
        for (size_t i = 0; i < N_EVENTS; i++)
            fprintf(stderr, "  %5.1fs  %s\n", g_events[i].t, g_events[i].text);
        fprintf(stderr, "Keys are numbered by PHYSICAL POSITION starting from the left.\n");
        for (int i = 8; i > 0; i--) {
            fprintf(stderr, "starting in %d...\n", i);
            fflush(stderr);
            sleep(1);
        }
    }
    t0 = now_ms();
    double last_hb = t0;
    while (!g_stop && now_ms() - t0 < secs * 1000.0) {
        int ep = ep_a;
        if (do_dual) {
            ep = (tries++ & 1) ? ep_b : ep_a;
        }
        int r = t501_read_packet(fd, ep, buf, 64, do_dual ? 10 : 50);
        if (do_script)
            run_script(now_ms() - t0);
        if (r < 0) {
            if (n_err++ < 5)
                fprintf(stderr, "capture: read ep 0x%02x: %s\n", ep, strerror(errno));
            if (errno != ETIMEDOUT && errno != EAGAIN) {
                fprintf(stderr, "capture: fatal read error, stopping\n");
                break;
            }
            continue;
        }
        if (r == 0) {
            double now = now_ms();
            if (now - last_hb >= 3.0) {
                fprintf(stderr, "capture: ... %lds, %ld packets (last ep 0x%02x)\n",
                        (long)((now - t0) / 1000), n, ep);
                last_hb = now;
            }
            continue;
        }
        double t = now_ms() - t0;
        t501_packet pkt;
        int ok = t501_decode(buf, r, &pkt) == 0;
        fprintf(out, "%.1f,0x%02x,%d,", t, ep, r);
        if (ok) {
            fprintf(out, "%d,%d,%d,%d,%d,%d,%d,%d,%d,",
                    pkt.id, pkt.x_raw, pkt.y_raw, pkt.pressure_raw,
                    pkt.pen_buttons, pkt.tablet_buttons,
                    t501_pressure_norm(&cfg, pkt.pressure_raw),
                    pkt.x_raw, pkt.y_raw);
        } else {
            fprintf(out, "?,?,?,?,?,?,?,?,?,");
        }
        for (int i = 0; i < r; i++)
            fprintf(out, "%02x", buf[i]);
        fprintf(out, "\n");
        fflush(out);
        n++;
    }
    printf("capture: %ld packets (ep_a=0x%02x ep_b=0x%02x dual=%d reset=%d switch=%d)\n",
           n, ep_a, ep_b, do_dual, do_reset, do_switch);
    if (out != stdout)
        fclose(out);

    if (do_claim) {
        t501_release_interface(fd, cfg.if_data);
        t501_release_interface(fd, cfg.if_ctrl);
        for (int i = 0; i < 8; i++)
            if (ifsysfs[i][0])
                t501_rebind_interface(ifsysfs[i]);
    }
    close(fd);
    return 0;
}
