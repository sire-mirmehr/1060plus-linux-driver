# T501 Tablet Driver — Setup Guide (for another machine)

This guide explains how to set up the **T501 userspace tablet driver** on a fresh
Linux machine. Written for Ubuntu/Debian, but works on any modern Linux with
`gcc`, `make`, and the standard kernel headers.

The driver supports the **Gotop T501 "Driver Inside" tablet** and rebrands:
USB ID **`08f2:6811`** (also sold as VINSA 1060Plus, Multilaser MX002,
10moons G10 / 1060plus family). Check with:

```
lsusb | grep 08f2:6811
# expected: Bus 001 Device 00X: ID 08f2:6811 Gotop Information Inc. [T501] Driver Inside Tablet
```

---

## 1. What you need

- A Linux machine (Wayland or X11, any desktop; tested on Ubuntu 26.04, kernel 7.0)
- The tablet plugged in via USB (before or after install — the driver handles both)
- Build tools and kernel headers:

```
sudo apt update
sudo apt install -y build-essential make git
# for the test/calibration tools:
sudo apt install -y evtest python3-evdev
```

- The project folder, copied from this machine. Required files:

```
src/                  all driver source code
Makefile              build rules
t501.ini              default configuration
install.sh            system installer
etc/t501d.service     systemd unit
etc/90-t501.rules     udev rules
README.md             user documentation
NOTES.md              development notes / current status
```

(`analysis/`, the vendor archives and PDF are only needed for reverse
engineering — you can skip them.)

> Note: `src/` includes the tool sources (`t501-capture`, `t501-test`,
> `t501-emit-test`). If you copy only the prebuilt binaries, you can skip
> building — but building takes 5 seconds and guarantees they match.

## 2. Build

```
cd GraphicalTabletDriver
make                # builds t501d, t501-capture, t501-test, t501-emit-test
make test           # runs parser unit tests (should say: all parse tests passed)
```

If `make test` fails, stop and investigate — the install is not useful without
a passing build.

## 3. Install (system-wide, recommended)

```
sudo ./install.sh
```

This does all of the following:

- copies `t501d` to `/usr/local/bin/`
- copies the config to `/etc/t501/t501.ini` (does NOT overwrite an existing one)
- installs the systemd service `t501d.service` and enables it
- installs udev rules `/etc/udev/rules.d/90-t501.rules`
- starts the service

Verify:

```
systemctl status t501d          # should be "active (running)"
journalctl -u t501d -o cat      # should show:
#   t501d: using /dev/bus/usb/001/003
#   t501d: interfaces 1,2 claimed
#   t501d: mode switch sent (8 bytes)
#   t501d: virtual devices created, running
grep 'T501 Tablet' /proc/bus/input/devices
# should list: "T501 Tablet Pen" and "T501 Tablet Keys"
```

The service auto-restarts every 15 s if the tablet is not connected, and will
pick it up as soon as it is plugged in. The driver runs as **root** (it needs
usbfs to claim the tablet's HID interfaces and detach the kernel's `hid-generic`
driver, which only breaks the tablet's broken "phone mode").

## 4. Manual run (alternative, for testing)

```
sudo ./t501d t501.ini
```

Ctrl-C to stop. On exit the kernel drivers are rebound automatically. If the
process is killed (SIGKILL/crash) the kernel drivers stay detached — restore
with:

```
echo <dev:if> | sudo tee /sys/bus/usb/drivers/usbhid/bind
# find the right names: ls /sys/bus/usb/devices | grep ':'
# for this device they look like  1-2:1.1  and  1-2:1.2
# or force a re-probe of the whole device:
echo <dev> | sudo tee /sys/bus/usb/drivers_probe    # e.g. "1-2"
```

## 5. Configuration

The config is a plain INI file: `/etc/t501/t501.ini` (fully commented).
Edit it, then `sudo systemctl restart t501d`.

Sections and the most likely things you'll touch:

| Section        | Key                          | Meaning |
|----------------|------------------------------|---------|
| `[device]`     | `usb_path`                   | `auto` (find by USB id) or a fixed path like `/dev/bus/usb/001/003` |
|                | `data_interface`             | HID interface carrying pen+keys (default 2) |
|                | `endpoint`                   | its interrupt IN endpoint (default 0x85) |
|                | `usb_reset`                  | send a USB port reset at init. **Keep 0** — see troubleshooting. |
| `[mode_switch]`| `report`                     | the feature report that enables full-area mode. Default `08 03 00 FF F0 00 FF F0` |
| `[tablet]`     | `x_max_raw` / `y_max_raw`    | native coordinate range (default 4095 / 5339) |
|                | `area`                       | active area crop in raw units `x0,y0,x1,y1` — shrink/enlarge the drawing area here |
|                | `width_mm` / `height_mm`     | physical tablet size (default 203.2 x 135.6 = 8" x 5.34") — used for aspect-correct mapping |
|                | `out_max_x` / `out_max_y`    | logical coordinate range given to the OS (default 4095/4095) |
|                | `smoothing`                  | 0–0.95 position smoothing. Fixes stair-stepped curves; higher = smoother but laggier (default 0.40) |
|                | `proximity_timeout_ms`       | release the pen after this many ms without packets (default 250) |
| `[pressure]`   | `invert`                     | raw pressure is inverted on this hardware (higher = lighter). Default 1 |
|                | `base_raw` / `min_raw`       | raw values at no-touch / full press (defaults 1740 / 716) |
|                | `deadzone`                   | ignore pressure below this (default 60) |
|                | `max`                        | pressure levels exposed to apps (default 8191) |
|                | `gamma`                      | response curve (1.0 linear, >1 lighter initial press) |
| `[pen_buttons]`| `button1` / `button2`        | `stylus1`/`stylus2` (in-app buttons) or key/mouse actions |
| `[express_keys]`| `0`–`13`                    | action per express-key bit. Key names joined with `+` (e.g. `ctrl+z`), or `left`/`right`/`middle`/`wheel_up`/`wheel_down` |

Valid key names: `esc tab space enter ctrl alt shift super minus equal [ ] backslash
semicolon quote , . / backspace delete up down home end pageup pagedown a–z 0–9
f1–f12 keypad0–9 keypadminus keypadplus print scrolllock pause insert
next prev play volup voldown mute`.

## 6. Verify the pen works

1. `sudo systemctl restart t501d`
2. In a terminal run `sudo evtest` and pick the **"T501 Tablet Pen"** device.
3. Move the pen over the tablet — you should see `ABS_X / ABS_Y` values changing
   across the **full** surface, and `ABS_PRESSURE` when you press.
4. In a drawing app (Krita/GIMP), the pen should draw with pressure everywhere
   on the surface (not just the small "phone area").

If your desktop is Wayland (GNOME), the tablet appears to the compositor as a
tablet with correct physical size; mapping to a specific monitor is done in
GNOME Settings > Wacom (or `gsettings`), not in this driver.

## 7. Calibration with real traffic (recommended once)

The default packet offsets/pressure constants were taken from the community
mx002 driver and the official Windows/macOS drivers. To confirm them on YOUR
unit and fine-tune:

```
sudo systemctl stop t501d
sudo t501-capture -c /etc/t501/t501.ini -o capture.csv -s 60
# while it runs: hover each corner, tap corners light/medium/heavy,
# press both pen buttons, tap each express key once
sudo systemctl start t501d
```

`capture.csv` columns: `t_ms,len,id,x_raw,y_raw,p_raw,pen_btn,keys_raw,p_norm,x_map,y_map,hex`.
Look at:

- **which packet bytes change** when you move the pen → X/Y offsets and raw range
- **p_raw values** while pressing lightly/heavily → `base_raw` (idle) and `min_raw` (max)
- **pen_btn values** → `none_raw` / `button1_raw` / `button2_raw`
- **keys_raw** when tapping each express key → which bit (active low) each physical key maps to
- `id` → packet report ID(s); unexpected IDs mean a different packet format
- Add `--phone` to capture WITHOUT the mode switch (compare baseline vs full mode)

Then adjust `/etc/t501/t501.ini` accordingly and restart the service.

## 8. Troubleshooting

**Service exits with "tablet 08f2:6811 not found"**
Tablet not plugged / not passed to a VM. For VirtualBox: enable USB 2.0/3.0
controller and add a USB device filter for `08f2:6811`. The service keeps
retrying every 15 s.

**"mode switch failed: ..."**
Another program holds the interface. `sudo fuser -v /dev/bus/usb/*/*` and stop it,
then restart the service.

**No packets at all when drawing (pen does nothing, not even phone area)**
The phone area normally "works" only because the kernel's `hid-generic` handles
it; while `t501d` runs it is detached on purpose. If RAW capture
(`sudo t501-capture -s 30`) also shows 0 packets while you draw, the device is
not streaming — try `usb_reset=1` in the config ONCE (the community driver
resets before the mode switch), then restore 0 (see the next item why).

**Tablet disappears from `lsusb` after starting the driver (VirtualBox)**
`usb_reset=1` can make the VirtualBox host drop the device. Guest-side
recovery: reset the USB controller
(`echo 0000:00:06.0 | sudo tee /sys/bus/pci/drivers/ohci-pci/unbind; sleep 2;
echo 0000:00:06.0 | sudo tee /sys/bus/pci/drivers/ohci-pci/bind`), and if the
tablet still doesn't reappear, replug it on the host or toggle it in the VM's
Devices > USB menu. That's why `usb_reset=0` is the default.

**HIDIOCSFEATURE returns EINVAL (kernel quirk)**
Does not affect this driver (it uses raw usbfs control transfers), noted here
for anyone hacking on the hidraw path.

**Stair-stepped curves in apps**
Increase `[tablet] smoothing` (0.4 → 0.6), or lower `deadzone` under `[pressure]`.

**Pen feels laggy**
Reduce `[tablet] smoothing` (0.4 → 0.2), or set 0 to disable.

**Wrong express key actions**
Each key is a bit 0–13 in the packet (active low). Run the capture in section 7,
see which bit toggles per key, and remap in `[express_keys]`.

## 9. Files installed

```
/usr/local/bin/t501d           the driver daemon
/usr/local/bin/t501-capture    raw traffic recorder (calibration)
/usr/local/bin/t501-test       parser unit tests
/etc/t501/t501.ini             configuration
/etc/systemd/system/t501d.service
/etc/udev/rules.d/90-t501.rules
/usr/share/doc/t501/README.md
```

## 10. Uninstall

```
sudo systemctl disable --now t501d
sudo rm -f /usr/local/bin/t501d /usr/local/bin/t501-capture /usr/local/bin/t501-test \
           /etc/systemd/system/t501d.service /etc/udev/rules.d/90-t501.rules \
           /etc/t501/t501.ini
sudo udevadm control --reload
```
