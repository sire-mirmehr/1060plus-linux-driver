// synthetic pen traffic through the real uinput path (validation without physical pen)
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <unistd.h>
#include <errno.h>
#include <linux/uinput.h>
#include "t501.h"
#include "uinput.h"

int main(void)
{
    t501_config cfg;
    t501_config_defaults(&cfg);
    cfg.smoothing = 0;

    int pen = t501_uinput_create_pen(&cfg);
    if (pen < 0) { perror("pen"); return 1; }
    int keys = t501_uinput_create_keys(&cfg);
    if (keys < 0) { perror("keys"); return 1; }
    sleep(1);

    for (int i = 0; i <= 10; i++) {
        int x = i * 100, y = i * 50;
        t501_uinput_key(pen, BTN_TOOL_PEN, 1);
        t501_uinput_key(pen, BTN_TOUCH, i > 2);
        t501_uinput_pen(pen, x, y, i > 2 ? (i - 2) * 400 : 0);
        t501_uinput_syn(pen);
        usleep(20000);
    }
    t501_uinput_key(pen, BTN_STYLUS, 1);
    t501_uinput_syn(pen);
    usleep(50000);
    t501_uinput_key(pen, BTN_STYLUS, 0);
    t501_uinput_key(pen, BTN_STYLUS2, 1);
    t501_uinput_syn(pen);
    usleep(50000);
    t501_uinput_key(pen, BTN_STYLUS2, 0);
    t501_uinput_key(pen, BTN_TOOL_PEN, 0);
    t501_uinput_key(pen, BTN_TOUCH, 0);
    t501_uinput_pen(pen, 0, 0, 0);
    t501_uinput_syn(pen);

    t501_uinput_key(keys, KEY_TAB, 1);
    t501_uinput_syn(keys);
    usleep(50000);
    t501_uinput_key(keys, KEY_TAB, 0);
    t501_uinput_syn(keys);

    sleep(1);
    ioctl(pen, UI_DEV_DESTROY);
    ioctl(keys, UI_DEV_DESTROY);
    close(pen);
    close(keys);
    printf("synthetic sequence done\n");
    return 0;
}
