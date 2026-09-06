#ifndef T501_UINPUT_H
#define T501_UINPUT_H

#include "t501.h"

int t501_uinput_create_pen(const t501_config *cfg);
int t501_uinput_create_keys(const t501_config *cfg);
void t501_uinput_pen(int fd, int x, int y, int pressure);
void t501_uinput_key(int fd, int code, int val);
void t501_uinput_wheel(int fd, int val);
void t501_uinput_syn(int fd);
int t501_keycode_by_name(const char *name);

#endif
