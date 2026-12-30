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
@ void fill_trap_noclip_arm(u8 *row, int count, s32 lx_fp, s32 l_dx,
@                           s32 rx_fp, s32 r_dx, u32 c4)
@   Ultra-fast ARM IWRAM scanline trapezoid filler!
@   - Branchless 16/8/4/2 tail (eliminates loop & branch flushes on walls!)
@   - Conditional odd-edge RMW (zero branch flushes!)
@   - noclip entry skips swap + bounds clamping when affine endpoints fit [0..239]
@ ============================================================================
    .align 2
    .global fill_trap_arm
    .type fill_trap_arm, %function
fill_trap_arm:
    cmp     r1, #0
    bxle    lr
    stmfd   sp!, {r4-r11, lr}
    mov     r4, r0              @ r4  = row
    mov     r5, r1              @ r5  = count
    mov     r6, r2              @ r6  = lx_fp
    mov     r7, r3              @ r7  = l_dx
    ldr     r8, [sp, #36]       @ r8  = rx_fp
    ldr     r9, [sp, #40]       @ r9  = r_dx
    ldr     r10, [sp, #44]      @ r10 = c4
    mov     r11, r10            @ r11 = c4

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
    bic     r0, r1, #1
    add     r0, r4, r0          @ r0  = ptr to halfword of x0
    cmp     r0, r12
    beq     .L_ft_same_hw

    @ Left odd pixel (branchless conditional RMW)
    tst     r1, #1
    ldrhne  r3, [r0]
    bicne   r3, r3, #0xFF00
    orrne   r3, r3, r10, lsl #8
    strhne  r3, [r0], #2

    @ Right pixel (branchless conditional RMW; c4>>24 == c4&0xFF)
    tst     r2, #1
    addne   r12, r12, #2
    ldrheq  r3, [r12]
    biceq   r3, r3, #0x00FF
    orreq   r3, r3, r10, lsr #24
    strheq  r3, [r12]

    subs    r1, r12, r0         @ remaining bytes (multiple of 2)
    ble     .L_ft_next

    tst     r0, #2
    strhne  r10, [r0], #2
    subne   r1, r1, #2

    mov     r2, r10
    mov     r3, r10
    cmp     r1, #32
    blt     .L_ft_tail
.L_ft_32:
    stmia   r0!, {r2, r3, r10, r11}
    stmia   r0!, {r2, r3, r10, r11}
    sub     r1, r1, #32
    cmp     r1, #32
    bge     .L_ft_32

.L_ft_tail:
    @ Branchless 16/8/4/2 tail (zero loops, zero branch flushes!)
    tst     r1, #16
    stmiane r0!, {r2, r3, r10, r11}
    tst     r1, #8
    stmiane r0!, {r10, r11}
    tst     r1, #4
    strne   r10, [r0], #4
    tst     r1, #2
    strhne  r10, [r0]

.L_ft_next:
    add     r4, r4, #240
    subs    r5, r5, #1
    bgt     .L_ft_row
    ldmfd   sp!, {r4-r11, lr}
    bx      lr

.L_ft_same_hw:
    cmp     r1, r2
    strhne  r10, [r0]
    bne     .L_ft_next
    ldrh    r12, [r0]
    tst     r1, #1
    biceq   r12, r12, #0x00FF
    orreq   r12, r12, r10, lsr #24
    bicne   r12, r12, #0xFF00
    andne   r1, r10, #0xFF00
    orrne   r12, r12, r1
    strh    r12, [r0]
    add     r4, r4, #240
    subs    r5, r5, #1
    bgt     .L_ft_row
    ldmfd   sp!, {r4-r11, lr}
    bx      lr
    .size fill_trap_arm, .-fill_trap_arm


    .align 2
    .global fill_trap_noclip_arm
    .type fill_trap_noclip_arm, %function
fill_trap_noclip_arm:
    cmp     r1, #0
    bxle    lr
    stmfd   sp!, {r4-r11, lr}
    mov     r4, r0              @ r4  = row
    mov     r5, r1              @ r5  = count
    mov     r6, r2              @ r6  = lx_fp
    mov     r7, r3              @ r7  = l_dx
    ldr     r8, [sp, #36]       @ r8  = rx_fp
    ldr     r9, [sp, #40]       @ r9  = r_dx
    ldr     r10, [sp, #44]      @ r10 = c4
    mov     r11, r10            @ r11 = c4

.L_ftn_row:
    mov     r1, r6, asr #16     @ x0 (guaranteed 0 <= x0 <= x1 <= 239)
    mov     r2, r8, asr #16     @ x1
    add     r6, r6, r7
    add     r8, r8, r9

    bic     r12, r2, #1
    add     r12, r4, r12
    bic     r0, r1, #1
    add     r0, r4, r0
    cmp     r0, r12
    beq     .L_ftn_same_hw

    tst     r1, #1
    ldrhne  r3, [r0]
    bicne   r3, r3, #0xFF00
    orrne   r3, r3, r10, lsl #8
    strhne  r3, [r0], #2

    tst     r2, #1
    addne   r12, r12, #2
    ldrheq  r3, [r12]
    biceq   r3, r3, #0x00FF
    orreq   r3, r3, r10, lsr #24
    strheq  r3, [r12]

    subs    r1, r12, r0
    ble     .L_ftn_next

    tst     r0, #2
    strhne  r10, [r0], #2
    subne   r1, r1, #2

    mov     r2, r10
    mov     r3, r10
    cmp     r1, #32
    blt     .L_ftn_tail
.L_ftn_32:
    stmia   r0!, {r2, r3, r10, r11}
    stmia   r0!, {r2, r3, r10, r11}
    sub     r1, r1, #32
    cmp     r1, #32
    bge     .L_ftn_32

.L_ftn_tail:
    tst     r1, #16
    stmiane r0!, {r2, r3, r10, r11}
    tst     r1, #8
    stmiane r0!, {r10, r11}
    tst     r1, #4
    strne   r10, [r0], #4
    tst     r1, #2
    strhne  r10, [r0]

.L_ftn_next:
    add     r4, r4, #240
    subs    r5, r5, #1
    bgt     .L_ftn_row
    ldmfd   sp!, {r4-r11, lr}
    bx      lr

.L_ftn_same_hw:
    cmp     r1, r2
    strhne  r10, [r0]
    bne     .L_ftn_next
    ldrh    r12, [r0]
    tst     r1, #1
    biceq   r12, r12, #0x00FF
    orreq   r12, r12, r10, lsr #24
    bicne   r12, r12, #0xFF00
    andne   r1, r10, #0xFF00
    orrne   r12, r12, r1
    strh    r12, [r0]
    add     r4, r4, #240
    subs    r5, r5, #1
    bgt     .L_ftn_row
    ldmfd   sp!, {r4-r11, lr}
    bx      lr
    .size fill_trap_noclip_arm, .-fill_trap_noclip_arm


@ ============================================================================
@ void fill_wedge_half_arm(u8 *row, int count, WedgeRay *rays, int n_rays, u32 fallback_c4)
@   Zero-overdraw, ZERO-VRAM-READ streaming radial wedge filler!
@   WedgeRay layout (16B): [0]=x_fp, [4]=slope_fp, [8]=c4_left, [12]=c4_right
@   Every halfword of the 240-pixel scanline is written EXACTLY ONCE!
@ ============================================================================
    .align 2
    .global fill_wedge_half_arm
    .type fill_wedge_half_arm, %function
fill_wedge_half_arm:
    cmp     r1, #0
    bxle    lr
    stmfd   sp!, {r4-r11, lr}
    @ 9 regs pushed = 36 bytes -> fallback_c4 at [sp, #36]
    sub     sp, sp, #12
    @ [sp, #0] = rays base, [sp, #4] = n_rays, [sp, #8] = fallback_c4
    str     r2, [sp, #0]
    str     r3, [sp, #4]
    ldr     r12, [sp, #48]
    str     r12, [sp, #8]

    mov     r4, r0              @ r4 = row ptr
    mov     r5, r1              @ r5 = remaining rows

.L_wh_row:
    mov     r0, r4              @ r0 = streaming VRAM write ptr (always 2B-aligned)
    mov     r6, #0              @ r6 = cur_x (0..240)
    mov     r7, #0              @ r7 = pending low byte when cur_x is odd
    ldr     r8, [sp, #0]        @ r8 = ray ptr
    ldr     r9, [sp, #4]        @ r9 = remaining rays
    cmp     r9, #0
    ldrne   r10, [r8, #8]       @ r10 = rays[0].c4_left
    ldreq   r10, [sp, #8]       @ fallback_c4
    ble     .L_wh_flush_end

.L_wh_ray:
    ldmia   r8, {r1, r2}        @ r1 = x_fp, r2 = slope_fp (single burst load!)
    mov     r3, r1, asr #16     @ rx = x_fp >> 16
    add     r1, r1, r2
    str     r1, [r8, #0]        @ x_fp += slope_fp

    cmp     r3, r6
    ble     .L_wh_next_ray

    @ ex = min(rx - 1, 239) -> span len = min(rx, 240) - cur_x
    cmp     r3, #240
    movgt   r3, #240
    subs    r1, r3, r6          @ r1 = pixel count (> 0)
    ble     .L_wh_next_ray

    @ Emit r1 pixels of color r10 streaming into [r0..] (ZERO VRAM reads!)
    tst     r6, #1
    beq     .L_wh_aligned_x
    @ Combine pending lo byte (r7) with new hi byte (r10) -> 1 strh!
    orr     r2, r7, r10, lsl #8
    strh    r2, [r0], #2
    subs    r1, r1, #1
    beq     .L_wh_emit_done

.L_wh_aligned_x:
    @ Now r0 is 2B-aligned and represents an EVEN x!
    @ Save trailing odd byte? If r1 is odd, keep r7 = r10 & 0xFF and decrement r1.
    tst     r1, #1
    andne   r7, r10, #0xFF
    subne   r1, r1, #1
    cmp     r1, #0
    beq     .L_wh_emit_done

    @ r1 is even byte count (>= 2)
    tst     r0, #2
    strhne  r10, [r0], #2
    subne   r1, r1, #2

    mov     r11, r10
    mov     r12, r10
    mov     lr, r10
    cmp     r1, #32
    blt     .L_wh_tail
.L_wh_32:
    stmia   r0!, {r10, r11, r12, lr}
    stmia   r0!, {r10, r11, r12, lr}
    sub     r1, r1, #32
    cmp     r1, #32
    bge     .L_wh_32
.L_wh_tail:
    tst     r1, #16
    stmiane r0!, {r10, r11, r12, lr}
    tst     r1, #8
    stmiane r0!, {r10, r11}
    tst     r1, #4
    strne   r10, [r0], #4
    tst     r1, #2
    strhne  r10, [r0], #2

.L_wh_emit_done:
    mov     r6, r3              @ cur_x = min(rx, 240)
    cmp     r6, #240
    bge     .L_wh_advance_rest

.L_wh_next_ray:
    ldr     r10, [r8, #12]      @ col4 = ray->c4_right
    add     r8, r8, #16
    subs    r9, r9, #1
    bgt     .L_wh_ray

.L_wh_flush_end:
    @ Fill remaining pixels [cur_x .. 239] with r10
    rsbs    r1, r6, #240
    ble     .L_wh_row_done
    tst     r6, #1
    beq     .L_wh_end_even
    orr     r2, r7, r10, lsl #8
    strh    r2, [r0], #2
    subs    r1, r1, #1
    beq     .L_wh_row_done
.L_wh_end_even:
    tst     r0, #2
    strhne  r10, [r0], #2
    subne   r1, r1, #2
    mov     r11, r10
    mov     r12, r10
    mov     lr, r10
    cmp     r1, #32
    blt     .L_wh_end_tail
.L_wh_end_32:
    stmia   r0!, {r10, r11, r12, lr}
    stmia   r0!, {r10, r11, r12, lr}
    sub     r1, r1, #32
    cmp     r1, #32
    bge     .L_wh_end_32
.L_wh_end_tail:
    tst     r1, #16
    stmiane r0!, {r10, r11, r12, lr}
    tst     r1, #8
    stmiane r0!, {r10, r11}
    tst     r1, #4
    strne   r10, [r0], #4
    tst     r1, #2
    strhne  r10, [r0], #2
    b       .L_wh_row_done

.L_wh_advance_rest:
    subs    r9, r9, #1
    ble     .L_wh_row_done
    add     r8, r8, #16
.L_wh_adv_l:
    ldr     r1, [r8, #0]
    ldr     r2, [r8, #4]
    add     r1, r1, r2
    str     r1, [r8, #0]
    add     r8, r8, #16
    subs    r9, r9, #1
    bgt     .L_wh_adv_l

.L_wh_row_done:
    add     r4, r4, #240
    subs    r5, r5, #1
    bgt     .L_wh_row
    add     sp, sp, #12
    ldmfd   sp!, {r4-r11, lr}
    bx      lr
    .size fill_wedge_half_arm, .-fill_wedge_half_arm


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
    cmp     r1, #128
    blt     .L_burst32_nopush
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

.L_burst32_nopush:
    mov     r2, r3
    mov     r12, r3
    cmp     r1, #32
    blt     .L_fs_tail
.L_fs_32:
    stmia   r0!, {r2, r3, r12}
    str     r3, [r0], #4
    stmia   r0!, {r2, r3, r12}
    str     r3, [r0], #4
    sub     r1, r1, #32
    cmp     r1, #32
    bge     .L_fs_32

.L_fs_tail:
    tst     r1, #16
    stmiane r0!, {r2, r3, r12}
    strne   r3, [r0], #4
    tst     r1, #8
    stmiane r0!, {r2, r3}
    tst     r1, #4
    strne   r3, [r0], #4
    tst     r1, #2
    strhne  r3, [r0]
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
@ void wait_cycles_arm(int loops)
@   Deterministic IWRAM delay loop (~4 cycles/iter regardless of GCC flags)
@ ============================================================================
    .align 2
    .global wait_cycles_arm
    .type wait_cycles_arm, %function
wait_cycles_arm:
    subs    r0, r0, #1
    bgt     wait_cycles_arm
    bx      lr
    .size wait_cycles_arm, .-wait_cycles_arm


@ ============================================================================
@ void copy_words_arm(u32 *dst, const u32 *src, int words)
@   8-word burst copy (falls back to 4-word/1-word tails safely)
@ ============================================================================
    .align 2
    .global copy_words_arm
    .type copy_words_arm, %function
copy_words_arm:
    cmp     r2, #8
    blt     .L_cw_4
    stmfd   sp!, {r4-r9}
.L_cw_8:
    ldmia   r1!, {r3, r4, r5, r6, r7, r8, r9, r12}
    stmia   r0!, {r3, r4, r5, r6, r7, r8, r9, r12}
    sub     r2, r2, #8
    cmp     r2, #8
    bge     .L_cw_8
    ldmfd   sp!, {r4-r9}
.L_cw_4:
    cmp     r2, #4
    blt     .L_cw_1
    stmfd   sp!, {r4-r5}
.L_cw_4l:
    ldmia   r1!, {r3, r4, r5, r12}
    stmia   r0!, {r3, r4, r5, r12}
    sub     r2, r2, #4
    cmp     r2, #4
    bge     .L_cw_4l
    ldmfd   sp!, {r4-r5}
.L_cw_1:
    cmp     r2, #1
    bxlt    lr
.L_cw_1l:
    ldr     r3, [r1], #4
    str     r3, [r0], #4
    subs    r2, r2, #1
    bgt     .L_cw_1l
    bx      lr
    .size copy_words_arm, .-copy_words_arm


@ ============================================================================
@ void copy_rev_words_arm(u32 *dst, const u32 *src_end, int words)
@   Burst-reads 4 words FORWARD per chunk (unlocks GBA ROM sequential prefetch!)
@   then byte-swaps and stores reversed into dst.
@ ============================================================================
    .align 2
    .global copy_rev_words_arm
    .type copy_rev_words_arm, %function
copy_rev_words_arm:
    cmp     r2, #4
    blt     .L_crw_tail
    stmfd   sp!, {r4-r9}
.L_crw_4:
    sub     r1, r1, #16
    ldmia   r1, {r6, r7, r8, r9}
    @ Swap word 3 (r9) -> r3
    eor     r12, r9, r9, ror #16
    bic     r12, r12, #0x00FF0000
    mov     r3, r9, ror #8
    eor     r3, r3, r12, lsr #8
    @ Swap word 2 (r8) -> r4
    eor     r12, r8, r8, ror #16
    bic     r12, r12, #0x00FF0000
    mov     r4, r8, ror #8
    eor     r4, r4, r12, lsr #8
    @ Swap word 1 (r7) -> r5
    eor     r12, r7, r7, ror #16
    bic     r12, r12, #0x00FF0000
    mov     r5, r7, ror #8
    eor     r5, r5, r12, lsr #8
    @ Swap word 0 (r6) -> r6
    eor     r12, r6, r6, ror #16
    bic     r12, r12, #0x00FF0000
    mov     r6, r6, ror #8
    eor     r6, r6, r12, lsr #8
    stmia   r0!, {r3, r4, r5, r6}
    sub     r2, r2, #4
    cmp     r2, #4
    bge     .L_crw_4
    ldmfd   sp!, {r4-r9}
.L_crw_tail:
    cmp     r2, #1
    bxlt    lr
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
@   SWAR 2-lanes-at-once ARM7TDMI volume scaler (0..256):
@   ~2.5x faster than per-byte scalar multiply, zero overflow!
@ ============================================================================
    .align 2
    .global scale_words_arm
    .type scale_words_arm, %function
scale_words_arm:
    cmp     r2, #0
    bxle    lr
    cmp     r3, #256
    bge     copy_words_arm
    cmp     r3, #0
    movle   r1, #0
    ble     fill_words_arm
    stmfd   sp!, {r4-r11}
    ldr     r10, .L_sw_mask       @ 0x00FF00FF
    ldr     r11, .L_sw_sign       @ 0x80808080
    rsb     r9, r3, #256
    mov     r9, r9, lsr #1        @ bias = 128 - (vol_q8 >> 1) (1..128)
    orr     r9, r9, r9, lsl #16   @ bias2 in lanes 0 & 2
    cmp     r2, #2
    blt     .L_sw_1
.L_sw_2:
    ldmia   r1!, {r4, r7}
    eor     r4, r4, r11
    and     r5, r4, r10
    and     r6, r10, r4, lsr #8
    mul     r8, r5, r3            @ Rd != Rm; Rs = vol_q8 (0..255 -> 1-cy early term!)
    mul     r12, r6, r3
    and     r5, r10, r8, lsr #8
    and     r6, r10, r12, lsr #8
    add     r5, r5, r9
    add     r6, r6, r9
    orr     r4, r5, r6, lsl #8
    eor     r4, r4, r11

    eor     r7, r7, r11
    and     r5, r7, r10
    and     r6, r10, r7, lsr #8
    mul     r8, r5, r3
    mul     r12, r6, r3
    and     r5, r10, r8, lsr #8
    and     r6, r10, r12, lsr #8
    add     r5, r5, r9
    add     r6, r6, r9
    orr     r7, r5, r6, lsl #8
    eor     r7, r7, r11

    stmia   r0!, {r4, r7}
    sub     r2, r2, #2
    cmp     r2, #2
    bge     .L_sw_2
.L_sw_1:
    cmp     r2, #0
    beq     .L_sw_done
    ldr     r4, [r1], #4
    eor     r4, r4, r11
    and     r5, r4, r10
    and     r6, r10, r4, lsr #8
    mul     r8, r5, r3
    mul     r12, r6, r3
    and     r5, r10, r8, lsr #8
    and     r6, r10, r12, lsr #8
    add     r5, r5, r9
    add     r6, r6, r9
    orr     r4, r5, r6, lsl #8
    eor     r4, r4, r11
    str     r4, [r0], #4
.L_sw_done:
    ldmfd   sp!, {r4-r11}
    bx      lr
.L_sw_mask: .word 0x00FF00FF
.L_sw_sign: .word 0x80808080
    .size scale_words_arm, .-scale_words_arm


@ ============================================================================
@ void mix_sfx2_arm(u32 *dst, const u32 *s0, const u32 *s1, int words)
@   SWAR 4-sample-at-a-time saturating s8 mixer with zero-clip fast path!
@ ============================================================================
    .align 2
    .global mix_sfx2_arm
    .type mix_sfx2_arm, %function
mix_sfx2_arm:
    cmp     r3, #0
    bxle    lr
    stmfd   sp!, {r4-r11, lr}
    ldr     r10, .L_m2_mask       @ 0x00FF00FF
    ldr     r11, .L_m2_sign       @ 0x80808080
    ldr     r9,  .L_m2_bias       @ 0x00800080
    ldr     r8,  .L_m2_bit8       @ 0x01000100
    add     r12, r8, r8, lsl #1   @ 0x03000300 (overflow+inrange mask)
.L_m2_loop:
    ldr     r4, [r1], #4
    ldr     r5, [r2], #4
    eor     r4, r4, r11
    eor     r5, r5, r11

    @ Compute even & odd sums in [128..638]
    and     r6, r4, r10
    and     r7, r5, r10
    add     r6, r6, r7
    add     r6, r6, r9            @ r6 = p_even
    and     r4, r10, r4, lsr #8
    and     r5, r10, r5, lsr #8
    add     r4, r4, r5
    add     r4, r4, r9            @ r4 = p_odd

    @ Check all 4 lanes in [256..511] simultaneously (taken 99%+ of the time!)
    eor     r5, r6, r8
    eor     r7, r4, r8
    orr     r5, r5, r7
    tst     r5, r12
    bne     .L_m2_clamp

.L_m2_store:
    and     r6, r6, r10
    and     r4, r4, r10
    orr     r6, r6, r4, lsl #8
    eor     r6, r6, r11
    str     r6, [r0], #4
    subs    r3, r3, #1
    bgt     .L_m2_loop
    ldmfd   sp!, {r4-r11, lr}
    bx      lr

.L_m2_clamp:
    @ Saturate p_even (r6) to [0..255] per 16-bit lane
    orr     r7, r6, r6, lsr #1
    and     r7, r7, r8
    sub     r7, r7, r7, lsr #8
    and     lr, r8, r6, lsr #1
    sub     lr, lr, lr, lsr #8
    and     r6, r6, r7
    orr     r6, r6, lr
    @ Saturate p_odd (r4) to [0..255] per 16-bit lane
    orr     r7, r4, r4, lsr #1
    and     r7, r7, r8
    sub     r7, r7, r7, lsr #8
    and     lr, r8, r4, lsr #1
    sub     lr, lr, lr, lsr #8
    and     r4, r4, r7
    orr     r4, r4, lr
    b       .L_m2_store
.L_m2_mask: .word 0x00FF00FF
.L_m2_sign: .word 0x80808080
.L_m2_bias: .word 0x00800080
.L_m2_bit8: .word 0x01000100
    .size mix_sfx2_arm, .-mix_sfx2_arm


@ ============================================================================
@ void mix_sfx2_vol_arm(u32 *dst, const u32 *s0, const u32 *s1, int words, int vol_q8)
@   Scales each SFX voice in SWAR before saturating mix (prevents pre-scale clip!)
@ ============================================================================
    .align 2
    .global mix_sfx2_vol_arm
    .type mix_sfx2_vol_arm, %function
mix_sfx2_vol_arm:
    ldr     r12, [sp]
    cmp     r3, #0
    bxle    lr
    cmp     r12, #256
    bge     mix_sfx2_arm
    cmp     r12, #0
    movle   r1, #0
    movle   r2, r3
    ble     fill_words_arm
    stmfd   sp!, {r4-r11, lr}
    @ Reuse r12 as vol_q8 (safe until inner clamp; keep vol_q8 on stack or in sp slot)
    sub     sp, sp, #4
    str     r12, [sp]             @ [sp] = vol_q8
    ldr     r10, .L_mv_mask       @ 0x00FF00FF
    ldr     r11, .L_mv_sign       @ 0x80808080
    rsb     r8, r12, #256
    mov     r8, r8, lsr #1
    orr     r8, r8, r8, lsl #16   @ r8 = bias2 for scale
    ldr     r9,  .L_mv_bias       @ 0x00800080
.L_m2v_loop:
    ldr     lr, [sp]              @ lr = vol_q8
    ldr     r4, [r1], #4
    ldr     r5, [r2], #4
    eor     r4, r4, r11
    eor     r5, r5, r11

    @ Scale s0 (r4 -> r4) (Rd != Rm; Rs = lr = vol_q8 -> 1-cy early term!)
    and     r6, r4, r10
    and     r7, r10, r4, lsr #8
    mul     r12, r6, lr
    mul     r4, r7, lr
    and     r6, r10, r12, lsr #8
    and     r7, r10, r4, lsr #8
    add     r6, r6, r8
    add     r7, r7, r8
    orr     r4, r6, r7, lsl #8

    @ Scale s1 (r5 -> r5)
    and     r6, r5, r10
    and     r7, r10, r5, lsr #8
    mul     r12, r6, lr
    mul     r5, r7, lr
    and     r6, r10, r12, lsr #8
    and     r7, r10, r5, lsr #8
    add     r6, r6, r8
    add     r7, r7, r8
    orr     r5, r6, r7, lsl #8

    @ Saturating mix (both r4, r5 are already unsigned-biased!)
    mov     lr, #0x01000000
    orr     lr, lr, #0x00000100   @ lr = 0x01000100

    @ Even lanes
    and     r6, r4, r10
    and     r7, r5, r10
    add     r6, r6, r7
    add     r6, r6, r9
    orr     r7, r6, r6, lsr #1
    and     r7, r7, lr
    sub     r7, r7, r7, lsr #8
    and     r12, lr, r6, lsr #1
    sub     r12, r12, r12, lsr #8
    and     r6, r6, r7
    orr     r6, r6, r12
    and     r6, r6, r10

    @ Odd lanes
    and     r4, r10, r4, lsr #8   @ r4 = s0_odd
    and     r5, r10, r5, lsr #8   @ r5 = s1_odd
    add     r4, r4, r5
    add     r4, r4, r9
    orr     r5, r4, r4, lsr #1
    and     r5, r5, lr
    sub     r5, r5, r5, lsr #8
    and     r12, lr, r4, lsr #1
    sub     r12, r12, r12, lsr #8
    and     r4, r4, r5
    orr     r4, r4, r12
    and     r4, r4, r10

    orr     r6, r6, r4, lsl #8
    eor     r6, r6, r11
    str     r6, [r0], #4
    subs    r3, r3, #1
    bgt     .L_m2v_loop
    add     sp, sp, #4
    ldmfd   sp!, {r4-r11, lr}
    bx      lr
.L_mv_mask: .word 0x00FF00FF
.L_mv_sign: .word 0x80808080
.L_mv_bias: .word 0x00800080
    .size mix_sfx2_vol_arm, .-mix_sfx2_vol_arm
