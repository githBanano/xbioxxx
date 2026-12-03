CC := gcc
LD := ld
CFLAGS := -m32 -std=gnu11 -O2 -Wall -Wextra -Werror -ffreestanding -fno-stack-protector -fno-pic -fno-pie -fno-builtin -mno-mmx -mno-sse -mno-sse2 -Iinclude
LDFLAGS := -m elf_i386 -nostdlib -z max-page-size=0x1000 -T linker.ld
BUILD := build
ISO_ROOT := $(BUILD)/iso

.PHONY: all kernel assets iso clean
all: iso

$(BUILD):
	mkdir -p $(BUILD)

$(BUILD)/boot.o: src/boot.S | $(BUILD)
	$(CC) $(CFLAGS) -c $< -o $@

$(BUILD)/kernel.o: src/kernel.c | $(BUILD)
	$(CC) $(CFLAGS) -c $< -o $@

$(BUILD)/kernel.elf: $(BUILD)/boot.o $(BUILD)/kernel.o linker.ld
	$(LD) $(LDFLAGS) -o $@ $(BUILD)/boot.o $(BUILD)/kernel.o
	grub-file --is-x86-multiboot2 $@

kernel: $(BUILD)/kernel.elf

iso: $(BUILD)/kernel.elf
	mkdir -p $(ISO_ROOT)/boot/grub
	cp $(BUILD)/kernel.elf $(ISO_ROOT)/boot/kernel.elf
	cp grub/grub.cfg $(ISO_ROOT)/boot/grub/grub.cfg
	grub-mkrescue -o $(BUILD)/xbox360-os-pc.iso $(ISO_ROOT)

clean:
	rm -rf $(BUILD)
