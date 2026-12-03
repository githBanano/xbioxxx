.section .multiboot
.align 8
header_start:
    .long 0xe85250d6
    .long 0
    .long header_end - header_start
    .long -(0xe85250d6 + 0 + (header_end - header_start))
    /* Ask GRUB for any compatible 32-bit framebuffer mode. */
    .short 5
    .short 0
    .long 20
    .long 1280
    .long 720
    .long 32
    .align 8
    .short 0
    .short 0
    .long 8
header_end:

.section .bss
.align 16
stack_bottom:
    .skip 65536
stack_top:

.section .text
.code32
.global _start
.type _start, @function
_start:
    cli
    mov $stack_top, %esp
    xor %ebp, %ebp
    /* Preserve Multiboot2 magic (EAX) and info pointer (EBX). */
    push %ebx
    push %eax
    call kernel_main
1:
    cli
    hlt
    jmp 1b
