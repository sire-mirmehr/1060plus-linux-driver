# AGENTS.md

Working environment + hard-earned facts for agents in this repo. Full history and
packet-format details live in `NOTES.md` — read the latest "Project status" section
there before doing anything nontrivial, and append new findings to it at the end of
a session.

## Environment (matters for every command)

- **No passwordless sudo.** Never ask for the user's password; give exact commands
  for the user to run and have them paste the output. Batch sudo work.
- User's machine: Arch Linux, Wayland + Hyprland (new **Lua** config, not
  `.conf`), main monitor HDMI-A-3. Not a VM (the 09-05 VirtualBox notes are history).
- The tablet is real hardware attached via USB (`08f2:6811`, node like
  `/dev/bus/usb/001/0XX` — devnum changes on replug, always resolve dynamically).
- While `t501d` runs, the tablet's kernel input dies (we claim its interfaces).
  A crashed/killed daemon can leave the tablet dead until replug.

## Build & test

```
make            # t501d, t501-capture, t501-test, t501-emit-test
make test       # parser unit tests; must print "all parse tests passed"
```

gcc warns about snprintf truncation in `device.c` — pre-existing, ignore.

## Verified hardware facts (do not "fix" these away)

- **All data flows on interface 1 / EP 0x83** (64-byte packets). EP 0x85 (if2,
  8 bytes) has NEVER produced a packet — don't waste time reading it.
- Packet = report id 6 record: `[1:3]` X BE, `[3:5]` Y BE (**bit15 = top-margin
  flag, mask with 0x7FFF**), `[5:7]` pressure BE **inverted** (~1740 hover /
  ~800 full press), `[9]` pen buttons 02/04/06, `[10]` status 05=touch/0a=hover/
  0f=out-of-range, `[11:12]` express keys active-low, idle `FF 33`.
- Packets with status 0f carry a countdown (−100/packet) in the pressure field,
  not pressure. They must be skipped AND must not refresh the proximity timer.
- **Touch requires status==0x05 AND pressure>0.** Pressure alone wobbles ~150
  below base while hovering → false taps otherwise (this shipped a bug once).
- The mode-switch feature report (`08 03 00 FF F0 00 FF F0`, if2) is a verified
  **no-op** for the data stream. Keep sending it (vendor parity), don't rely on it.
- `usb_reset` in the daemon: unnecessary. If testing it via t501-capture, a
  USBDEVFS_RESET drops the usbfs interface claims — you must sleep + re-claim
  before any further ioctl (the capture tool already does).

## Express keys — leave disabled

`t501.ini` has `keys_enabled=0` on purpose: the physical-key→bit map is only
high-confidence for keys 1-6 (table in NOTES.md), and a mis-mapped virtual
keyboard once **ate the user's real keyboard** (stuck modifiers). Don't enable
without a clean key-only capture; the keys device must release everything on
every exit path (see `release_all_keys()`).

## t501-capture (reverse-engineering tool)

- `--dual` alternates EPs per ATTEMPT (early bug: it used the packet counter,
  which doesn't increment when nothing arrives — never re-introduce).
- `-e 0x83` overrides endpoint, `--reset` does claim→reset→re-claim→switch,
  `--rdesc` dumps both HID report descriptors, `--script` runs a guided ~2-min
  calibration (user needs ≥3.5 s per step and drifts 1-2 steps behind the
  banners; keys 1-6 data is reliable, 7-14 sparse).
- Analyze CSVs with python3 (`ep` column added 2026-09-06; t_ms is milliseconds).

## Hyprland (user-facing mapping)

- Device config matches **sanitized names**: our virtual pen is
  `t501-tablet-pen` (kernel node: `sz-ping-it-inc.--[t501]-driver-inside-tablet`).
  Verify with `hyprctl devices | grep -iA3 t501`.
- `hyprctl keyword` is removed in this Hyprland build. Config applies when the
  device is created → after editing config, reload Hyprland THEN restart t501d.

## Conventions

- `t501.ini` (repo) is the source of config truth; `/etc/t501/t501.ini` is
  installed by `install.sh` and is NOT auto-synced.
- README.md documents packet format + limitations; keep it in sync when the
  decode changes. Tested-environment disclaimer (Arch/Wayland/Hyprland only)
  must be preserved.
- Commit only when the user asks. Git identity exists globally (Amir);
  remote = github.com:ZeroTraceAmir/1060plus-linux-driver (branch `main`).
