#include <stdio.h>
#include <string.h>
#include <assert.h>
#include "t501.h"

static int fails = 0;
#define CHECK(cond) do { \
    if (!(cond)) { printf("FAIL %s:%d: %s\n", __FILE__, __LINE__, #cond); fails++; } \
} while (0)

static t501_packet decode_hex(const char *hex)
{
    uint8_t buf[64];
    int len = 0;
    const char *p = hex;
    while (*p && len < 64) {
        while (*p == ' ') p++;
        int hi = -1, lo = -1;
        if (*p >= '0' && *p <= '9') hi = *p - '0';
        else if (*p >= 'a' && *p <= 'f') hi = *p - 'a' + 10;
        else break;
        p++;
        if (*p >= '0' && *p <= '9') lo = *p - '0';
        else if (*p >= 'a' && *p <= 'f') lo = *p - 'a' + 10;
        else break;
        p++;
        buf[len++] = (uint8_t)((hi << 4) | lo);
    }
    t501_packet pkt;
    memset(&pkt, 0, sizeof(pkt));
    if (t501_decode(buf, len, &pkt) < 0) {
        pkt.valid = 0;
        return pkt;
    }
    return pkt;
}

int main(void)
{
    t501_config cfg;
    t501_config_defaults(&cfg);

    // real packets from /tmp/stock.csv (2026-09-06 capture)
    // hover center: id=6 x=0x0809 y=0x06de p=0x06a7 btn=none stat=hover keys=ff33
    t501_packet pkt = decode_hex(
        "06 08 09 06 de 06 a7 06 0e 02 0a ff 33 32 2c 35 35 00 ff ff");
    CHECK(pkt.valid);
    CHECK(pkt.id == 0x06);
    CHECK(pkt.x_raw == 0x0809);
    CHECK(pkt.y_raw == 0x06de);
    CHECK(pkt.pressure_raw == 0x06a7);
    CHECK(pkt.pen_buttons == 2);
    CHECK(pkt.tablet_buttons == 0xff33);
    CHECK(pkt.status == 0x0a);

    // touching: stat=05, pressure lower (inverted: higher value = pressed harder)
    pkt = decode_hex(
        "06 05 2f 03 a6 06 92 06 0e 02 05 ff 33 1c 25 5b 5b 00 ff ff");
    CHECK(pkt.valid);
    CHECK(pkt.x_raw == 0x052f);
    CHECK(pkt.y_raw == 0x03a6);
    CHECK(pkt.pressure_raw == 0x0692);
    CHECK(pkt.status == 0x05);

    // top-corner Y flag: bit15 set, must be masked off by decode
    pkt = decode_hex(
        "06 00 c8 80 39 06 a8 06 0e 02 0a ff 33 00 00 26 26 00 ff ff");
    CHECK(pkt.valid);
    CHECK(pkt.x_raw == 0x00c8);
    CHECK(pkt.y_raw == 0x0039);

    // pen button 2 held (b9=06)
    pkt = decode_hex(
        "06 09 c2 07 ed 06 ac 06 0e 06 0a ff 33 1d 2e 00 00 00 ff ff");
    CHECK(pkt.valid);
    CHECK(pkt.pen_buttons == 6);

    t501_packet bad = decode_hex("06 05 2f 03");
    CHECK(!bad.valid);

    int p;
    p = t501_pressure_norm(&cfg, 1740);
    CHECK(p == 0);
    p = t501_pressure_norm(&cfg, 1000);
    CHECK(p > 0);
    p = t501_pressure_norm(&cfg, 0);
    CHECK(p == cfg.pressure_max);
    p = t501_pressure_norm(&cfg, 5000);
    CHECK(p == 0);

    t501_config cfg2;
    t501_config_defaults(&cfg2);
    cfg2.pressure_invert = 0;
    cfg2.pressure_base = 0;
    cfg2.pressure_min_raw = 8191;
    cfg2.pressure_deadzone = 0;
    cfg2.pressure_max = 8191;
    p = t501_pressure_norm(&cfg2, 4095);
    CHECK(p > 4000);

    if (fails == 0)
        printf("all parse tests passed\n");
    return fails ? 1 : 0;
}
