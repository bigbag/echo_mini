MEMORY
{
    WINDOW (rx) : ORIGIN = MEDIA_OVERLAY_BASE, LENGTH = MEDIA_OVERLAY_CAPACITY
}

SECTIONS
{
    .overlay :
    {
        LONG(0) LONG(0) LONG(0) LONG(0)
        KEEP(*(.overlay.entry))
        *(.text .text.*)
        *(.rodata .rodata.*)
        . = ALIGN(4);
    } > WINDOW
    .data : { *(.data .data.*) } > WINDOW
    .bss (NOLOAD) : { *(.bss .bss.* COMMON) } > WINDOW
    .comment 0 : { *(.comment) }
    .ARM.attributes 0 : { *(.ARM.attributes) }
    /DISCARD/ : { *(.ARM.exidx*) *(.ARM.extab*) }
}
ASSERT(MEDIA_OVERLAY_ENTRY == MEDIA_OVERLAY_BASE + 16, "media entry must follow the header")

ASSERT(SIZEOF(.data) == 0, "media overlay cannot contain mutable data")
ASSERT(SIZEOF(.bss) == 0, "media overlay cannot contain bss")
