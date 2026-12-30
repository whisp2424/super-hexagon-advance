ENTRY(_start)

MEMORY {
    EWRAM (rwx) : ORIGIN = 0x02000000, LENGTH = 256K
    IWRAM (rwx) : ORIGIN = 0x03000000, LENGTH = 32K
    ROM   (rx)  : ORIGIN = 0x08000000, LENGTH = 32M
}

SECTIONS {
    .text : ALIGN(4) {
        KEEP(*(.crt0))
        *(.text .text.*)
        *(.stub .gnu.linkonce.t.*)
        . = ALIGN(4);
    } > ROM

    .rodata : ALIGN(4) {
        *(.rodata .rodata.*)
        *(.gnu.linkonce.r.*)
        . = ALIGN(4);
    } > ROM

    .iwram : ALIGN(4) {
        __iwram_start = .;
        *(.iwram .iwram.*)
        *(.iwram_data .iwram_data.*)
        . = ALIGN(4);
        __iwram_end = .;
    } > IWRAM AT > ROM
    __iwram_lma = LOADADDR(.iwram);

    .data : ALIGN(4) {
        __data_start = .;
        *(.data .data.*)
        *(.gnu.linkonce.d.*)
        . = ALIGN(4);
        __data_end = .;
    } > EWRAM AT > ROM
    __data_lma = LOADADDR(.data);

    .ewram : ALIGN(4) {
        *(.ewram .ewram.*)
        . = ALIGN(4);
    } > EWRAM

    .bss (NOLOAD) : ALIGN(4) {
        __bss_start = .;
        *(.bss .bss.*)
        *(.gnu.linkonce.b.*)
        *(COMMON)
        . = ALIGN(4);
        __bss_end = .;
    } > EWRAM

    .iwram_bss (NOLOAD) : ALIGN(4) {
        __iwram_bss_start = .;
        *(.iwram_bss .iwram_bss.*)
        . = ALIGN(4);
        __iwram_bss_end = .;
    } > IWRAM

    /* Reserve top 256 bytes of IWRAM for BIOS IRQ vector/stacks */
    __iwram_limit = 0x03007E00;
    ASSERT(__iwram_bss_end <= __iwram_limit, "IWRAM overflow!")
    __end__ = .;

    /DISCARD/ : {
        *(.ARM.exidx* .ARM.extab*)
        *(.comment)
        *(.eh_frame*)
    }
}
