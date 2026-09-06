#ifndef T501_DEVICE_H
#define T501_DEVICE_H

#include "t501.h"

int t501_find_device(char *usbnode, size_t n, char ifsysfs[][32], size_t max_ifs);
int t501_claim_interface(int fd, int iface);
int t501_release_interface(int fd, int iface);
int t501_send_mode_switch(int fd, const t501_config *cfg);
int t501_read_packet(int fd, int ep, uint8_t *buf, int len, int timeout_ms);
int t501_usb_reset(int fd);
int t501_rebind_interface(const char *ifname);

#endif
