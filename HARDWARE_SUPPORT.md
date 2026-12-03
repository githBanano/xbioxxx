# XBIOXXX hardware support notes

## Keyboard

The current kernel reads the legacy i8042/PS/2 keyboard interface. The PS/2
initialization sequence now explicitly configures translated Set-1 scancodes,
flushes stale controller bytes, and checks keyboard ACK responses.

A USB keyboard only works if the PC firmware provides USB Legacy Keyboard
Support / USB keyboard emulation through the i8042 interface. Enable options
named **Legacy USB Support**, **USB Keyboard Support**, or **USB Compatibility
Support** in BIOS/UEFI setup. If the firmware has no such option, a native USB
HID host-controller driver is required; this kernel does not yet include one.

## Xbox controller

Recent Xbox controllers use USB HID/XInput or Bluetooth HID. XBIOXXX currently
has no xHCI/EHCI host-controller, USB HID, Bluetooth, or XInput driver. Therefore
the controller is not supported yet. Pairing it in firmware or plugging it in
cannot make it work at this stage.

## Monitor

The Multiboot2 framebuffer request now asks GRUB for any compatible 32-bit
graphics mode instead of insisting on 1280x720. The dashboard scales its focus
outline against the reported framebuffer dimensions. If the display still
shows no image, try another output (HDMI/DisplayPort), disable unusual firmware
graphics modes, or test with a basic 1080p monitor. Native GPU modesetting and
EDID handling are not implemented in the kernel.
