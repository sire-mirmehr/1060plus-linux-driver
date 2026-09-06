# T501 Tablet Driver Project — Working Notes

(Maintained by opencode agent. Read this first every session.)

**READ ME FIRST: current status + resume point is in "Project status (2026-09-06
session 2 — ROOT CAUSE FOUND + PACKET FORMAT CRACKED)" below. Older sections are
historical. Machine: user MirMehr's REAL Arch desktop (not the VirtualBox VM —
that was the 09-05/09-06-morning environment; project is at
/home/MirMehr/WorkZone/Programming/Apps/GraphicalTabletDriver/GraphicalTabletDriver).
Sudo needs a password; the USER runs sudo commands manually and pastes output.**

## Project status (2026-09-06 session 2 — ROOT CAUSE FOUND + PACKET FORMAT CRACKED)

### ROOT CAUSE of "0 packets" (SOLVED)
The driver/capture read EP **0x85** (interface 2). lsusb -v + sysfs show:
- if1 (HID): EP **0x83**, interrupt IN, **wMaxPacketSize=64** ← ALL pen/key data
- if2 (HID): EP **0x85**, interrupt IN, **wMaxPacketSize=8** ← 8-byte pipe, SILENT
  in every test (stock AND mode-switched; never emitted a single packet)

mx002's endpoint picker (`physical_device.rs`: interrupt + max_packet_size==64)
lands on 0x83, NOT 0x85 — we mis-transcribed it as "If2 EP" in the 09-05 notes.
The old blocking issue was simply "wrong endpoint".

### Packet format (CRACKED — from /tmp/stock.csv, 13616 packets)
All traffic = 64-byte USB packets on EP 0x83, report id **6** (vendor report from
if1 rdesc: 8 x 63-bit array). The 64 bytes are a stream of RECORDS terminated by
`0d 0a` (CRLF). Record 1 (bytes 0..21) = live pen state; bytes 22+ = second
record (region/status, see below). Decoded fields (BIG-ENDIAN 16-bit where noted):

| bytes | meaning | evidence |
|-------|---------|----------|
| [0] | 0x06 report id | constant |
| [1:3] | X, 0..4095 | corners: BL x=19..22, BR x=4075..4089, TL x=80..200, TR x=3881..4090 |
| [3:5] | Y, 0..~4095; bit15 set near extreme top corners (values 36..200 after masking); top-edge middle gives clean y=0 unflagged | corners + top-edge trace |
| [5:7] | pressure, INVERTED: hover ≈1690..1722, light ≈1200..1650, full press ≈787..822 | LIGHT/HARD phases |
| [7] | unknown (06 at rest; 00..8a seen) — maybe tiltX (rdesc id9 has tilt ±127) | varies with pen |
| [8] | unknown (0e at rest; 0e..f0 seen) — maybe tiltY | varies with pen |
| [9] | pen buttons: 02=none, 04=btn1, 06=btn2 | user held btn2 at t=111..115s: b9=06 while x/y/p streamed normally |
| [10] | status: 05=touching, 0a=hover(in range), 0f=out of range | per-phase histograms |
| [11] | express keys high byte (idle FF; pressed key clears its bit) | see key table |
| [12] | express keys low byte (idle 33 = bits 0,1,4,5; bits 2,3,6,7 stuck 0 = nonexistent keys) | idle state constant |
| [13:17] | unknown (varies; often [15]==[16]; 00 00 in the 0x80yy corner packets) — not needed | |
| [17] | 00 | |
| [18:20] | ff ff | |
| [20:22] | 0d 0a — record terminator | framing |
| [22:30] | record 2 prefix — matches [X Y P] snapshot of the pen's region-entry position (all 4 corners + center + middle values match record-1 positions) | G1..G6 tail groups |
| [30:36] | `02 0f` + 4-6 bytes, often PAIRED (49 10 49 10 / 33 1f 33 1f / ...) | static per region |
| rest | 00 00 00 ff ff + zero padding | |

Record-2 tail is STATIC per "region" and changes when the pen moves between
regions (6 distinct tails in stock.csv, correlating with pen regions: middle,
bottom-right, top-left, bottom-left, center-keys, bottom). NOT needed by the
driver — record 1 is the live data.

**Pen OUT of range (b10=0f): [5:7] becomes a countdown, decrementing by exactly
100 (0x64) per packet (1692→1592→1492→...→92). x/y frozen at last position.
Ignore out-of-range packets in the driver (proximity timeout already does).**

### Express keys — 12 physical keys, bit layout (active low)
Idle = [11]=FF, [12]=33. Pressed key CLEARS its bit. Bits present:
- [11] bits 0..7 → global bits 8..15 (ALL 8 exist)
- [12] bits 0,1,4,5 → global bits 0,1,4,5 (bits 2,3,6,7 = nonexistent, stuck 0)

Physical key order (counting from LEFT) → bit (confidence: keys 1-6 high from
300-packet phases; 7-12 lower, 2-4 packets each, some drift):
```
phys1 → [12]bit1 (global 1)    phys7  → [11]bit5 (global 13)
phys2 → [12]bit4 (global 4)    phys8  → [11]bit0 (global 8)
phys3 → [11]bit7 (global 15)   phys9  → [11]bit4 (global 12)
phys4 → [12]bit0 (global 0)    phys10 → [11]bit1 (global 9)
phys5 → [11]bit6 (global 14)   phys11 → [11]bit3 (global 11)
phys6 → [12]bit5 (global 5)    phys12 → [11]bit2 (global 10)
```
NOTE: mx002 masked `(0xcc << 8)` = global bits 10,11,14,15 — those are REAL
keys here ([11] bits 2,3,6,7). mx002's mask KILLED 4 of the 12 keys. Our idle
mask must be 0x00CC (force global bits 2,3,6,7 = [12] bits 2,3,6,7 to "released").
T501_MAX_KEYMAP must go 14 → 16.

### Y axis resolution (mx002 myth busted)
Observed Y max ≈ 4003..4045 (bottom corners). rdesc: Y logical 0..4096, PHYSICAL
0x14dc=5340 (5.34 inch). The "y_max_raw=5339" in our config/mx002 came from
misreading the PHYSICAL size (5340 thousandths of inch) as the logical max.
**Correct: x_max_raw=4095, y_max_raw=4095** (square 12-bit grid, aspect handled
by width_mm/height_mm = 203.2 x 135.6).

### The "0x80yy" top-corner values
Packets near the extreme top corners show Y = 0x8024..0x80C8 (= 32804..32968).
Masking bit15 gives 36..200 — plausible top-corner Y values. Top-edge MIDDLE
gives clean unflagged y=0. Working theory: bit15 = "pen in the top margin/corner
zone" marker; the low bits stay valid. Driver should mask bit15 of Y.
(x=200 CONSTANT + y drifting 0x8039→0x801e observed while user slid up the left
edge at the TL corner — consistent with real positions.)

### Mode switch status
- Delivery verified again (usbfs control, bmRequestType=0x21 bRequest=0x09
  wValue=0x0308 wIndex=2, 8 bytes `08 03 00 FF F0 00 FF F0`).
- WITHOUT USB reset: NO observable effect on either endpoint (0x85 still silent,
  0x83 format identical stock vs switched: same fields, same 0x80yy corners,
  same idle keys FF 33).
- WITH USB reset (first attempt): reset OK on real hardware (device survives,
  devnum unchanged — the old VirtualBox drop risk does NOT apply here), BUT the
  reset drops our usbfs interface claims and the kernel rebinds hid-generic →
  mode switch returned -1, reads failed EBUSY. **FIX NEEDED: after reset, sleep
  ~0.5 s, RE-CLAIM both interfaces (DISCONNECT_CLAIM), then send the switch.**
  (This matches mx002: claim → reset → re-claim happens inside libusb → switch.)

### "Phone area works on stock Linux" — UNVERIFIED/likely false
0x85 was silent even while the user drew the WHOLE surface in stock mode. The
id-6 vendor array on if1 parses to no usable HID input in the kernel. Conclusion:
the tablet is probably COMPLETELY dead on stock Linux (the old "phone area
works" recollection likely came from Windows/Android use; "Driver Inside" =
built-in Android driver). Doesn't matter for us — we read 0x83 raw.

### Artifacts this session
- capture tool upgraded: `--dual` (alternate EPs per ATTEMPT, not per packet —
  first version had an alternation bug), `-e EP` override, `--reset`,
  `--rdesc` (dump both HID report descriptors), `--script` (guided ~2min
  calibration with on-screen steps: idle/hover/light/hard/x-slide/y-slide/
  corners/pen-btns/14 key prompts — user needs ~3.5s per key and drifts ~1-2
  steps behind; key data for keys 1-6 is clean, 7-13 sparse).
- CSVs: /tmp/baseline.csv (dual stock, 20s), /tmp/stock.csv (script 0x83, 13616
  pkts — THE reference), /tmp/full.csv (script+switch, run stopped early at
  107s), /tmp/phone85.csv (dual stock whole-tablet: 0x85 = 0 packets),
  /tmp/switch85.csv (dual+switch: 0x85 = 0 packets, id-6 unchanged).
- rdesc dumps printed via `--rdesc` (if1 187B, if2 244B; see "Report descriptor
  summary" below).

### Report descriptor summary (parsed)
- if1 rdesc (187B): rID 6 = vendor blob (8x63-bit array, usages 0..255); rID 3 =
  mouse (8 btns, rel X/Y/wheel); rID 9 = digitizer stylus (tip/barrel/eraser/
  in-range bits, X 0..4096 phys 8000/8", Y 0..4096 phys 5340/5.34", X' 0..2047,
  tiltX/tiltY ±127).
- if2 rdesc (244B): rID 1 = vendor in/out/LED + FEATURE rID 8 (7 bytes = the
  mode switch target); rID 2 = keyboard (8 modifiers + 5 keys); rID 5 = digitizer
  stylus (tip/barrel/eraser/invert/in-range, X 0..4096, Y 0..4096, X' 0..2047);
  rID 4 = consumer page.
- Device: 3 interfaces — if0 mass storage (EP 0x81 IN/0x02 OUT bulk), if1 HID
  (EP 0x83 IN int 64B), if2 HID (EP 0x85 IN int 8B). Device node this session:
  /dev/bus/usb/001/083 (devnum grows with replugs; always resolve dynamically).

### Session 2 continued — reset test result + DRIVER REWRITTEN (2026-09-06)

**USB-reset test (capture fixed to re-claim after reset — that part works now):**
`sudo ./t501-capture -o /tmp/reset85.csv -s 30 --dual --reset`:
- reset sent, interfaces re-claimed, `mode switch -> 8` (delivered OK on real hw)
- EP 0x85: **still 0 packets**. EP 0x83: identical id-6 format (x 0..4095,
  y 0..32932 incl. the 0x80yy corner flag, p 92..65528, keys toggling per table).
**FINAL CONCLUSION: the mode switch is a NO-OP for the data stream of this unit.
0x85 never carries anything. ALL data = id-6 vendor records on 0x83, streamed
permanently in every mode. No reset needed.**

**Driver rewritten for the real format (this session):**
- `src/t501.h`: T501_MAX_KEYMAP 14→16; added T501_KEYS_IDLE_MASK 0x00CC (force
  [12] bits 2,3,6,7 released — they don't exist); added T501_STAT_TOUCH=0x05 /
  T501_STAT_HOVER=0x0a / T501_STAT_OOR=0x0f; t501_packet gained `status`.
- `src/config.c` decode: Y &= 0x7FFF (top-margin flag), status byte captured;
  defaults: y_max_raw 5339→4095 (area too), pressure_min_raw 716→800,
  express-key defaults re-indexed by GLOBAL bit per the phys→bit table
  (bit0=ctrl, bit1=tab, bit4=space, bit5=wheel_up, bit8=ctrl+minus, bit9=e,
  bit10=], bit11=b, bit12=ctrl+equal, bit13=[, bit14=wheel_down, bit15=alt).
- `src/t501d.c`: skip packets with status==0x0f (out of range; their [5:7] is a
  countdown, not pressure); key mask 0xC000→T501_KEYS_IDLE_MASK; **out-of-range
  packets no longer refresh the proximity timer** (the device trickles 0f
  countdown packets after pen-leave, which previously would hold the pen).
- `t501.ini` rewritten: data_interface=1, ctrl_interface=2, endpoint=0x83,
  y_max_raw=4095, area 0,0,4095,4095, pressure base 1740 / min 800, key map with
  phys→bit table in comments. Mode switch kept (harmless, vendor parity).
- `src/test_parse.c`: replaced with REAL captured packets (hover/touch/
  top-flag/btn2) + status checks. `make test` = all parse tests passed.
- `Makefile`: added t501-emit-test rule to `all`/`clean`.

**LIVE TEST: instructions given (sudo ./t501d t501.ini + draw), results NOT yet
reported by the user — next session starts there.** Possible follow-ups if
something's off: [7]/[8] tilt?, smoothing/pressure tuning, key physical order
verification (keys 7-12 bits are lower-confidence), pen-button mapping.

### Session 2 final — KEYBOARD + TOUCH FIXES + MONITOR MAPPING: ALL VERIFIED WORKING (2026-09-06)

**Live test round 1 surfaced 3 problems, all fixed this session:**
1. **Tiny dot on express-key presses**: during key presses the device streams
   packets with status=0a (hover) but pressure wobbling to ~1591 (149 below
   base) → old code made pressure>0 mean touch → false pen taps. FIX: touch now
   requires status==T501_STAT_TOUCH (0x05) AND pressure>0; deadzone 60→200 in
   t501.ini as a second net.
2. **User's physical keyboard died** while t501d ran (nothing typable, no
   shortcuts; recovered after tablet unplug): the virtual keys device left
   STUCK KEYS when the daemon crashed with `read error: protocol error`
   (EPROTO from USBDEVFS_BULK) and exited without releasing held keys.
   FIXES: (a) `keys_enabled=0` in t501.ini — keys device not created at all
   for now (user said tablet keys don't matter yet); (b) release_all_keys()
   called on every exit path; (c) read errors retry 5x (200 ms apart) before
   giving up; (d) giving up still goes through the full release path.
3. **Tablet covered both monitors**: Hyprland (NEW Lua config era) maps
   devices by SANITIZED name; `hyprctl devices` showed the tablet as
   `sz-ping-it-inc.--[t501]-driver-inside-tablet` (kernel node; our virtual
   pen appears as **`t501-tablet-pen`**). `hyprctl keyword` is REMOVED in this
   Hyprland ("use eval" — not needed). Device config applies when the device
   is CREATED → after editing config, reload Hyprland THEN (re)start t501d.
   User's working hyprland.lua:
   ```lua
   hl.device({ name = "t501-tablet-pen", output = "HDMI-A-3" })
   ```
   (main monitor HDMI-A-3; second monitor DP-2.)

**USER CONFIRMED: "works perfect" — full-surface pen + pressure drawing
(Xournal++), physical keyboard unaffected, mapped to the main monitor.**

End-of-session state: t501d reads /etc/t501.ini? (user runs `sudo ./t501d
t501.ini` from the project dir). Express keys remain DISABLED and their
phys→bit map still needs confirmation for keys 7-12. Repo committed
(c0b106b) + this session's fixes pending commit.

## Resume point (next steps, ordered)
1. ~~LIVE TEST~~ DONE — "works perfect" (pen, pressure, keyboard safe, monitor
   mapping via hyprland.lua hl.device name "t501-tablet-pen" → HDMI-A-3).
2. Optional polish when desired:
   - re-enable express keys (keys_enabled=1) after confirming the phys→bit
     table with a clean key-only capture (keys 7-12 bits lower confidence);
     decide sane default actions per physical key.
   - decide what pen buttons should do (currently stylus1/stylus2 in-app).
   - map the kernel node (sz-ping-it-inc.--[t501]-driver-inside-tablet) in
     hyprland.lua too so even driverless use lands on the right monitor.
   - tune smoothing/pressure gamma to taste; crop active area if wanted.
   - install as systemd service (install.sh) once settings settle.
3. If drawing misbehaves: investigate [7]/[8] (tilt?), record-2 fields.

## Historical status (end of 2026-09-06 session 1)

## Goal
Create a Linux driver for the **Gotop T501 "Driver Inside" tablet** (08f2:6811).
- Requirement: pressure level + resolution/active-area customization (config file, no GUI).
- User symptom: on stock Linux only the "phone area" of the tablet works (touch part).
- User says a semi-working community driver for this tablet exists — ASK USER for it.
  Reference it ONLY for protocol understanding; **write our driver from scratch**.

## Device facts (verified)
- USB ID: `08f2:6811`, Gotop Information Inc. [T501] Driver Inside Tablet
- iManufacturer "SZ PING-IT INC.", iSerial "Internal CDROM!", bcdDevice 20.22
- Full Speed USB (12 Mbps), bus-powered, on hub 1-8 port .1
- 3 interfaces:
  - **0: Mass Storage** — 244 MB CD-ROM (`/dev/sr0`) containing the Windows driver. NOT mountable as user (no udisks/gio). Needs root. GOLD MINE for reverse engineering.
  - **1: HID** — endpoint EP3 IN (interrupt, 64-byte packets). hidraw9. Report descriptor is 187 bytes (from lsusb).
  - **2: HID** — hidraw10. Another 64-byte interrupt IN endpoint.
- Both HID interfaces are bound by `hid-generic` (no vendor kernel driver exists).

## Kernel-created input devices (my bitmap analysis, may need re-verification with evtest)
Interface 1 (hidraw9):
- input46: EV_KEY|EV_ABS|EV_LED?, ABS bits 32,33 (ABS_MT_POSITION_X/Y) → multitouch node (likely the "phone area" touch that currently works)
- input47: standard REL mouse (X/Y/wheel/hi-res)
- input48: PROP=1 pointer, EV_KEY|EV_ABS|EV_MSC, mouse handler — possibly the pen node misbehaving
Interface 2 (hidraw10):
- input49 (LEDs), input50 (keyboard/consumer — media keys? "Driver Inside" shortcuts?), input51 (ABS_X/ABS_Y/ABS_PRESSURE, PROP=1)

CAUTION: my parsing of /proc/bus/input/devices bitmaps was by hand; verify with evtest or python-evdev later.

## Hypothesis
Device boots in "Android/phone mode" (touch zone active). The Windows driver sends
feature/output reports over one of the HID interfaces to switch it into full digitizer
mode (real X/Y range + pressure). Linux never sends those reports → only touch area works.
Typical for cheap OEM tablets (Gotop family, similar to older Waltop/S Kear devices).

**[2026-09-05: CONFIRMED and pinned down — the switch is a single SET_REPORT(feature,
id 0x08) on interface 2, data 08 03 00 FF F0 00 FF F0. Delivery verified; effect on the
data stream still unverified (see Blocking issue below).]**

## Plan
1. [DONE] Identify device, enumerate hidraw/input nodes.
2. [DONE] Dump HID report descriptors (see /tmp/opencode/t501_rdesc.txt + analysis in 09-05 log).
3. [DONE] Official Windows driver obtained + unpacked (analysis/win_extracted); macOS too.
4. [BLOCKED] Capture hidraw9/hidraw10 packets while user moves pen (0 packets so far — see Blocking issue).
5. [DONE] Userspace driver written in C (src/): usbfs claim + mode switch + parser + uinput
   (ABS_X/ABS_Y/ABS_PRESSURE/BTN_TOOL_PEN/BTN_TOUCH/BTN_STYLUS/STYLUS2, express keys, INI config).
6. [BLOCKED] Live test with user operating the tablet — blocked on packet capture (see Blocking issue).

## Root access situation
- [2026-09-06: RESOLVED — this is now a VirtualBox VM, user `vboxuser`, sudo password
  "vbox"; agent runs sudo directly. Old text below kept for history.]
- User `MirMehr`, no passwordless sudo. hidraw/uinput/sr0 are root-only.
- Setup script prepared: `/tmp/opencode/t501_sudo_setup.sh` (chmod hidraw9/10 + uinput,
  mount sr0 to /mnt/t501, dump rdesc to /tmp/opencode/t501_rdesc.txt).
  Copy also saved in project dir as `t501_sudo_setup.sh`.
- User must run it manually once per boot (hidraw numbers change on replug!).

## Open questions / things I asked the user
See `QUESTIONS.md` (questions & offers of help live there).

## Project status (end of 2026-09-06 session 1)

**Driver is built + installed, but PEN DATA IS NOT FLOWING yet (0 packets).**
The tablet is currently in STOCK state: t501d is STOPPED and DISABLED
(kernel hid-generic rebound -> the old broken "phone area" behavior works again).
Binaries stay installed; re-enable with `sudo systemctl enable --now t501d` once
the packet issue is fixed. Docs: README.md (usage), SETUP.md (new-machine setup).

### Blocking issue (next session starts HERE)
Live test 2026-09-06: user replugged tablet, watcher auto-started t501d, mode
switch sent OK (8 bytes), virtual devices created. Then `sudo systemctl stop
t501d` and ran `sudo t501-capture -s 60` -> **0 packets on EP 0x85** while the
user CONFIRMED drawing on the tablet and pressing express keys the whole time.
Nothing arrived at all. Also user confirmed that while the daemon ran, the
tablet did not interact at all - "not even the phone part" (expected, since we
detach the kernel drivers; but zero packets on our EP means we're listening to
the wrong place OR the mode switch never took effect).

Hypotheses in priority order:
1. **USB reset required before the feature report.** mx002 sequence is
   claim -> USBDEVFS_RESET -> SET_REPORT. We disabled reset (VirtualBox drop
   incident). Try `usb_reset=1` ONCE next session. If the device drops off the
   bus again (VirtualBox host issue), recover by replug and conclude: feature-
   only is not enough on this unit.
2. **Pen data may arrive on EP 0x83 (interface 1)**, not 0x85. The capture tool
   only reads `endpoint` from config (0x85). Interface 1's interrupt IN EP is
   0x83. Next session: test with `endpoint=0x83` in the INI (t501-capture and
   t501d both read it), with and without mode switch. Consider adding a dual-EP
   read mode to t501-capture (read 0x83 and 0x85 alternately, log which EP).
3. **Mode switch might need to be sent differently**: wIndex=1 instead of 2,
   or to both interfaces, or additional init reports. The Windows driver
   (TabletService.exe, still unanalyzed) and pencom_vc.dll's WriteBuffer
   (256-byte chunks, cmds 0xcb/0xcd, EraseBlock export) suggest the Windows
   driver may upload a config BLOCK to the device - worth disassembling
   TabletService.exe's init if (1)+(2) fail.
4. If nothing streams even on 0x83 in stock mode (phone area works via kernel,
   so SOMETHING streams on 0x83 in stock mode - verify with capture --phone
   and endpoint=0x83): then our EP assumption is wrong, re-derive from
   `lsusb -v` + kernel debugfs `events` files.

Quick verification tricks for next session:
- Stock-mode baseline: `sudo t501-capture -c <ini with endpoint=0x83> --phone -s 30`
  while touching the phone area. If packets appear -> EP 0x83 is the data pipe.
- Compare `id` byte of those packets with the rdesc (rdesc IDs: If1: 3,6,9; If2: 1,2,4,5).

### Machine state right now (exact)
- Tablet connected: `lsusb` shows 08f2:6811 (bus 001, dev 003).
- t501d: inactive + DISABLED (was re-enabled by watcher earlier this session, then
  disabled by me at end of session). Kernel drivers rebound, hidraw1=If2, hidraw2=If1
  (numbers shift on every rebind - always resolve dynamically!).
- The auto-start watcher (/tmp/opencode/t501_watch.sh) has exited (it runs until
  it starts the service once). No leftover processes.
- Installed: /usr/local/bin/{t501d,t501-capture,t501-test}, /etc/t501/t501.ini
  (usb_reset=0), udev rule, /usr/share/doc/t501/README.md.
- /etc/t501/t501.ini == project t501.ini (kept in sync manually, 2026-09-06).

### What to do next session (ordered checklist)
1. Recreate the watcher or just run: `sudo systemctl enable --now t501d` when needed.
2. Verify stock baseline: capture with `endpoint=0x83`, `--phone`, user touches phone
   area -> expect packets. This settles hypothesis 2 and gives baseline packet format.
3. With mode switch (no --phone), try EP 0x85 then 0x83; try `usb_reset=1` once
   (watch `dmesg -w` for `usb 1-2: reset` / `disconnect`; recover per section below).
4. Analyze packets -> set offsets/ranges in /etc/t501/t501.ini (keys, pressure base/min,
   pen buttons; see README section 7 for the capture recipe and what to look at).
5. Then live drawing test in Krita (Wayland), tuning smoothing/pressure gamma.
6. Only if (2)-(3) all fail: disassemble TabletService.exe init sequence (objdump
   -d -j .text; i386 PE) for the reports it sends at startup.

### Recovery if device drops off the bus again (VirtualBox)
Guest: reset USB controller `echo 0000:00:06.0 | sudo tee
/sys/bus/pci/drivers/ohci-pci/unbind; sleep 2; echo 0000:00:06.0 | sudo tee
/sys/bus/pci/drivers/ohci-pci/bind`. If the tablet still does not reappear in
`lsusb`: USER must replug on the host or toggle the device in the VM's
Devices > USB menu. (This exact incident happened 2026-09-05; user replugged
2026-09-06 and everything recovered.)

### Session log
- 2026-09-04: identified device, analyzed nodes, wrote sudo setup script + notes.
- 2026-09-05 (autonomous session, user away, sudo pw "vbox"):
  - Environment is now a VirtualBox VM, user `vboxuser`, project at /home/vboxuser/GraphicalTabletDriver.
  - Tablet IS attached (USB passthrough). Node mapping THIS boot: hidraw0=VBox mouse (don't touch),
    **hidraw1 = If1**, **hidraw2 = If2**, CD-ROM = /dev/sr0. /tmp/opencode/t501_rdesc.txt = rdesc dump.
  - Ran sudo setup script (chmod hidraw1/2+uinput; sr0 mount FAILED - medium I/O error, maybe needs mode switch first).
  - Installed build-essential, git, evtest, python3-evdev, 7zip, innoextract.
  - Extracted Windows driver (Inno Setup) -> analysis/win_extracted/{app,sys,tmp}.
    Key files: TabletService.exe (daemon), TabletCom_vc.dll (HID shim, exports DetectDevice/
    EraseBlock/ReadBuffer/WriteBuffer; writes 256-byte chunks w/ cmds 0xcb/0xcd), wintab32.dll (Wintab API).
    TSetting.ini: native coords 0..4095 both axes. website www.ping-it.cn.
  - Cloned community mx002 driver (Rust) -> analysis/mx002. CONFIRMS protocol:
    - MODE SWITCH: USB control xfer bmRequestType=0x21 bRequest=0x09 (SET_REPORT) wValue=0x0308
      (feature, report ID 0x08) wIndex=2 (If2!) data = 08 03 00 FF F0 00 FF F0 -> full-area mode.
      Matches vendor feature report ID 8 (7 bytes) in If2 rdesc.
    - Pen packets: 64-byte interrupt IN (If2 EP). offsets: [1:2] X be16, [3:4] Y be16, [5:6] pressure be16
      (INVERTED: raw 1740 = no touch, decreases with pressure, ~1024 levels HW, ~700 usable),
      [9] pen buttons (2=none, 4=btn1(BTN_STYLUS), 6=btn2(BTN_STYLUS2)), [11:12] tablet express keys
      be16 active-LOW (bit set = released), bits 0-9,12,13 valid (10,11 nonexistent).
    - Express key defaults (mx002): 0=TAB 1=SPACE 2=ALT 3=CTRL 4=SCROLLDOWN 5=SCROLLUP 6=[ 7=CTRL+KP- 8=CTRL+KP+ 9=E 12=B 13=]
    - If2 rdesc also has: keyboard rID2, consumer/media rID4, digitizer rID5 (X 0..4096 phys 8000=8",
      Y 0..5340 phys 5340=5.34", pressure 0..32767). If1 rdesc: vendor input rID6 (63B), mouse rID3
      (rel XY wheel), digitizer rID9 (same ranges + tilt 0x3D/0x3E).
  - IDENTIFIED mx002 BUGS (why user's curves stair-step): (1) emits raw Y (up to 5340) into uinput
    ABS_Y capped 4096 -> clipping + distortion; (2) no position smoothing, native X res ~512/inch;
    (3) hardcoded 1740 pressure base; (4) no BTN_TOOL_PEN proximity handling properly, no eraser.
  - macOS driver extracted (analysis/mac_payload/TabletDriver_extracted): Swift app, uses IOHIDDeviceSetReport,
    no static mode-switch bytes found; per-model .keys JSON configs show express-key bitmask system:
    bits 0-13 active-low, macOS G12 defaults: 1=Tab 2=Space 4=Alt 8=Ctrl 16=wheel- 32=wheel+ 64=[ 128=Ctrl- 256=Ctrl+=
    512=e 1024=b 2048=] 4096=right-click 8192=Ctrl+Z ("∙" prefix = click+key).
  - CD-ROM: /dev/sr0 reports "No medium found" even after mode switch (lsblk shows 1024M rom, unreadable).
    Deprioritized: we have all needed drivers. Maybe medium loads only in phone-mode or via vendor cmd.
  - HYDRAW QUIRK: HIDIOCSFEATURE(SET_REPORT feature) returns EINVAL on BOTH interfaces (kernel 7.0/VBox).
    GET works. Workaround: USBDEVFS_CONTROL on /dev/bus/usb/XXX/YYY works (proven: SET_REPORT feature id8
    returned 8 bytes OK). Driver uses usbfs ioctls (no libusb dep).
  - hidraw numbers SHIFT whenever drivers rebind (after usbhid-dump or claim/release) - ALWAYS resolve
    by sysfs interface number, never hardcode. Current mapping can flip.
  - Rebound If2 via `echo 1-2:1.2 > /sys/bus/usb/drivers_probe` after experiment.
- 2026-09-06 (user present): user replugged tablet, watcher auto-started driver
  (worked). LIVE TEST FAILED: 0 packets on EP 0x85 while user drew + pressed keys;
  phone area also dead while daemon runs (expected - we detach kernel drivers).
  Wrote SETUP.md (new-machine guide). Disabled + stopped the service to restore
  stock tablet behavior as the safe end state. See "Blocking issue" above for
  where to resume.



