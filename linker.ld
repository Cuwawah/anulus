/* linker.ld — load kernel at 1 MiB */

ENTRY(_start)

SECTIONS
{
    . = 0x10000;              /* 1 MiB */

    .text : {
        *(.text)
        *(.multiboot)          /* multiboot header after _start */
    }

    .rodata : {
        *(.rodata)
    }

    .data : {
        *(.data)
    }

    .bss : {
        *(.bss)
        *(COMMON)
    }

    _kernel_end = .;
}
