#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <fcntl.h>
#include <unistd.h>
#include <errno.h>
#include <dirent.h>
#include <sys/ioctl.h>
#include <linux/usbdevice_fs.h>
#include "t501.h"
#include "device.h"

static int read_sysfs(const char *path, char *buf, size_t n)
{
    FILE *f = fopen(path, "r");
    if (!f)
        return -1;
    size_t r = fread(buf, 1, n - 1, f);
    fclose(f);
    buf[r] = '\0';
    while (r && (buf[r - 1] == '\n' || buf[r - 1] == ' '))
        buf[--r] = '\0';
    return 0;
}

int t501_find_device(char *usbnode, size_t n, char ifsysfs[][32], size_t max_ifs)
{
    DIR *d = opendir("/sys/bus/usb/devices");
    if (!d)
        return -1;
    struct dirent *e;
    int found = -1;
    while ((e = readdir(d))) {
        if (e->d_name[0] == '.')
            continue;
        char base[256];
        snprintf(base, sizeof(base), "/sys/bus/usb/devices/%s", e->d_name);
        char vid[16], pid[16];
        char p[300];
        snprintf(p, sizeof(p), "%s/idVendor", base);
        if (read_sysfs(p, vid, sizeof(vid)) < 0)
            continue;
        snprintf(p, sizeof(p), "%s/idProduct", base);
        if (read_sysfs(p, pid, sizeof(pid)) < 0)
            continue;
        if (strtol(vid, NULL, 16) != T501_VID || strtol(pid, NULL, 16) != T501_PID)
            continue;
        if (strchr(e->d_name, ':'))
            continue;

        char busnum[16], devnum[16];
        snprintf(p, sizeof(p), "%s/busnum", base);
        if (read_sysfs(p, busnum, sizeof(busnum)) < 0)
            continue;
        snprintf(p, sizeof(p), "%s/devnum", base);
        if (read_sysfs(p, devnum, sizeof(devnum)) < 0)
            continue;
        snprintf(usbnode, n, "/dev/bus/usb/%03d/%03d", (int)strtol(busnum, NULL, 10), (int)strtol(devnum, NULL, 10));

        size_t ifs = 0;
        DIR *di = opendir(base);
        if (di) {
            struct dirent *ie;
            while ((ie = readdir(di)) && ifs < max_ifs) {
                const char *colon = strchr(ie->d_name, ':');
                if (!colon)
                    continue;
                snprintf(ifsysfs[ifs++], 32, "%s", ie->d_name);
            }
            closedir(di);
        }
        found = 0;
        break;
    }
    closedir(d);
    return found;
}

int t501_claim_interface(int fd, int iface)
{
    struct usbdevfs_disconnect_claim dc = {0};
    dc.interface = (unsigned int)iface;
    dc.flags = 0;
    if (ioctl(fd, USBDEVFS_DISCONNECT_CLAIM, &dc) < 0) {
        unsigned int i = (unsigned int)iface;
        if (ioctl(fd, USBDEVFS_CLAIMINTERFACE, &i) < 0)
            return -1;
    }
    return 0;
}

int t501_release_interface(int fd, int iface)
{
    unsigned int i = (unsigned int)iface;
    return ioctl(fd, USBDEVFS_RELEASEINTERFACE, &i);
}

int t501_send_mode_switch(int fd, const t501_config *cfg)
{
    if (cfg->ms_len <= 0)
        return 0;
    uint8_t buf[64];
    memcpy(buf, cfg->ms_report, (size_t)cfg->ms_len);
    struct usbdevfs_ctrltransfer ct = {
        .bRequestType = 0x21,
        .bRequest = 0x09,
        .wValue = (uint16_t)cfg->ms_wvalue,
        .wIndex = (uint16_t)cfg->ms_windex,
        .wLength = (uint16_t)cfg->ms_len,
        .timeout = 1000,
        .data = buf,
    };
    return (int)ioctl(fd, USBDEVFS_CONTROL, &ct);
}

int t501_read_packet(int fd, int ep, uint8_t *buf, int len, int timeout_ms)
{
    struct usbdevfs_bulktransfer bl = {
        .ep = (unsigned int)ep,
        .len = (unsigned int)len,
        .timeout = (unsigned int)timeout_ms,
        .data = buf,
    };
    int r = (int)ioctl(fd, USBDEVFS_BULK, &bl);
    if (r < 0 && (errno == ETIMEDOUT || errno == EAGAIN))
        return 0;
    return r;
}

int t501_usb_reset(int fd)
{
    return ioctl(fd, USBDEVFS_RESET);
}

static int write_sysfs_line(const char *path, const char *val)
{
    int fd = open(path, O_WRONLY);
    if (fd < 0)
        return -1;
    ssize_t r = write(fd, val, strlen(val));
    close(fd);
    return r < 0 ? -1 : 0;
}

int t501_rebind_interface(const char *ifname)
{
    char path[256];
    char link[256];
    snprintf(path, sizeof(path), "/sys/bus/usb/devices/%s/driver", ifname);
    ssize_t l = readlink(path, link, sizeof(link) - 1);
    if (l > 0) {
        link[l] = '\0';
        return 0;
    }
    if (write_sysfs_line("/sys/bus/usb/drivers/usbhid/bind", ifname) == 0)
        return 0;
    char busdev[64];
    snprintf(busdev, sizeof(busdev), "%s", ifname);
    char *colon = strchr(busdev, ':');
    if (colon)
        *colon = '\0';
    return write_sysfs_line("/sys/bus/usb/drivers_probe", busdev);
}
