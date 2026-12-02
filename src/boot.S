.section .multiboot
.align 8
header_start:
    .long 0xe85250d6
    .long 0
    .long header_end - header_start
    .long -(0xe85250d6 + 0 + (header_end - header_start))

    /* Request a 1024x768x32 framebuffer from GRUB. */
    .short 5
    .short 0
    .long 20
    .long 1024
    .long 768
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
.global _start
.type _start, @function
_start:
    cli
    mov $stack_top, %rsp
    xor %rbp, %rbp
    call kernel_main
1:
    hlt
    jmp 1b
