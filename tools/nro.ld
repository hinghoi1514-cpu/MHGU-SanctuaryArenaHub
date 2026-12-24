OUTPUT_FORMAT("elf32-littlearm")
OUTPUT_ARCH(arm)
ENTRY(_start)

PHDRS {
    text   PT_LOAD FLAGS(5); /* R | X */
    rodata PT_LOAD FLAGS(4); /* R */
    data   PT_LOAD FLAGS(6); /* R | W */
    dyn    PT_DYNAMIC FLAGS(6);
}

SECTIONS {
    . = 0x0;

    __text_start__ = .;
    .text : {
        KEEP(*(.text.nro_header))
        *(.text .text.*)
        *(.plt .plt.*)
        *(.glue_7 .glue_7t)
        . = ALIGN(0x1000);
    } :text
    __text_end__ = .;

    . = ALIGN(0x1000);
    __rodata_start__ = .;
    .rodata : {
        KEEP(*(.rodata.mod0))
        *(.rodata .rodata.*)
    } :rodata
    .hash     : { *(.hash) } :rodata
    .dynsym   : { *(.dynsym) } :rodata
    .dynstr   : { *(.dynstr) } :rodata
    .rel.dyn  : { *(.rel.dyn .rel.init_array .rel.fini_array) } :rodata
    .rel.plt  : { *(.rel.plt) } :rodata
    . = ALIGN(0x1000);
    __rodata_end__ = .;

    . = ALIGN(0x1000);
    __data_start__ = .;
    .dynamic : {
        _DYNAMIC = .;
        *(.dynamic)
    } :data :dyn
    .got : {
        *(.got.plt)
        *(.got)
    } :data
    .init_array : ALIGN(4) {
        __init_array_start = .;
        KEEP(*(SORT_BY_INIT_PRIORITY(.init_array.*)))
        KEEP(*(.init_array))
        __init_array_end = .;
    } :data
    .fini_array : ALIGN(4) {
        __fini_array_start = .;
        KEEP(*(SORT_BY_INIT_PRIORITY(.fini_array.*)))
        KEEP(*(.fini_array))
        __fini_array_end = .;
    } :data
    .data : {
        *(.data .data.*)
        . = ALIGN(0x1000);
    } :data
    __data_end__ = .;

    . = ALIGN(0x1000);
    __bss_start__ = .;
    .bss (NOLOAD) : {
        *(.bss.rtld)
        *(.bss .bss.*)
        *(COMMON)
        . = ALIGN(0x1000);
    } :data
    __bss_end__ = .;

    /DISCARD/ : {
        *(.ARM.exidx .ARM.exidx.*)
        *(.ARM.extab .ARM.extab.*)
        *(.comment)
        *(.note.*)
        *(.eh_frame*)
        *(.gnu.hash)
        *(.gnu.version*)
    }
}
