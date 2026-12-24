# T501 Linux Tablet Driver

Userspace driver for the **Gotop T501 "Driver Inside" graphics tablet**
(USB `08f2:6811`). Written from scratch in C — no libusb, no Qt; only the
Linux kernel interfaces (`usbfs` ioctls + `uinput`).

```
lsusb | grep 08f2:6811
# Bus 001 Device 0XX: ID 08f2:6811 Gotop Information Inc. [T501] Driver Inside Tablet
```

The same hardware is sold under many names — **VINSA 1060Plus, Multilaser
MX002, 10moons G10 / 1060plus** — any device with USB ID `08f2:6811` should
work. If your device shows a different ID, this driver will not find it.

On stock Linux this tablet produces **nothing usable**: it streams its data
in a proprietary vendor format that the kernel's `hid-generic` cannot parse.
(The "phone mode" you may have read about is for Android hosts — the tablet
contains its own driver for phones; it does not help on the desktop.) This
driver talks to the device directly and feeds a proper pen + pressure +
buttons into the input stack, so every application sees a real graphics
tablet.

> **Compatibility disclaimer**
> This driver has been developed and tested **only on Arch Linux with
> Wayland + Hyprland**, on exactly one unit of this tablet. There is **no
> guarantee it works on X11**, other Wayland compositors, other distros, or
> other units — though nothing in it is Arch- or Hyprland-specific: it only
> needs a Linux kernel with `uinput`, and any compositor that supports
> absolute-pointer tablets (GNOME, KDE, sway, …) should see the device.
> Monitor mapping instructions in this README are Hyprland-specific.

> **Vibecoded**
> This project was vibecoded using **opencode** + **GLM 5.3 Flash**.

## How it works

1. **Find** the tablet on USB by ID (`08f2:6811`).
2. **Claim** both HID interfaces with `USBDEVFS_DISCONNECT_CLAIM`, detaching
   the kernel `hid-generic` driver (the interfaces are:
   0 = mass-storage CD-ROM with the Windows driver, 1 = HID data,
   2 = HID control).
3. Read **64-byte packets from interrupt endpoint `0x83`** (interface 1).
   That endpoint streams continuously whenever the pen is in range. This is
   the crucial part: the *other* HID interface's endpoint (`0x85`, 8 bytes)
   looks like the "official" digitizer per the USB descriptors but **never
   carries anything** on this hardware. The community mx002 driver also
   reads `0x83`.
4. **Decode** each packet — it is a record stream (records end with `\r\n`);
   the live pen record looks like this:

   | bytes   | field | notes |
   |---------|-------|-------|
   | `[0]`   | `06`  | report id (constant) |
   | `[1:3]` | X     | big-endian, 0..4095 |
   | `[3:5]` | Y     | big-endian, 0..4095; bit 15 set near the extreme top corners (a top-margin flag — the driver masks it) |
   | `[5:7]` | pressure | big-endian, **inverted**: ~1740 = pen hovering, ~800 = full press |
   | `[7]`,`[8]` | unknown | change with pen movement (possibly tilt) |
   | `[9]`   | pen buttons | `02` none, `04` button 1, `06` button 2 |
   | `[10]`  | status | `05` touching, `0a` hovering, `0f` out of range |
   | `[11]`,`[12]` | express keys | 16-bit active-low; idle `FF 33`; 12 physical keys |
   | `[20:22]` | `0d 0a` | record terminator |

   With the pen out of range, the pressure field turns into a countdown
   (−100 per packet) — such packets (`status = 0f`) are ignored.
5. Optionally send the vendor **mode switch** feature report
   (`08 03 00 FF F0 00 FF F0` → interface 2). On this unit it is a confirmed
   no-op for the data stream, but it is kept for parity with the vendor
   Windows/macOS drivers.
6. **Emit** two virtual devices via `uinput`:
   - **T501 Tablet Pen** — absolute X/Y with correct physical size, pressure
     (configurable levels + gamma curve + deadzone), tip/touch, both pen
     buttons (`BTN_STYLUS`/`BTN_STYLUS2`).
   - **T501 Tablet Keys** — express keys and key-mapped pen buttons
     (**disabled by default**, see Limitations).
7. **Smooth** pen positions with a configurable exponential moving average —
   the tablet's native resolution is low (~512 units/inch), which makes
   unsmoothed lines stair-step.
8. On exit (Ctrl-C, SIGTERM, or error) the kernel drivers are rebound
   automatically and all virtual keys are released, so the system is never
   left with a stuck keyboard.

## Build & run

```
git clone https://github.com/ZeroTraceAmir/1060plus-linux-driver.git
cd 1060plus-linux-driver
make            # builds t501d, t501-capture, t501-test, t501-emit-test
make test       # parser unit tests (should print: all parse tests passed)
sudo ./t501d t501.ini
```

The daemon runs as **root** because claiming USB interfaces and detaching
kernel drivers requires it. Ctrl-C stops it cleanly (kernel drivers rebind,
tablet returns to its stock dead state).

Permanent install (systemd service + udev rules + `/etc/t501/t501.ini`):

```
sudo ./install.sh
sudo systemctl status t501d
```

## Configuration (`t501.ini`)

Fully commented. Highlights:

| section | key | meaning |
|---------|-----|---------|
| `[device]` | `usb_path` | `auto`, or a fixed `/dev/bus/usb/…` path |
| | `keys_enabled` | **0** = do not create the keyboard device (default while key mapping is unverified) |
| `[tablet]` | `area` | crop the active drawing area (raw units `x0,y0,x1,y1`) |
| | `smoothing` | 0..0.95 — fixes stair-stepped lines; higher = smoother, laggier (default 0.40) |
| | `width_mm` / `height_mm` | physical size, used for aspect-correct absolute mapping |
| `[pressure]` | `base_raw` / `min_raw` | raw pressure at hover / full press (defaults 1740 / 800, measured) |
| | `deadzone`, `max`, `gamma`, `invert` | response shaping |
| `[pen_buttons]` | `button1` / `button2` | `stylus1`/`stylus2` (in-app buttons) or key actions |

## Making the pen map to one monitor (Hyprland)

Hyprland matches devices by **sanitized name**. Find it with
`hyprctl devices | grep -iA3 t501` while the driver runs — it appears as
`t501-tablet-pen`. Then in `hyprland.lua`:

```lua
hl.device({
    name   = "t501-tablet-pen",
    output = "HDMI-A-3",   -- your main monitor
})
```

Device config is applied **when the device is created**: after editing the
config, reload Hyprland and then (re)start the driver. On classic
`hyprland.conf` the same thing is a `device { name = …; output = … }` block.

## Verifying it works

```
sudo ./t501d t501.ini
# in another terminal:
grep -A2 'T501 Tablet' /proc/bus/input/devices
sudo evtest            # pick "T501 Tablet Pen", move/press the pen
```

Then just draw — the pen works in any application that supports tablets
(Xournal++, Krita, GIMP, Inkscape…).

## Calibration / traffic capture

`t501-capture` records raw traffic as CSV and can run a guided ~2-minute
calibration script (hover, light/hard press, slides, corners, pen buttons,
express keys):

```
sudo systemctl stop t501d           # or kill the manual daemon first
sudo ./t501-capture -o capture.csv -e 0x83 --script
```

Use the CSV to verify pressure constants (`base_raw`/`min_raw`), corner
coordinates (active area), and which express-key bit each physical key maps
to (see `[express_keys]` in `t501.ini` for the currently assumed mapping).
Other capture options: `--dual` (read both endpoints), `--reset`
(USB reset + re-claim + mode switch, mx002-style), `--phone` (skip mode
switch), `--rdesc` (dump both HID report descriptors).

## Known limitations

- **Tested only on Arch Linux + Wayland + Hyprland, one unit.** X11 and
  other distros/compositors are untested (the driver itself is
  compositor-agnostic; only the monitor mapping instructions are
  Hyprland-specific).
- **Express keys are disabled by default** (`keys_enabled=0`). The
  bit-level mapping was reverse-engineered from one capture; keys 1-6 are
  high-confidence, keys 7-12 are not yet cleanly verified. Because a
  mis-mapped virtual keyboard can hold keys and eat your real keyboard, the
  device is off until the mapping is confirmed. Enable at your own risk:
  set `keys_enabled=1` in `[device]`.
- **Pressure constants are from one unit.** If pressure feels wrong, run the
  capture (section above) and adjust `base_raw` / `min_raw`.
- **Top-corner Y flag** (bit 15) is a heuristic deduced from observed
  traffic; it works on this unit.
- The `[7]`/`[8]` packet bytes and the second record in each packet are not
  understood (possibly tilt + region descriptors). They are ignored.
- The tablet's CD-ROM interface (interface 0) is not mounted/used; the
  Windows driver it contains was only analyzed offline.
- On VirtualBox USB passthrough, a USB reset can make the host drop the
  device — `usb_reset=0` is the default and the driver does not need it.
- The daemon must run as root; a systemd unit is provided by `install.sh`.

## Reverse-engineering sources (this repo / offline)

- `analysis/mx002/` — community Rust driver (endpoint selection insight; do
  not fetch if you skipped it: https://github.com/marvinbelfort/mx002_linux_driver)
- `analysis/win_extracted/`, `analysis/mac_payload/` — unpacked official
  Windows / macOS drivers
- `NOTES.md` — full development log with the verified packet format

## Uninstall

```
sudo systemctl disable --now t501d
sudo rm -f /usr/local/bin/t501d /usr/local/bin/t501-capture /usr/local/bin/t501-test \
           /etc/systemd/system/t501d.service /etc/udev/rules.d/90-t501.rules
```
