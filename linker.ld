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

    /* End of loaded kernel image (text+rodata+data). .bss follows but is
     * not stored in the binary, so use this for computing the on-disk size. */
    _kernel_image_end = .;

    .bss : {
        *(.bss)
        *(COMMON)
    }

    /* _start() zeroes .bss before calling kmain — the bootloader only
     * loads file-backed sections (.text/.rodata/.data), so without this
     * every zero-initialised global (proc_count, ready_head, ...) holds
     * whatever happened to be in RAM. */
    _bss_start = ADDR(.bss);
    _bss_end   = ADDR(.bss) + SIZEOF(.bss);

    _kernel_end = .;
}
