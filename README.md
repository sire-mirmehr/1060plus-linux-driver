# T501 Linux Tablet Driver

Userspace driver for the **Gotop T501 "Driver Inside" graphics tablet**
(USB `08f2:6811`, also sold as VINSA 1060Plus / Multilaser MX002 / 10moons G10
family). Written from scratch in C. No libusb, no Qt — only the Linux kernel
interfaces (`usbfs` ioctls + `uinput`).

On stock Linux this tablet only works in a broken "phone mode" (limited area,
no pressure scaling). The official driver switches the tablet to
**full-digitizer mode** with a single HID feature report; this driver does the
same and feeds a proper pen + express keys into the input stack (works on
Wayland/GNOME through libinput's tablet support, and therefore in Krita, GIMP,
Inkscape, etc.).

## What it does

1. Finds the tablet on USB (or uses a fixed path).
2. Detaches the kernel `hid-generic` driver from both HID interfaces.
3. Sends the mode-switch feature report
   `SET_REPORT(feature, id 0x08) = 08 03 00 FF F0 00 FF F0` on interface 2
   → tablet enters full-area digitizer mode.
4. Reads 64-byte interrupt packets from endpoint `0x85` and decodes:
   - pen X/Y (raw 0..4095 / 0..5339), pressure (inverted raw, ~1740 = none),
   - pen side buttons (raw values 4 / 6),
   - 14 express-key bits (active low) → configurable key/mouse actions.
5. Emits everything through two virtual devices:
   - **T501 Tablet Pen** — `ABS_X/ABS_Y/ABS_PRESSURE`, `BTN_TOOL_PEN`,
     `BTN_TOUCH`, `BTN_STYLUS`, `BTN_STYLUS2`
   - **T501 Tablet Keys** — keyboard/mouse-wheel virtual device for express keys.

Position smoothing (EMA, configurable) compensates the tablet's low native
resolution so lines draw smoothly instead of stair-stepping.

## Build & install

```
make            # builds t501d, t501-capture, t501-test, t501-emit-test
make test       # parser unit tests
sudo ./install.sh
```

The service runs as root (`t501d` needs usbfs to claim interfaces and detach
kernel drivers). Config: `/etc/t501/t501.ini`.

Manual run:

```
sudo ./t501d t501.ini
```

Stop: `sudo systemctl stop t501d` (or Ctrl-C in manual mode). On exit the
kernel drivers are rebound automatically.

## Configuration (`t501.ini`)

See the heavily commented `t501.ini` in this folder. Highlights:

- `[tablet] area=` — crop the active area (raw units) if the tablet surface is
  oversized or you want a smaller drawing area.
- `[tablet] smoothing=` — 0..0.95; higher = smoother lines, more lag.
- `[pressure]` — invert, base/min raw (defaults 1740/716 from community
  reverse engineering), deadzone, max levels, gamma curve.
- `[pen_buttons]` — map pen side buttons to `stylus1`/`stylus2` (in-app
  buttons) or to keys/mouse (`ctrl+z`, `right`, `middle`, `wheel_up`...).
- `[express_keys]` — bit 0..13 → action. Multiple modifiers joined with `+`.

## Verify it works

```
sudo systemctl status t501d
# pen + keys should appear:
grep -A2 'T501 Tablet' /proc/bus/input/devices
# watch events live (pen: move/press/buttons; keys: press express keys):
sudo apt install evtest && sudo evtest
```

## IMPORTANT — one-time capture needed for calibration

Defaults were taken from the community mx002 driver and the Windows/macOS
driver analysis. To fine-tune (pressure range, key bits, byte-0 meaning) we
need REAL traffic from your pen:

```
sudo t501-capture -c /etc/t501/t501.ini -o capture.csv -s 60
```

While it runs: hover the pen over each corner, tap corners with light/medium/
heavy pressure, press both pen buttons, press each express key once, tap with
the pen in each express key... then send `capture.csv` to the developer.
There is also `--phone` (skip mode switch) for comparison captures.

## Known open items

- **2026-09-05 incident**: a `usb_reset` during driver init made the VirtualBox host
  drop the tablet (USB disconnect). `usb_reset=0` is now the default. If the tablet
  does not reappear: replug it physically or toggle it in the VM's Devices > USB menu.
  A watcher script auto-starts the driver when it returns.
- CD-ROM interface (mass storage LUN) reports "No medium" — deprioritized,
  the driver installer from the vendor zip is analyzed instead.
- `HIDIOCSFEATURE` SET_REPORT fails with EINVAL on kernel 7.0 (works via
  usbfs control transfer — that's what the driver uses).
- Byte 0 of pen packets semantics unknown (captured traffic will tell).
- Express-key bit→physical-key assignment assumed from the macOS `.keys`
  config of the G12 model; verify with capture and adjust `t501.ini`.

## Reverse-engineering sources (this repo)

- `analysis/mx002/` — community Rust driver (protocol source of truth)
- `analysis/win_extracted/` — Windows driver (Inno Setup unpacked)
- `analysis/mac_payload/TabletDriver_extracted/` — macOS driver
- `analysis/manual.txt` — (empty, PDF is scanned; OCR pending)
- `t501_sudo_setup.sh` — dev helper (chmod nodes, mount CD, dump rdesc)
