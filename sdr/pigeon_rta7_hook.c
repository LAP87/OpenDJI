/*
 * pigeon_rta7_hook.c — Read-only v2 RTA7 (Cortex-A7 ARM32) mailbox hook with
 * VBAR Data Abort guard for DJI Goggles 2 (ZV900) Pigeon `cp_RTOS.bin`.
 *
 * Installed strictly in volatile RAM (`cp_analog_plain.img`, zero flash writes)
 * at 0x10230c00 (unused display test .text), hooked from 0x100786ac
 * (`bl 0x100747fc` -> `bl 0x10230c00`).
 *
 * Shared non-secure DDR mailbox at 0x0F800000 (RW from Pigeon AP0 Linux):
 *   mb[0]:  tick counter
 *   mb[1]:  magic 0x50494732 ("PIG2")
 *   mb[2]:  cmd (0=idle, 1=PEEK32, 2=CAP_184K, 3=BURST, 4=STREAM_15M36,
 *                5=SET_NF, 6=STREAM_7M68, 7=MMU_INFO, 8=PIN_GAIN)
 *   mb[3]:  src addr (or NF u16 for SET_NF / gain u16 for PIN_GAIN)
 *   mb[4]:  count / halves limit / table mask / PIN_GAIN mode (1=on, 0=off, 2=once)
 *   mb[5]:  completed count or fault count
 *   mb[6]:  total wait loop iterations
 *   mb[7]:  timeouts
 *   mb[8]:  live ring write seq (consumed by pigeon_iq_tx)
 *   mb[9]:  last CMD_SET_NF value written / TTBR1 for MMU_INFO
 *   mb[10]: active IQ16->IQ8 right-shift tier (0/2/4/6/8)
 *   mb[11]: last sampled peak |IQ16|
 *   mb[12]: halves where wait==0 (ring overrun/missed DMA half indicator) /
 *           CPACR for MMU_INFO
 *   mb[13..15]: MMU_INFO / PIN_GAIN results
 *   mb[16..17]: PIN_GAIN state magic (PINO/PIN1) + gain value; kept in the
 *               mailbox because the hook image has no writable .data/.bss
 *   mb[20..24]: persistent STREAM state: magic 0x53545231 ("STR1"), saved
 *               half0/half1 tail markers (AP writes mb[20]=0 before arming)
 *   mb[25]:     STREAM halves-per-loop budget (0 = whole mb[4] in one call)
 *   0x0F801000..0x0F804FFF: PEEK32 output buffer
 */

typedef unsigned int u32;

#define MB_BASE      0x0F800000U
#define MB_OUT_BASE  0x0F801000U
#define RING_BASE    0x0F000000U
#define RING_SLOTS   128U        /* 128 * 46,080 B = 5,898,240 B (192 ms @ 15.36 MSPS IQ8) */
#define HALF_WORDS   23040U      /* 0x16800 = 92,160 B IQ16 = 46,080 B IQ8 = 1.5 ms @ 15.36 MSPS */
#define HALF_IQ8_B   46080U
#define HALF_IQ8_7M  23040U      /* 11,520 samples * 2 B IQ8 = 1.5 ms @ 7.68 MSPS */
#define MB_MAGIC     0x50494732U /* "PIG2" */
#define CMD_PEEK32      1U
#define CMD_CAP_184K    2U
#define CMD_BURST       3U       /* mb[3]=src, mb[4]=n_halves (<=64) -> RING_BASE */
#define CMD_STREAM      4U       /* bounded continuous 15.36 MSPS ring */
#define CMD_SET_NF      5U       /* mb[3]=nf_u16 (0x08ec..0x0adf): update RTOS + X164 tables */
#define CMD_STREAM_7M68 6U       /* bounded continuous 2x-decimated 7.68 MSPS ring */
#define CMD_MMU_INFO    7U       /* mb[3]=va -> mb[13]=TTBR0 mb[14]=TTBCR mb[15]=L1 desc mb[9]=TTBR1 */
#define CMD_PIN_GAIN    8U       /* mb[3]=gain u16, mb[4]=1 on / 0 off: pin RX context gain fields */
#define CMD_APPLY_CFG   9U       /* mb[3]=nf, mb[4]=bw, mb[18]=ant, mb[19]=gain: write puVar4 + send msg 0x1d */
#define MAX_STREAM_HALVES 600U
#define DEF_STREAM_HALVES 200U
#define NF_MIN_58G   0x08ECU
#define NF_MAX_58G   0x0ADFU
#define MAX_WORDS    4096U
#define CAP_WORDS    46080U      /* 0x2D000 = 184,320 B = full 3.0 ms RXDFE Chain 0 buffer */
#define FAULT_VAL    0xDEADFA01U

static inline void dcache_clean_inv_line(u32 addr) {
    __asm__ volatile("mcr p15, 0, %0, c7, c14, 1" :: "r"(addr & ~63U) : "memory");
}

static inline void dcache_inv_line(u32 addr) {
    __asm__ volatile("mcr p15, 0, %0, c7, c6, 1" :: "r"(addr & ~63U) : "memory");
}

static inline void dsb_sy(void) {
    __asm__ volatile("dsb sy" ::: "memory");
}

/* Invalidate CP D-cache lines covering a 92,160-byte RXDFE half before CPU
 * reads it, so DMA writes are not hidden behind stale cache lines. */
__attribute__((naked))
static void inv_dcache_half(u32 addr) {
    (void)addr;
    __asm__ volatile(
        "mov  r3, r0\n"
        "mov  r12, #1440\n"
        "1:\n"
        "mcr  p15, 0, r3, c7, c6, 1\n"
        "add  r3, r3, #64\n"
        "subs r12, r12, #1\n"
        "bne  1b\n"
        "dsb  sy\n"
        "bx   lr\n"
    );
}

__attribute__((naked))
static u32 safe_read32_asm(u32 addr, u32 *faulted) {
    __asm__ volatile(
        "push {r4-r6, lr}\n"
        "mov  r4, #0\n"
        "mrs  r5, cpsr\n"
        "cpsid iaf\n"
        "mrc  p15, 0, r6, c12, c0, 0\n"
        "adr  r2, 10f\n"
        "mcr  p15, 0, r2, c12, c0, 0\n"
        "isb\n"
        "dsb  sy\n"
        "mov  r3, r0\n"
        "ldr  r0, [r3]\n"
        "dsb  sy\n"
        "b    20f\n"
        "20:\n"
        "mcr  p15, 0, r6, c12, c0, 0\n"
        "isb\n"
        "msr  cpsr_c, r5\n"
        "str  r4, [r1]\n"
        "pop  {r4-r6, pc}\n"

        "dabt_trampoline:\n"
        "ldr  r0, =0xDEADFA01\n"
        "mov  r4, #1\n"
        "subs pc, lr, #4\n"

        ".balign 32\n"
        "10:\n"
        "b .\n" "b .\n" "b .\n" "b .\n"
        "b dabt_trampoline\n"
        "b .\n" "b .\n" "b .\n"
        ".ltorg\n"
    );
}

__attribute__((naked))
static void safe_write16_asm(u32 addr, u32 val, u32 *faulted) {
    (void)addr; (void)val; (void)faulted;
    __asm__ volatile(
        "push {r4-r7, lr}\n"
        "mov  r4, #0\n"
        "mrs  r5, cpsr\n"
        "cpsid iaf\n"
        "mrc  p15, 0, r6, c12, c0, 0\n"
        "mrc  p15, 0, r7, c3, c0, 0\n"
        "mvn  r3, #0\n"
        "mcr  p15, 0, r3, c3, c0, 0\n"
        "adr  r3, 30f\n"
        "mcr  p15, 0, r3, c12, c0, 0\n"
        "isb\n"
        "dsb  sy\n"
        "strh r1, [r0]\n"
        "dsb  sy\n"
        "mcr  p15, 0, r0, c7, c14, 1\n"
        "dsb  sy\n"
        "mcr  p15, 0, r6, c12, c0, 0\n"
        "mcr  p15, 0, r7, c3, c0, 0\n"
        "isb\n"
        "msr  cpsr_c, r5\n"
        "str  r4, [r2]\n"
        "pop  {r4-r7, pc}\n"

        "dabt_w_trampoline:\n"
        "mov  r4, #1\n"
        "subs pc, lr, #4\n"

        ".balign 32\n"
        "30:\n"
        "b .\n" "b .\n" "b .\n" "b .\n"
        "b dabt_w_trampoline\n"
        "b .\n" "b .\n" "b .\n"
    );
}

/* The ring stores are coherent without a dcache clean on this build (bench:
 * removing the 720/360 DCCIMVAC loop cut the half copy from ~4.2 ms to
 * ~3.5 ms and the decoded canvas still advances).  Keep the loop behind
 * ODJI_HOOK_KEEP_CLEAN only if a future mapping turns out write-back. */
#ifdef ODJI_HOOK_KEEP_CLEAN
#define CLEAN_HALF_ASM \
        "mov  r2, #720\n" \
        "2:\n" \
        "sub  r1, r1, #64\n" \
        "mcr  p15, 0, r1, c7, c14, 1\n" \
        "subs r2, r2, #1\n" \
        "bne  2b\n"
#define CLEAN_HALF_7M_ASM \
        "mov  r2, #360\n" \
        "2:\n" \
        "sub  r1, r1, #64\n" \
        "mcr  p15, 0, r1, c7, c14, 1\n" \
        "subs r2, r2, #1\n" \
        "bne  2b\n"
#else
#define CLEAN_HALF_ASM ""
#define CLEAN_HALF_7M_ASM ""
#endif

/* NEON copy: vldmia 64 B (16 IQ16 samples) into q0-q3, shift each 16-bit lane
 * right by SH using vshl.u16 with negative shift in q6 (logical right shift,
 * identical to vshr.u16 / ubfx #SH,#8), vmovn.u16 narrows to 8 bytes per q,
 * then vstmia stores 32 B.  CPACR=0x00F00000 (cp10/cp11 full access) is already
 * set by the CP firmware; d0-d13 (including q6) are saved/restored around the
 * loop so no CP register state is clobbered. */
__attribute__((naked))
static void copy_half_iq8_sh(u32 src_addr, u32 dst_addr, int neg_sh) {
    (void)src_addr; (void)dst_addr; (void)neg_sh;
    __asm__ volatile(
        ".fpu neon\n"
        "push {lr}\n"
        "vpush {d0-d13}\n"
        "vdup.16 q6, r2\n"
        "mov  r2, #1440\n"
        "1:\n"
        "vldmia r0!, {d0-d7}\n"
        "vshl.u16 q0, q0, q6\n"
        "vshl.u16 q1, q1, q6\n"
        "vshl.u16 q2, q2, q6\n"
        "vshl.u16 q3, q3, q6\n"
        "vmovn.u16 d8, q0\n"
        "vmovn.u16 d9, q1\n"
        "vmovn.u16 d10, q2\n"
        "vmovn.u16 d11, q3\n"
        "vstmia r1!, {d8-d11}\n"
        "subs r2, r2, #1\n"
        "bne  1b\n"
        CLEAN_HALF_ASM
        "vpop {d0-d13}\n"
        "pop  {pc}\n"
    );
}

/* 2x decimated 7.68 MSPS copy: 2x-unrolled 64 B AXI reads -> 32 B DDR stores.
 * 720 iterations * 128 B in = 92,160 B -> 720 * 32 B out = 23,040 B.
 * vuzp.32 selects the even 32-bit complex IQ16 samples into q0 and q2. */
__attribute__((naked))
static void copy_half_iq8_7m_sh(u32 src_addr, u32 dst_addr, int neg_sh) {
    (void)src_addr; (void)dst_addr; (void)neg_sh;
    __asm__ volatile(
        ".fpu neon\n"
        "push {lr}\n"
        "vpush {d0-d13}\n"
        "vdup.16 q6, r2\n"
        "mov  r2, #720\n"
        "1:\n"
        "vldmia r0!, {d0-d7}\n"
        "vuzp.32 q0, q1\n"
        "vuzp.32 q2, q3\n"
        "vshl.u16 q0, q0, q6\n"
        "vshl.u16 q2, q2, q6\n"
        "vmovn.u16 d8, q0\n"
        "vmovn.u16 d9, q2\n"
        "vldmia r0!, {d0-d7}\n"
        "vuzp.32 q0, q1\n"
        "vuzp.32 q2, q3\n"
        "vshl.u16 q0, q0, q6\n"
        "vshl.u16 q2, q2, q6\n"
        "vmovn.u16 d10, q0\n"
        "vmovn.u16 d11, q2\n"
        "vstmia r1!, {d8-d11}\n"
        "subs r2, r2, #1\n"
        "bne  1b\n"
        CLEAN_HALF_7M_ASM
        "vpop {d0-d13}\n"
        "pop  {pc}\n"
    );
}

/* Pin state lives in reserved mailbox words (mb[16]/mb[17]) because the hook
 * image has no writable .bss/.data: CP maps the hook code region read-only, and
 * an uninitialised .bss previously aliased unrelated cp_RTOS code bytes. */
#define MB_PIN_STATE 16U
#define MB_PIN_VALUE 17U
#define PIN_MAGIC_OFF 0x50494E4FU /* "PINO" */
#define PIN_MAGIC_ON  0x50494E31U /* "PIN1" */

static u32 pin_gain_apply(u32 val) {
    u32 f = 0U;
    u32 ctx = safe_read32_asm(0x101D6A74U, &f);
    if (ctx == 0U || (f & 0x80000000U)) return 0U;
    /* RX config context: FUN_101d7b98() = ctx + 0x20F1C.  The AMT parser
     * and reset path write the two manual-gain u16 fields at puVar4[6]/[7]
     * (byte offsets 0x0C/0x0E), not 0x10/0x12 (which are frequency/band). */
    u32 base = ctx + 0x20F1CU;
    safe_write16_asm(base + 0x0CU, val, &f);
    safe_write16_asm(base + 0x0EU, val, &f);
    return f ? 0U : 1U;
}

static int pick_iq_shift_tier(const volatile u32 *s, u32 *peak_out) {
    u32 peak = 0U;
    for (u32 i = 0U; i < 16U; i++) {
        u32 w = s[i * 1400U];
        int vi = (short)(w & 0xFFFFU);
        int vq = (short)(w >> 16);
        u32 ai = (u32)(vi < 0 ? -vi : vi);
        u32 aq = (u32)(vq < 0 ? -vq : vq);
        if (ai > peak) peak = ai;
        if (aq > peak) peak = aq;
    }
    *peak_out = peak;
    /* Signed normalization: weak gain states need left shifts so the IQ8
     * stream keeps ~6-7 bits of resolution instead of quantizing to 2-4 bits.
     * Positive returns are right shifts, negative returns are left shifts; the
     * NEON copy consumes -(shift) in vshl.u16. */
    if (peak <= 7U) return -4;
    if (peak <= 15U) return -3;
    if (peak <= 31U) return -2;
    if (peak <= 63U) return -1;
    if (peak <= 127U) return 0;
    if (peak <= 254U) return 1;
    if (peak <= 508U) return 2;
    if (peak <= 1016U) return 3;
    if (peak <= 2032U) return 4;
    if (peak <= 4064U) return 5;
    return 6;
}

typedef struct {
    u32 base;
    u32 count;
} nf_span_t;

static const nf_span_t g_rtos_nf_spans[] = {
    {0x102DEBF6U,  8U}, {0x102DEC0AU,  2U}, {0x102DEC12U, 12U}, {0x102DEC2CU,  2U},
    {0x102DEC34U,  6U}, {0x102DEDD4U,  4U}, {0x102DEDDEU,  4U}, {0x102DEE3AU, 14U},
    {0x102DEE70U,  7U}, {0x102DEF4CU,  6U}, {0x102DEF5AU, 11U}, {0x10395AD4U,  3U},
    {0x10395B0CU,  6U}, {0x10395F4EU,  4U},
};

static const nf_span_t g_x164_nf_spans[] = {
    {0x128E292CU,  4U}, {0x128ECAB8U, 12U}, {0x128ECBE4U,  4U}, {0x128ECC3CU,  4U},
    {0x128ECC46U,  4U}, {0x128ECDC4U, 11U}, {0x128EF7C8U,  4U},
};

static u32 write_nf_spans(const nf_span_t *spans, u32 n_spans, unsigned short nf) {
    u32 faults = 0U;
    for (u32 i = 0; i < n_spans; i++) {
        u32 addr = spans[i].base;
        u32 cnt  = spans[i].count;
        for (u32 k = 0; k < cnt; k++) {
            u32 f = 0U;
            safe_write16_asm(addr + k * 2U, (u32)nf, &f);
            faults += f;
        }
    }
    return faults;
}

void rta7_hook_body(void) {
    ((void (*)(void))0x100747fcU)();

    volatile u32 *mb = (volatile u32 *)MB_BASE;
    dcache_inv_line(MB_BASE);
    dsb_sy();

    mb[0] = mb[0] + 1U;
    mb[1] = MB_MAGIC;

    u32 cmd = mb[2];
    if (cmd == CMD_PEEK32) {
        u32 src = mb[3] & ~3U;
        u32 cnt = mb[4];
        if (cnt > MAX_WORDS) cnt = MAX_WORDS;
        volatile u32 *dst = (volatile u32 *)MB_OUT_BASE;
        u32 faults = 0U;
        for (u32 i = 0; i < cnt; i++) {
            u32 f = 0U;
            dst[i] = safe_read32_asm(src + i * 4U, &f);
            faults += f;
        }
        for (u32 off = 0; off < cnt * 4U; off += 64U) {
            dcache_clean_inv_line(MB_OUT_BASE + off);
        }
        mb[5] = faults;
        mb[2] = 0U;
    } else if (cmd == CMD_CAP_184K) {
        u32 src = mb[3] & ~3U;
        volatile u32 *s = (volatile u32 *)src;
        volatile u32 *d = (volatile u32 *)MB_OUT_BASE;
        for (u32 i = 0; i < CAP_WORDS; i++) {
            d[i] = s[i];
        }
        for (u32 off = 0; off < CAP_WORDS * 4U; off += 64U) {
            dcache_clean_inv_line(MB_OUT_BASE + off);
        }
        mb[5] = 0U;
        mb[2] = 0U;
    } else if (cmd == CMD_BURST || cmd == CMD_STREAM || cmd == CMD_STREAM_7M68) {
        u32 is_7m68 = (cmd == CMD_STREAM_7M68);
        u32 is_stream = (cmd == CMD_STREAM || is_7m68);
        u32 src = mb[3] & ~3U;
        u32 limit = mb[4];
        if (!is_stream) {
            if (limit > RING_SLOTS) limit = RING_SLOTS;
        } else {
            if (limit == 0U) limit = DEF_STREAM_HALVES;
            if (limit > MAX_STREAM_HALVES) limit = MAX_STREAM_HALVES;
        }

        const volatile u32 *s = (const volatile u32 *)src;
        u32 h0_a, h0_b, h1_a, h1_b;
        u32 seq, total_wait, timeouts, zero_wait;
        if (is_stream && mb[20] == 0x53545231U) {
            /* Resume a long stream across RTA7 message-loop iterations. */
            h0_a = mb[21]; h0_b = mb[22];
            h1_a = mb[23]; h1_b = mb[24];
            seq = mb[8];
            total_wait = mb[6];
            timeouts = mb[7];
            zero_wait = mb[12];
        } else {
            h0_a = s[HALF_WORDS - 2U]; h0_b = s[HALF_WORDS - 1U];
            h1_a = s[CAP_WORDS - 2U];  h1_b = s[CAP_WORDS - 1U];
            seq = 0U; total_wait = 0U; timeouts = 0U; zero_wait = 0U;
            if (is_stream) mb[20] = 0x53545231U;
        }
        /* mb[25] caps the halves copied per RTA7 loop iteration, so short
         * chunks keep serving channel-27 messages instead of starving them
         * for seconds (0 = copy the whole limit in this call, old behaviour). */
        u32 budget = is_stream ? mb[25] : 0U;
        if (budget == 0U || budget > limit - seq) budget = limit - seq;
        u32 force_sh = (mb[27] == 0x53484654U && mb[26] <= 8U) ? mb[26] : 0xFFFFFFFFU;
        u32 stride = is_7m68 ? HALF_IQ8_7M : HALF_IQ8_B;

        for (u32 n = 0; n < budget; n++) {
            u32 half = n & 1U;
            u32 w = 0U;
            /* SEARCH mode ping-pongs both DMA halves; AMT continuous RX
             * updates only one of them and leaves the other static.  Take
             * whichever half advanced instead of waiting on a fixed
             * alternation: a static half would spin past the CP watchdog and
             * reset Pigeon the moment the stream starts in AMT. */
            for (;;) {
                if (s[HALF_WORDS - 2U] != h0_a || s[HALF_WORDS - 1U] != h0_b) {
                    half = 0U;
                    h0_a = s[HALF_WORDS - 2U]; h0_b = s[HALF_WORDS - 1U];
                    break;
                }
                if (s[CAP_WORDS - 2U] != h1_a || s[CAP_WORDS - 1U] != h1_b) {
                    half = 1U;
                    h1_a = s[CAP_WORDS - 2U]; h1_b = s[CAP_WORDS - 1U];
                    break;
                }
                if (++w >= 600000U) break;
            }
            if (w == 0U) zero_wait++;
            if (w >= 600000U) {
                timeouts++;
                if (timeouts >= 4U) break;
            }
            total_wait += w;
            u32 slot = seq & (RING_SLOTS - 1U);
            u32 dst = RING_BASE + slot * stride;
            u32 half_addr = src + (half ? (HALF_WORDS * 4U) : 0U);
            inv_dcache_half(half_addr);
            u32 peak = 0U;
            int sh = (force_sh != 0xFFFFFFFFU)
                         ? (int)force_sh
                         : pick_iq_shift_tier((const volatile u32 *)half_addr, &peak);
            mb[10] = (u32)sh;
            mb[11] = peak;
            if (is_7m68) {
                copy_half_iq8_7m_sh(half_addr, dst, -sh);
            } else {
                copy_half_iq8_sh(half_addr, dst, -sh);
            }
            seq++;
            mb[8] = seq;
            mb[5] = seq;
            mb[6] = total_wait;
            mb[7] = timeouts;
            mb[12] = zero_wait;
            dcache_clean_inv_line(MB_BASE);
            dsb_sy();

            if (is_stream) {
                dcache_inv_line(MB_BASE);
                dsb_sy();
                if (mb[2] != cmd) break;
            }
        }
        mb[5] = seq;
        mb[6] = total_wait;
        mb[7] = timeouts;
        mb[12] = zero_wait;
        if (is_stream) {
            if (seq >= limit || timeouts >= 4U || mb[2] != cmd) {
                mb[2] = 0U;
                mb[20] = 0U;
            } else {
                mb[20] = 0x53545231U;
                mb[21] = h0_a; mb[22] = h0_b;
                mb[23] = h1_a; mb[24] = h1_b;
            }
        } else {
            mb[2] = 0U;
        }
    } else if (cmd == CMD_MMU_INFO) {
        u32 ttbr0, ttbr1, ttbcr, mask;
        __asm__ volatile("mrc p15, 0, %0, c2, c0, 0" : "=r"(ttbr0));
        __asm__ volatile("mrc p15, 0, %0, c2, c0, 1" : "=r"(ttbr1));
        __asm__ volatile("mrc p15, 0, %0, c2, c0, 2" : "=r"(ttbcr));
        u32 n = ttbcr & 7U;
        u32 va = mb[3];
        u32 table = ttbr0;
        mask = 0x3FFFU;
        if (n != 0U) {
            if ((va >> (32U - n)) == 0U) {
                table = ttbr0;
                mask = ~((1U << (14U - n)) - 1U);
            } else {
                table = ttbr1;
                mask = 0x3FFFU;
            }
        }
        u32 f = 0U;
        u32 l1 = safe_read32_asm((table & mask) + ((va >> 20) << 2), &f);
        u32 cpacr;
        __asm__ volatile("mrc p15, 0, %0, c1, c0, 2" : "=r"(cpacr));
        mb[13] = ttbr0;
        mb[14] = ttbcr;
        mb[15] = l1 | (f ? 0x80000000U : 0U);
        mb[9] = ttbr1;
        mb[12] = cpacr;
        mb[2] = 0U;
    } else if (cmd == CMD_PIN_GAIN) {
        u32 val = mb[3] & 0xFFFFU;
        u32 mode = mb[4];
        mb[MB_PIN_VALUE] = val;
        if (mode == 2U) {
            mb[MB_PIN_STATE] = PIN_MAGIC_OFF;
            mb[13] = pin_gain_apply(val);
        } else {
            mb[MB_PIN_STATE] = mode ? PIN_MAGIC_ON : PIN_MAGIC_OFF;
            mb[13] = mode ? 1U : 0U;
        }
        mb[14] = val;
        mb[2] = 0U;
    } else if (cmd == CMD_APPLY_CFG) {
        u32 f = 0U;
        u32 ctx = safe_read32_asm(0x101D6A74U, &f);
        mb[13] = 0U;
        if (ctx != 0U && !(f & 0x80000000U)) {
            u32 base = ctx + 0x20F1CU;
            u32 cfg0 = safe_read32_asm(base, &f);
            /* Only update an already-configured AMT RX context (field 0 == 1
             * from the CP 0x12 parser); in SEARCH all fields are 0x7fff and a
             * bare msg 0x1d send corrupts the state machine. */
            if (!(f & 0x80000000U) && (cfg0 & 0xFFFFU) == 1U &&
                mb[3] >= 0x0824U && mb[3] <= 0x0AB2U &&
                mb[4] >= 3U && mb[4] <= 5U &&
                mb[18] >= 1U && mb[18] <= 3U) {
                safe_write16_asm(base + 0x00U, 1U, &f);
                safe_write16_asm(base + 0x06U, 0x7FFFU, &f);
                safe_write16_asm(base + 0x0CU, mb[19] & 0xFFFFU, &f);
                safe_write16_asm(base + 0x0EU, mb[19] & 0xFFFFU, &f);
                safe_write16_asm(base + 0x10U, mb[3] & 0xFFFFU, &f);
                safe_write16_asm(base + 0x12U, mb[4] & 0xFFFFU, &f);
                safe_write16_asm(base + 0x14U, mb[18] & 0xFFFFU, &f);
                safe_write16_asm(base + 0x2EU, 0U, &f);
                if (!f) {
                    ((void (*)(u32))0x1019C2F8U)(base);
                    mb[13] = 1U;
                }
            }
        }
        mb[2] = 0U;
    } else if (cmd == CMD_SET_NF) {
        u32 nf = mb[3];
        u32 mask = mb[4];
        if (mask == 0U) mask = 3U;
        if (nf >= NF_MIN_58G && nf <= NF_MAX_58G) {
            u32 faults = 0U;
            if (mask & 1U) {
                faults += write_nf_spans(g_rtos_nf_spans,
                                         sizeof(g_rtos_nf_spans) / sizeof(g_rtos_nf_spans[0]),
                                         (unsigned short)nf);
            }
            if (mask & 2U) {
                faults += write_nf_spans(g_x164_nf_spans,
                                         sizeof(g_x164_nf_spans) / sizeof(g_x164_nf_spans[0]),
                                         (unsigned short)nf);
            }
            if (faults == 0U) mb[9] = nf;
            mb[5] = faults;
        } else {
            mb[5] = 0xFFFFFFFFU;
        }
        mb[2] = 0U;
    }

    if (mb[MB_PIN_STATE] == PIN_MAGIC_ON) {
        pin_gain_apply(mb[MB_PIN_VALUE] & 0xFFFFU);
    } else if (mb[MB_PIN_STATE] != PIN_MAGIC_OFF) {
        mb[MB_PIN_STATE] = PIN_MAGIC_OFF;
    }

    dcache_clean_inv_line(MB_BASE);
    dsb_sy();
}

__attribute__((naked, section(".text.entry")))
void rta7_hook_entry(void) {
    __asm__ volatile(
        "push {r0-r7, r12, lr}\n"
        "bl rta7_hook_body\n"
        "pop  {r0-r7, r12, lr}\n"
        "ldr  pc, 1f\n"
        "1: .word 0x100747fc\n"
    );
}
