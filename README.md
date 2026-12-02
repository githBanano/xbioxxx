# Xbox 360 OS for PC (xbioxxx)

A clean-room, PC-bootable project exploring an Xbox 360 Metro-inspired dashboard. This repository does **not** contain Microsoft's proprietary Xbox 360 operating system, Xbox LIVE implementation, or Xbox 360 game compatibility layer.

## Build ISO

The GitHub Actions workflow at `.github/workflows/build-iso.yml` builds a bootable BIOS/UEFI ISO on every push and can be started manually. Download `xbioxxx-iso` from the workflow run's Artifacts section.

Local build dependencies (Ubuntu/Debian): `gcc-multilib nasm grub-pc-bin grub-efi-amd64-bin xorriso mtools make`.

Run `make iso`. Output: `build/xbioxxx.iso`.

## Current stage

This is an early bootable foundation: GRUB loads a freestanding 32-bit Multiboot kernel that displays a Metro-inspired text dashboard and supports basic keyboard navigation. It is not yet a complete operating system. Hardware drivers, persistent storage, networking, audio, USB/Xbox controller support, user accounts, avatars, and a full graphical compositor remain future work.

## Booting

Test in QEMU first: `qemu-system-i386 -cdrom build/xbioxxx.iso -m 256M`. Do not install to or repartition a real disk. The ISO is a live boot prototype and does not modify disks.

## Legal

Xbox and Xbox 360 are trademarks of Microsoft. This independent clean-room project is not affiliated with or endorsed by Microsoft. Visual references are used as inspiration; no proprietary firmware or copyrighted system files are included.
