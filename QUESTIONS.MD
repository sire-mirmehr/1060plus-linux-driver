# T501 Driver — Questions for the user & ways you can help

(Please answer in this file or in chat — I will update it as things get resolved.)

## Questions (in priority order)

1. **The semi-working driver you mentioned** — is it for THIS exact tablet (T501 / 08f2:6811)?yes
   - Where is it (path/URL)? Source code or binary?https://github.com/marvinbelfort/mx002_linux_driver
   - What quirks/bugs does it have? (This tells me what to avoid/fix.)limited pressure support and when i try to draw a curve, it make the curve into small stairs
   - I will NOT reuse its code — only learn the USB protocol from it.

2. **Do you have the official Windows driver?**yes. now you should see both mac and widnows driver
   - It's also on the tablet's internal CD-ROM (`/dev/sr0`, 244 MB) which I can't mount
     without root — but if you have an installer .exe/.zip from the seller, drop it in this
     project folder and I'll reverse-engineer the mode-switch/config reports from it.

3. **Sudo help** — I need ONE command from you (per boot):
   ```
   sudo bash /home/MirMehr/WorkZone/Programming/Apps/GraphicalTabletDriver/t501_sudo_setup.sh
   ```
   It only: chmods /dev/hidraw9 + /dev/hidraw10 + /dev/uinput for your user,
   mounts the driver CD-ROM read-only to /mnt/t501, and dumps HID report descriptors.
   (hidraw numbers change on replug — tell me if it errors.) i did it

4. **Physical tablet questions**
   - Is there a button/switch on the tablet (phone/PC mode, Bluetooth, etc.)? How many side
     buttons does the PEN have? Any express keys on the tablet surface?no there is no toggle switch or button is available, but there are some keys for A, B, ctrl+-, ctrl++, [,],middle mouse button up, tab, ctrl, alt, middle mouse button down, space (these shortcuts are mostly use in apps like krita, photoshop and gimp). on pen there are 2 button that can be custom set
   - When the "phone area" works today: does it react to your FINGER (touch) or the PEN? it only supports pen and yes, it intracts
     Does pen pressure work there at all?i dont know the answer to this one
   - What are the advertised specs from the listing (pressure levels 4096/8192?, resolution
     LPI, active area size)? A product URL is fine.there is a pdf file in this folder which has lots of info about this tablet

5. **Environment**
   - Desktop environment + X11 or Wayland? (affects how the virtual tablet is picked up) i only want wayland
   - Which app do you draw in (Krita/GIMP/etc.)? Do you already use xf86-input-wacom?i dont target any specific app. i want it to work with linux. all apps. dont know that xf86bluhbluh is

   - Should the tablet map to the FULL desktop, one specific monitor, or be selectable? selectable

## Ways you can help (pick any you can do)

A. **Run the sudo script** (above) when I ask — this unblocks descriptor dumps and testing.

B. **Provide drivers** for reverse engineering:
   - Official Windows driver (.exe/.msi/.zip) — even for a *similar* rebranded tablet.
   - A macOS driver if one exists.
   - The semi-working Linux driver you mentioned (source or binary).

C. **USB traffic capture on Windows** (gold standard, optional):
   - Install USBPcap + Wireshark on a Windows machine, plug the tablet in, start capture,
     launch the official driver, draw a little, save as .pcapng, give me the file.
   - From that I can see the EXACT feature/output reports the Windows driver sends. i can not provide it yet. continue for now. i will give it to you later or on another session

D. **Operate the tablet on demand**: when I record hidraw packets I'll ask you to
   (in order): hover pen in each corner, press pen in corners with light/medium/heavy
   pressure, press pen side-buttons, tap express keys, slide finger in the phone area.

E. **Test builds**: run the compiled driver (`sudo ./t501-driver` or with uinput chmod)
   and report what works (I'll ask you to open `evtest` or a drawing app while testing).

