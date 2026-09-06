#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <fcntl.h>
#include <unistd.h>
#include <errno.h>
#include <linux/uinput.h>
#include "t501.h"
#include "uinput.h"

typedef struct {
    const char *name;
    unsigned int code;
} keyname;

static const keyname keytab[] = {
    {"esc", KEY_ESC}, {"tab", KEY_TAB}, {"space", KEY_SPACE}, {"enter", KEY_ENTER},
    {"ctrl", KEY_LEFTCTRL}, {"alt", KEY_LEFTALT}, {"shift", KEY_LEFTSHIFT},
    {"super", KEY_LEFTMETA},
    {"minus", KEY_MINUS}, {"equal", KEY_EQUAL}, {"[", KEY_LEFTBRACE}, {"]", KEY_RIGHTBRACE},
    {"backslash", KEY_BACKSLASH}, {"semicolon", KEY_SEMICOLON}, {"quote", KEY_APOSTROPHE},
    {",", KEY_COMMA}, {".", KEY_DOT}, {"/", KEY_SLASH}, {"backspace", KEY_BACKSPACE},
    {"delete", KEY_DELETE}, {"up", KEY_UP}, {"down", KEY_DOWN}, {"left", KEY_LEFT},
    {"right_arrow", KEY_RIGHT}, {"home", KEY_HOME}, {"end", KEY_END},
    {"pageup", KEY_PAGEUP}, {"pagedown", KEY_PAGEDOWN},
    {"a", KEY_A}, {"b", KEY_B}, {"c", KEY_C}, {"d", KEY_D}, {"e", KEY_E}, {"f", KEY_F},
    {"g", KEY_G}, {"h", KEY_H}, {"i", KEY_I}, {"j", KEY_J}, {"k", KEY_K}, {"l", KEY_L},
    {"m", KEY_M}, {"n", KEY_N}, {"o", KEY_O}, {"p", KEY_P}, {"q", KEY_Q}, {"r", KEY_R},
    {"s", KEY_S}, {"t", KEY_T}, {"u", KEY_U}, {"v", KEY_V}, {"w", KEY_W}, {"x", KEY_X},
    {"y", KEY_Y}, {"z", KEY_Z},
    {"0", KEY_0}, {"1", KEY_1}, {"2", KEY_2}, {"3", KEY_3}, {"4", KEY_4}, {"5", KEY_5},
    {"6", KEY_6}, {"7", KEY_7}, {"8", KEY_8}, {"9", KEY_9},
    {"f1", KEY_F1}, {"f2", KEY_F2}, {"f3", KEY_F3}, {"f4", KEY_F4}, {"f5", KEY_F5},
    {"f6", KEY_F6}, {"f7", KEY_F7}, {"f8", KEY_F8}, {"f9", KEY_F9}, {"f10", KEY_F10},
    {"f11", KEY_F11}, {"f12", KEY_F12},
    {"keypad0", KEY_KP0}, {"keypad1", KEY_KP1}, {"keypad2", KEY_KP2}, {"keypad3", KEY_KP3},
    {"keypad4", KEY_KP4}, {"keypad5", KEY_KP5}, {"keypad6", KEY_KP6}, {"keypad7", KEY_KP7},
    {"keypad8", KEY_KP8}, {"keypad9", KEY_KP9},
    {"keypadminus", KEY_KPMINUS}, {"keypadplus", KEY_KPPLUS},
    {"print", KEY_PRINT}, {"scrolllock", KEY_SCROLLLOCK}, {"pause", KEY_PAUSE},
    {"insert", KEY_INSERT}, {"next", KEY_NEXTSONG}, {"prev", KEY_PREVIOUSSONG},
    {"play", KEY_PLAYPAUSE}, {"volup", KEY_VOLUMEUP}, {"voldown", KEY_VOLUMEDOWN},
    {"mute", KEY_MUTE},
};

static int key_by_name(const char *name)
{
    for (size_t i = 0; i < sizeof(keytab) / sizeof(keytab[0]); i++)
        if (!strcmp(keytab[i].name, name))
            return (int)keytab[i].code;
    return -1;
}

int t501_keycode_by_name(const char *name)
{
    if (!strcmp(name, "wheel_up") || !strcmp(name, "wheel_down"))
        return -2;
    if (!strcmp(name, "left") || !strcmp(name, "right") || !strcmp(name, "middle") ||
        !strcmp(name, "stylus1") || !strcmp(name, "stylus2"))
        return 0x110 + (!strcmp(name, "left") ? 0 : !strcmp(name, "right") ? 1 : !strcmp(name, "middle") ? 2 : !strcmp(name, "stylus1") ? 0x3b : 0x3c);
    return key_by_name(name);
}

static void emit(int fd, int type, int code, int val)
{
    struct input_event ev = {0};
    ev.type = (uint16_t)type;
    ev.code = (uint16_t)code;
    ev.value = val;
    if (write(fd, &ev, sizeof(ev)) < 0)
        fprintf(stderr, "uinput emit: %s\n", strerror(errno));
}

void t501_uinput_syn(int fd)
{
    emit(fd, EV_SYN, SYN_REPORT, 0);
}

void t501_uinput_pen(int fd, int x, int y, int pressure)
{
    emit(fd, EV_ABS, ABS_X, x);
    emit(fd, EV_ABS, ABS_Y, y);
    emit(fd, EV_ABS, ABS_PRESSURE, pressure);
}

void t501_uinput_key(int fd, int code, int val)
{
    emit(fd, EV_KEY, code, val);
}

void t501_uinput_wheel(int fd, int val)
{
    emit(fd, EV_REL, REL_WHEEL, val);
}

static void add_keybits(int fd, const char *spec)
{
    char tmp[128];
    snprintf(tmp, sizeof(tmp), "%s", spec);
    char *save = NULL;
    for (char *tok = strtok_r(tmp, "+", &save); tok; tok = strtok_r(NULL, "+", &save)) {
        int code = t501_keycode_by_name(tok);
        if (code == -2)
            continue;
        if (code < 0)
            fprintf(stderr, "unknown key name '%s'\n", tok);
        else
            ioctl(fd, UI_SET_KEYBIT, code);
    }
}

int t501_uinput_create_pen(const t501_config *cfg)
{
    int fd = open("/dev/uinput", O_WRONLY | O_NONBLOCK);
    if (fd < 0)
        return -1;

    ioctl(fd, UI_SET_EVBIT, EV_ABS);
    ioctl(fd, UI_SET_EVBIT, EV_KEY);
    ioctl(fd, UI_SET_EVBIT, EV_SYN);

    double area_w_mm = cfg->width_mm * (double)(cfg->area_x1 - cfg->area_x0 + 1) / (double)(cfg->x_max_raw + 1);
    double area_h_mm = cfg->height_mm * (double)(cfg->area_y1 - cfg->area_y0 + 1) / (double)(cfg->y_max_raw + 1);
    if (area_w_mm <= 0) area_w_mm = cfg->width_mm;
    if (area_h_mm <= 0) area_h_mm = cfg->height_mm;

    struct uinput_abs_setup ax = {.code = ABS_X};
    ax.absinfo.maximum = cfg->out_max_x;
    ax.absinfo.resolution = (int)(cfg->out_max_x / area_w_mm);
    ioctl(fd, UI_ABS_SETUP, &ax);
    struct uinput_abs_setup ay = {.code = ABS_Y};
    ay.absinfo.maximum = cfg->out_max_y;
    ay.absinfo.resolution = (int)(cfg->out_max_y / area_h_mm);
    ioctl(fd, UI_ABS_SETUP, &ay);
    struct uinput_abs_setup ap = {.code = ABS_PRESSURE};
    ap.absinfo.maximum = cfg->pressure_max;
    ioctl(fd, UI_ABS_SETUP, &ap);

    ioctl(fd, UI_SET_KEYBIT, BTN_TOOL_PEN);
    ioctl(fd, UI_SET_KEYBIT, BTN_TOUCH);
    ioctl(fd, UI_SET_KEYBIT, BTN_STYLUS);
    ioctl(fd, UI_SET_KEYBIT, BTN_STYLUS2);
    ioctl(fd, UI_SET_KEYBIT, BTN_TOOL_RUBBER);

    struct uinput_setup us = {0};
    us.id.bustype = BUS_USB;
    us.id.vendor = T501_VID;
    us.id.product = T501_PID;
    snprintf(us.name, sizeof(us.name), "T501 Tablet Pen");
    if (ioctl(fd, UI_DEV_SETUP, &us) < 0 || ioctl(fd, UI_DEV_CREATE) < 0) {
        fprintf(stderr, "uinput pen create: %s\n", strerror(errno));
        close(fd);
        return -1;
    }
    return fd;
}

int t501_uinput_create_keys(const t501_config *cfg)
{
    int fd = open("/dev/uinput", O_WRONLY | O_NONBLOCK);
    if (fd < 0)
        return -1;

    ioctl(fd, UI_SET_EVBIT, EV_KEY);
    ioctl(fd, UI_SET_EVBIT, EV_REL);
    ioctl(fd, UI_SET_EVBIT, EV_SYN);

    ioctl(fd, UI_SET_RELBIT, REL_WHEEL);
    ioctl(fd, UI_SET_KEYBIT, BTN_LEFT);
    ioctl(fd, UI_SET_KEYBIT, BTN_RIGHT);
    ioctl(fd, UI_SET_KEYBIT, BTN_MIDDLE);

    for (int i = 0; i < T501_MAX_KEYMAP; i++)
        add_keybits(fd, cfg->key_map[i]);
    add_keybits(fd, cfg->pen_btn1_action);
    add_keybits(fd, cfg->pen_btn2_action);

    struct uinput_setup us = {0};
    us.id.bustype = BUS_USB;
    us.id.vendor = T501_VID;
    us.id.product = T501_PID + 1;
    snprintf(us.name, sizeof(us.name), "T501 Tablet Keys");
    if (ioctl(fd, UI_DEV_SETUP, &us) < 0 || ioctl(fd, UI_DEV_CREATE) < 0) {
        fprintf(stderr, "uinput keys create: %s\n", strerror(errno));
        close(fd);
        return -1;
    }
    return fd;
}
