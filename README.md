# Xbox 360 OS for PC (xbioxxx)

Clean-room hobby OS project: a PC-bootable Metro-inspired dashboard, built from original code. It does not contain Microsoft's proprietary Xbox 360 OS, Xbox LIVE implementation, or an Xbox 360 game compatibility layer.

## Build

GitHub Actions builds the ISO on every push to `main` and also supports manual runs. Open **Actions → Build Xbox 360 OS ISO → latest successful run → Artifacts** and download `xbox360-os-pc-iso`.

Local build on Ubuntu/Debian:

```sh
sudo apt-get update
sudo apt-get install -y build-essential gcc-multilib grub-pc-bin grub-common xorriso mtools
make clean iso
```

Output: `build/xbox360-os-pc.iso`.

## Current implementation

- Multiboot2 boot header and freestanding x86 (32-bit protected-mode) kernel.
- GRUB requests a 1024×768×32 linear framebuffer.
- Original framebuffer drawing routines and a Metro-inspired dashboard layout.
- Keyboard navigation using arrow keys, Enter to open sections, and Esc to return.
- Dedicated prototype panels for Social, Games, Video, Music, Applications, and System Settings.
- Basic legacy PS/2 keyboard input polling.

This is an early bootable visual prototype, **not a complete Xbox 360 operating system**. The current kernel does not yet provide a full graphical compositor, persistent filesystem, disk installer, networking, audio, USB/Xbox controller drivers, user accounts, avatars, Xbox LIVE, or game compatibility. Those require substantial independent implementations and hardware testing.

## Test safely

Use a virtual machine first. Example with QEMU: `qemu-system-i386 -m 256M -cdrom build/xbox360-os-pc.iso`. The ISO is a live prototype and does not install to or repartition disks.

## Legal

Xbox and Xbox 360 are trademarks of Microsoft. This independent clean-room project is not affiliated with or endorsed by Microsoft. No proprietary firmware or copyrighted Xbox system files are included.
