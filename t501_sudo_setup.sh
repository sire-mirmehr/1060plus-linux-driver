#!/bin/bash
# T501 tablet: grant user access for driver development/testing
# Updated 2026-09-05: hidraw numbers for this VM: hidraw1 (If1) / hidraw2 (If2)
set -x

# 1. Let this user read the tablet's hidraw nodes (resets on replug/reboot)
chmod a+rw /dev/hidraw1 /dev/hidraw2 2>/dev/null

# 2. Give access to uinput (needed to create the virtual tablet)
chmod a+rw /dev/uinput 2>/dev/null

# 3. Mount the internal Windows-driver CD-ROM
mkdir -p /mnt/t501
mount -o ro /dev/sr0 /mnt/t501 2>/dev/null || true

# 4. Dump the HID report descriptors for both tablet interfaces
usbhid-dump -d 08f2:6811 -e descriptor -i all > /tmp/opencode/t501_rdesc.txt 2>&1 || \
usbhid-dump -d 08f2:6811 -e descriptor > /tmp/opencode/t501_rdesc.txt 2>&1

ls -la /mnt/t501 2>/dev/null
echo DONE
