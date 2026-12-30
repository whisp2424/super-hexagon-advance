    .section .crt0, "ax"
    .arm
    .global _start

_start:
    b       rom_entry

    /* 156-byte Nintendo Logo bitmap (standard GBA header space, filled by fix_rom.py if needed) */
    .space  156, 0x00

    /* 0xA0: Game Title (12 bytes) */
    .ascii  "SUPERHEXAGON"
    /* 0xAC: Game Code (4 bytes) */
    .ascii  "ASHE"
    /* 0xB0: Maker Code (2 bytes) */
    .ascii  "01"
    /* 0xB2: Fixed value (0x96) */
    .byte   0x96
    /* 0xB3: Main unit code */
    .byte   0x00
    /* 0xB4: Device type */
    .byte   0x00
    /* 0xB5: Reserved (7 bytes) */
    .space  7, 0x00
    /* 0xBC: Software version */
    .byte   0x00
    /* 0xBD: Complement check (patched by tools/fix_rom.py) */
    .byte   0x00
    /* 0xBE: Reserved (2 bytes) */
    .space  2, 0x00

    /* 0xC0: Multiboot entry stubs */
    .space  0x20, 0x00

    .align 4
rom_entry:
    /* Set IRQ mode stack */
    mov     r0, #0x12
    msr     cpsr, r0
    ldr     sp, =0x03007FA0

    /* Set System mode stack */
    mov     r0, #0x1F
    msr     cpsr, r0
    ldr     sp, =0x03007F00

    /* Configure fast ROM waitstates (3/1 + prefetch enabled) */
    ldr     r0, =0x04000204
    ldr     r1, =0x4317
    strh    r1, [r0]

    /* Copy .iwram section from ROM to IWRAM */
    ldr     r0, =__iwram_lma
    ldr     r1, =__iwram_start
    ldr     r2, =__iwram_end
    bl      copy_words

    /* Copy .data section from ROM to EWRAM */
    ldr     r0, =__data_lma
    ldr     r1, =__data_start
    ldr     r2, =__data_end
    bl      copy_words

    /* Zero .bss in EWRAM */
    ldr     r0, =__bss_start
    ldr     r1, =__bss_end
    bl      zero_words

    /* Zero .iwram_bss in IWRAM */
    ldr     r0, =__iwram_bss_start
    ldr     r1, =__iwram_bss_end
    bl      zero_words

    /* Register IRQ handler at BIOS IRQ vector (0x03007FFC) */
    ldr     r0, =0x03007FFC
    ldr     r1, =irq_dispatcher
    str     r1, [r0]

    /* Jump to main() */
    ldr     r0, =main
    mov     lr, pc
    bx      r0

1:
    b       1b

copy_words:
    cmp     r1, r2
    bxhs    lr
2:
    ldr     r3, [r0], #4
    str     r3, [r1], #4
    cmp     r1, r2
    blo     2b
    bx      lr

zero_words:
    mov     r3, #0
    cmp     r0, r1
    bxhs    lr
3:
    str     r3, [r0], #4
    cmp     r0, r1
    blo     3b
    bx      lr

    /* Fast IRQ dispatcher in IWRAM */
    .section .iwram, "ax"
    .arm
    .global irq_dispatcher
    .extern g_irq_vblank_count
    .extern g_irq_callback
irq_dispatcher:
    ldr     r0, =0x04000200
    ldr     r1, [r0]            /* r1 = IE (low16) | IF (high16) */
    and     r2, r1, r1, lsr #16 /* pending = IE & IF */

    /* Acknowledge pending IRQs in IF and BIOS IF copy */
    strh    r2, [r0, #2]
    ldr     r3, =0x03007FF8
    ldrh    r12, [r3]
    orr     r12, r12, r2
    strh    r12, [r3]

    /* Check VBlank IRQ (bit 0) */
    tst     r2, #1
    bxeq    lr

    push    {r0-r3, r12, lr}
    ldr     r0, =g_irq_vblank_count
    ldr     r1, [r0]
    add     r1, r1, #1
    str     r1, [r0]

    ldr     r0, =g_irq_callback
    ldr     r0, [r0]
    cmp     r0, #0
    beq     4f
    mov     lr, pc
    bx      r0
4:
    pop     {r0-r3, r12, lr}
    bx      lr
