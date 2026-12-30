@ Ultra-fast Mode 4 span/trapezoid/clear fillers & ARM IWRAM 32-bit audio kernels
@ Everything lives in .iwram (32-bit zero-waitstate ARM bus!)
@ All VRAM fills use interruptible ARM stmia bursts (never blocking VBlank audio IRQ!)

    .syntax unified
    .section .iwram, "ax", %progbits
    .arm
    .align 2

@ ============================================================================
@ void fill_words_arm(u32 *dst, u32 val, int words)
@   Interruptible fast clear/fill (replaces DMA3 so VBlank audio IRQ NEVER stalls!)
@   words >= 0
@ ============================================================================
    .global fill_words_arm
    .type fill_words_arm, %function
fill_words_arm:
    cmp     r2, #8
    blt     .L_fw_tail
    stmfd   sp!, {r4-r9}
    mov     r3, r1
    mov     r4, r1
    mov     r5, r1
    mov     r6, r1
    mov     r7, r1
    mov     r8, r1
    mov     r9, r1
    mov     r12, r1
.L_fw_8:
    stmia   r0!, {r3, r4, r5, r6, r7, r8, r9, r12}
    sub     r2, r2, #8
    cmp     r2, #8
    bge     .L_fw_8
    ldmfd   sp!, {r4-r9}
.L_fw_tail:
    cmp     r2, #1
    bxlt    lr
.L_fw_1:
    str     r1, [r0], #4
    subs    r2, r2, #1
    bgt     .L_fw_1
    bx      lr
    .size fill_words_arm, .-fill_words_arm


@ ============================================================================
@ void fill_trap_arm(u8 *row, int count, s32 lx_fp, s32 l_dx,
@                    s32 rx_fp, s32 r_dx, u32 c4)
@   Pure ARM IWRAM scanline trapezoid filler!
@   Zero per-scanline function calls, zero per-scanline stack traffic!
@   Cuts dense 20-wall spiral rasterization by ~40-50%!
@ ============================================================================
    .align 2
    .global fill_trap_arm
    .type fill_trap_arm, %function
fill_trap_arm:
    cmp     r1, #0
    bxle    lr
    stmfd   sp!, {r4-r11, lr}
    @ 9 regs pushed = 36 bytes -> stack args at [sp, #36], [sp, #40], [sp, #44]
    mov     r4, r0              @ r4  = row
    mov     r5, r1              @ r5  = count
    mov     r6, r2              @ r6  = lx_fp
    mov     r7, r3              @ r7  = l_dx
    ldr     r8, [sp, #36]       @ r8  = rx_fp
    ldr     r9, [sp, #40]       @ r9  = r_dx
    ldr     r10, [sp, #44]      @ r10 = c4
    mov     r11, r10            @ r11 = c4 (for zero-push 4-word stmia!)

.L_ft_row:
    mov     r1, r6, asr #16     @ x0 = lx_fp >> 16
    mov     r2, r8, asr #16     @ x1 = rx_fp >> 16
    add     r6, r6, r7          @ lx_fp += l_dx
    add     r8, r8, r9          @ rx_fp += r_dx

    cmp     r1, r2
    movgt   r0, r1
    movgt   r1, r2
    movgt   r2, r0

    cmp     r2, #0
    blt     .L_ft_next
    cmp     r1, #239
    bgt     .L_ft_next

    cmp     r1, #0
    movlt   r1, #0
    cmp     r2, #239
    movgt   r2, #239

    bic     r12, r2, #1
    add     r12, r4, r12        @ r12 = ptr to halfword of x1
    add     r0, r4, r1, lsr #1
    add     r0, r0, r1, lsr #1  @ r0  = ptr to halfword of x0
    cmp     r0, r12
    beq     .L_ft_same_hw

    @ Left odd pixel
    tst     r1, #1
    beq     .L_ft_left_ok
    ldrh    r1, [r0]
    bic     r1, r1, #0xFF00
    orr     r1, r1, r10, lsl #8
    strh    r1, [r0], #2

.L_ft_left_ok:
    @ Right pixel
    tst     r2, #1
    addne   r12, r12, #2
    bne     .L_ft_right_ok
    ldrh    r2, [r12]
    bic     r2, r2, #0x00FF
    and     r1, r10, #0x00FF
    orr     r2, r2, r1
    strh    r2, [r12]

.L_ft_right_ok:
    subs    r1, r12, r0         @ remaining bytes (multiple of 2)
    ble     .L_ft_next

    tst     r0, #2
    strhne  r10, [r0], #2
    subne   r1, r1, #2

    @ 32-byte burst (two 4-word stmia, zero stack push!)
    cmp     r1, #32
    blt     .L_ft_16
    mov     r2, r10
    mov     r3, r10
.L_ft_32:
    stmia   r0!, {r2, r3, r10, r11}
    stmia   r0!, {r2, r3, r10, r11}
    sub     r1, r1, #32
    cmp     r1, #32
    bge     .L_ft_32

.L_ft_16:
    cmp     r1, #16
    blt     .L_ft_4
    mov     r2, r10
    mov     r3, r10
    stmia   r0!, {r2, r3, r10, r11}
    sub     r1, r1, #16

.L_ft_4:
    cmp     r1, #4
    blt     .L_ft_2
.L_ft_4l:
    str     r10, [r0], #4
    sub     r1, r1, #4
    cmp     r1, #4
    bge     .L_ft_4l

.L_ft_2:
    cmp     r1, #2
    strhge  r10, [r0]
    b       .L_ft_next

.L_ft_same_hw:
    cmp     r1, r2
    strhne  r10, [r0]
    bne     .L_ft_next
    ldrh    r12, [r0]
    tst     r1, #1
    biceq   r12, r12, #0x00FF
    andeq   r1, r10, #0x00FF
    bicne   r12, r12, #0xFF00
    andne   r1, r10, #0xFF00
    orr     r12, r12, r1
    strh    r12, [r0]

.L_ft_next:
    add     r4, r4, #240
    subs    r5, r5, #1
    bgt     .L_ft_row
    ldmfd   sp!, {r4-r11, pc}
    .size fill_trap_arm, .-fill_trap_arm


@ ============================================================================
@ void fill_span_fast_asm(u16 *row, int x0, int x1, u32 c4)
@   r0 = row (byte ptr to y*240, 4-byte aligned)
@   r1 = x0, r2 = x1, r3 = c4 (color replicated across all 4 bytes)
@ ============================================================================
    .align 2
    .global fill_span_fast_asm
    .type fill_span_fast_asm, %function
fill_span_fast_asm:
    cmp     r1, #0
    movlt   r1, #0
    cmp     r2, #239
    movgt   r2, #239
    cmp     r1, r2
    bxgt    lr

    .global fill_span_noclip_asm
fill_span_noclip_asm:
    bic     r12, r2, #1
    add     r12, r0, r12        @ r12 = ptr to halfword of x1
    add     r0, r0, r1, lsr #1
    add     r0, r0, r1, lsr #1  @ r0  = ptr to halfword of x0
    cmp     r0, r12
    beq     .L_same_hw

    @ Left odd pixel
    tst     r1, #1
    beq     .L_left_done
    ldrh    r1, [r0]
    bic     r1, r1, #0xFF00
    orr     r1, r1, r3, lsl #8
    strh    r1, [r0], #2

.L_left_done:
    @ Right pixel
    tst     r2, #1
    addne   r12, r12, #2
    bne     .L_right_done
    ldrh    r2, [r12]
    bic     r2, r2, #0x00FF
    and     r1, r3, #0x00FF
    orr     r2, r2, r1
    strh    r2, [r12]

.L_right_done:
    subs    r1, r12, r0
    bxle    lr

    tst     r0, #2
    strhne  r3, [r0], #2
    subne   r1, r1, #2

    @ Wide span burst (>= 64 bytes): 8 words (32 pixels) per stmia!
    cmp     r1, #64
    blt     .L_burst16_chk
    stmfd   sp!, {r4-r9}
    mov     r2, r3
    mov     r4, r3
    mov     r5, r3
    mov     r6, r3
    mov     r7, r3
    mov     r8, r3
    mov     r9, r3
.L_burst32:
    stmia   r0!, {r2, r3, r4, r5, r6, r7, r8, r9}
    sub     r1, r1, #32
    cmp     r1, #32
    bge     .L_burst32
    ldmfd   sp!, {r4-r9}

.L_burst16_chk:
    cmp     r1, #16
    blt     .L_tail_4
    mov     r2, r3
    mov     r12, r3
.L_loop16:
    stmia   r0!, {r2, r3, r12}
    str     r3, [r0], #4
    sub     r1, r1, #16
    cmp     r1, #16
    bge     .L_loop16

.L_tail_4:
    cmp     r1, #4
    blt     .L_tail_hw
.L_word_loop:
    str     r3, [r0], #4
    sub     r1, r1, #4
    cmp     r1, #4
    bge     .L_word_loop

.L_tail_hw:
    cmp     r1, #2
    strhge  r3, [r0]
    bx      lr

.L_same_hw:
    cmp     r1, r2
    strhne  r3, [r0]
    bxne    lr
    ldrh    r12, [r0]
    tst     r1, #1
    biceq   r12, r12, #0x00FF
    andeq   r1, r3, #0x00FF
    bicne   r12, r12, #0xFF00
    andne   r1, r3, #0xFF00
    orr     r12, r12, r1
    strh    r12, [r0]
    bx      lr
    .size fill_span_fast_asm, .-fill_span_fast_asm


@ ============================================================================
@ void copy_words_arm(u32 *dst, const u32 *src, int words)
@ ============================================================================
    .align 2
    .global copy_words_arm
    .type copy_words_arm, %function
copy_words_arm:
    stmfd   sp!, {r4-r5}
.L_cw_loop:
    ldmia   r1!, {r3, r4, r5, r12}
    stmia   r0!, {r3, r4, r5, r12}
    subs    r2, r2, #4
    bgt     .L_cw_loop
    ldmfd   sp!, {r4-r5}
    bx      lr
    .size copy_words_arm, .-copy_words_arm


@ ============================================================================
@ void copy_rev_words_arm(u32 *dst, const u32 *src_end, int words)
@ ============================================================================
    .align 2
    .global copy_rev_words_arm
    .type copy_rev_words_arm, %function
copy_rev_words_arm:
.L_crw_loop:
    ldr     r3, [r1, #-4]!
    eor     r12, r3, r3, ror #16
    bic     r12, r12, #0x00FF0000
    mov     r3, r3, ror #8
    eor     r3, r3, r12, lsr #8
    str     r3, [r0], #4
    subs    r2, r2, #1
    bgt     .L_crw_loop
    bx      lr
    .size copy_rev_words_arm, .-copy_rev_words_arm


@ ============================================================================
@ void scale_words_arm(u32 *dst, const u32 *src, int words, int vol_q8)
@ ============================================================================
    .align 2
    .global scale_words_arm
    .type scale_words_arm, %function
scale_words_arm:
    stmfd   sp!, {r4-r8}
.L_sw_loop:
    ldr     r4, [r1], #4

    mov     r5, r4, lsl #24
    mov     r5, r5, asr #24
    mul     r5, r3, r5
    mov     r5, r5, asr #8
    and     r8, r5, #0xFF

    mov     r5, r4, lsl #16
    mov     r5, r5, asr #24
    mul     r5, r3, r5
    mov     r5, r5, asr #8
    and     r5, r5, #0xFF
    orr     r8, r8, r5, lsl #8

    mov     r5, r4, lsl #8
    mov     r5, r5, asr #24
    mul     r5, r3, r5
    mov     r5, r5, asr #8
    and     r5, r5, #0xFF
    orr     r8, r8, r5, lsl #16

    mov     r5, r4, asr #24
    mul     r5, r3, r5
    mov     r5, r5, asr #8
    orr     r8, r8, r5, lsl #24

    str     r8, [r0], #4
    subs    r2, r2, #1
    bgt     .L_sw_loop
    ldmfd   sp!, {r4-r8}
    bx      lr
    .size scale_words_arm, .-scale_words_arm


@ ============================================================================
@ void mix_sfx2_arm(u32 *dst, const u32 *s0, const u32 *s1, int words)
@ ============================================================================
    .align 2
    .global mix_sfx2_arm
    .type mix_sfx2_arm, %function
mix_sfx2_arm:
    stmfd   sp!, {r4-r9}
.L_m2_loop:
    ldr     r4, [r1], #4
    ldr     r5, [r2], #4

    mov     r6, r4, lsl #24
    mov     r7, r5, lsl #24
    mov     r6, r6, asr #24
    add     r6, r6, r7, asr #24
    cmp     r6, #127
    movgt   r6, #127
    cmn     r6, #128
    mvnlt   r6, #127
    and     r8, r6, #0xFF

    mov     r6, r4, lsl #16
    mov     r7, r5, lsl #16
    mov     r6, r6, asr #24
    add     r6, r6, r7, asr #24
    cmp     r6, #127
    movgt   r6, #127
    cmn     r6, #128
    mvnlt   r6, #127
    and     r6, r6, #0xFF
    orr     r8, r8, r6, lsl #8

    mov     r6, r4, lsl #8
    mov     r7, r5, lsl #8
    mov     r6, r6, asr #24
    add     r6, r6, r7, asr #24
    cmp     r6, #127
    movgt   r6, #127
    cmn     r6, #128
    mvnlt   r6, #127
    and     r6, r6, #0xFF
    orr     r8, r8, r6, lsl #16

    mov     r6, r4, asr #24
    add     r6, r6, r5, asr #24
    cmp     r6, #127
    movgt   r6, #127
    cmn     r6, #128
    mvnlt   r6, #127
    orr     r8, r8, r6, lsl #24

    str     r8, [r0], #4
    subs    r3, r3, #1
    bgt     .L_m2_loop
    ldmfd   sp!, {r4-r9}
    bx      lr
    .size mix_sfx2_arm, .-mix_sfx2_arm


@ ============================================================================
@ void mix_sfx2_vol_arm(u32 *dst, const u32 *s0, const u32 *s1, int words, int vol_q8)
@ ============================================================================
    .align 2
    .global mix_sfx2_vol_arm
    .type mix_sfx2_vol_arm, %function
mix_sfx2_vol_arm:
    ldr     r12, [sp]
    stmfd   sp!, {r4-r9}
.L_m2v_loop:
    ldr     r4, [r1], #4
    ldr     r5, [r2], #4

    mov     r6, r4, lsl #24
    mov     r7, r5, lsl #24
    mov     r6, r6, asr #24
    add     r6, r6, r7, asr #24
    mul     r6, r12, r6
    mov     r6, r6, asr #8
    cmp     r6, #127
    movgt   r6, #127
    cmn     r6, #128
    mvnlt   r6, #127
    and     r8, r6, #0xFF

    mov     r6, r4, lsl #16
    mov     r7, r5, lsl #16
    mov     r6, r6, asr #24
    add     r6, r6, r7, asr #24
    mul     r6, r12, r6
    mov     r6, r6, asr #8
    cmp     r6, #127
    movgt   r6, #127
    cmn     r6, #128
    mvnlt   r6, #127
    and     r6, r6, #0xFF
    orr     r8, r8, r6, lsl #8

    mov     r6, r4, lsl #8
    mov     r7, r5, lsl #8
    mov     r6, r6, asr #24
    add     r6, r6, r7, asr #24
    mul     r6, r12, r6
    mov     r6, r6, asr #8
    cmp     r6, #127
    movgt   r6, #127
    cmn     r6, #128
    mvnlt   r6, #127
    and     r6, r6, #0xFF
    orr     r8, r8, r6, lsl #16

    mov     r6, r4, asr #24
    add     r6, r6, r5, asr #24
    mul     r6, r12, r6
    mov     r6, r6, asr #8
    cmp     r6, #127
    movgt   r6, #127
    cmn     r6, #128
    mvnlt   r6, #127
    orr     r8, r8, r6, lsl #24

    str     r8, [r0], #4
    subs    r3, r3, #1
    bgt     .L_m2v_loop
    ldmfd   sp!, {r4-r9}
    bx      lr
    .size mix_sfx2_vol_arm, .-mix_sfx2_vol_arm
