.syntax unified
.arm

/* NRO0 header sits at virtual address 0x00000000 (first 0x80 bytes of .text) */
.section .text.nro_header, "ax", %progbits
.global _start
.type _start, %function
_start:
    .word 0                     /* +0x00: unused / branch */
    .word __mod0_start - _start /* +0x04: MOD0 offset */
    .word 0                     /* +0x08: padding */
    .word 0                     /* +0x0C: padding */
    .ascii "NRO0"               /* +0x10: magic */
    .word 0                     /* +0x14: format version */
    .word 0                     /* +0x18: total image size (patched by elf2nro.js) */
    .word 0                     /* +0x1C: flags */
    .word 0, 0                  /* +0x20: text_off, text_size (patched by elf2nro.js) */
    .word 0, 0                  /* +0x28: ro_off, ro_size (patched by elf2nro.js) */
    .word 0, 0                  /* +0x30: data_off, data_size (patched by elf2nro.js) */
    .word 0                     /* +0x38: bss_size (patched by elf2nro.js) */
    .word 0                     /* +0x3C: reserved */
    .space 0x40, 0              /* +0x40..0x7F: build id + reserved */

.section .rodata.mod0, "a", %progbits
.align 2
.global __mod0_start
__mod0_start:
    .ascii "MOD0"
    .word _DYNAMIC - __mod0_start
    .word __bss_start__ - __mod0_start
    .word __bss_end__ - __mod0_start
    .word 0
    .word 0
    .word __rtld_module_obj - __mod0_start

.section .bss.rtld, "aw", %nobits
.align 4
__rtld_module_obj:
    .space 64
