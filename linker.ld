OUTPUT_FORMAT(elf32-i386)
ENTRY(main)

SECTIONS {
    . = 0x20000;
    _kernel_start = .;

    .text : {
        *(.text)
    }

    .rodata : {
        *(.rodata)
    }

    .data : {
        *(.data)
    }

    .bss : {
        __bss_start = .;
        *(.bss)
        *(COMMON)
        __bss_end = .;
    }

    _kernel_end = .;
}