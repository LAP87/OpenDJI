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
 *                5=SET_NF, 6=STREAM_7M68, 7=MMU_INFO, 8=PIN_GAIN,
 *                16=DBG_WRITE, 17=X164_BATCH)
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
 *   mb[13]: STREAM zero-wait on the first half of a call / bench result low
 *   mb[14]: STREAM zero-wait on an inner half / bench result high
 *   mb[15]: MMU_INFO / PIN_GAIN result
 *   mb[16..17]: PIN_GAIN state magic (PINO/PIN1) + gain value; kept in the
 *               mailbox because the hook image has no writable .data/.bss
 *   mb[20..22]: persistent STREAM state: magic 0x53545231 ("STR1"), saved
 *               half0/half1 head words (AP writes mb[20]=0 before arming)
 *   mb[23]:     STREAM torn halves dropped after copy verification
 *   mb[24]:     STREAM resync edges (both DMA heads changed at once)
 *   mb[25]:     STREAM halves-per-loop budget (0 = whole mb[4] in one call)
 *   mb[28]:     hook calls identified as AP wake frames (credit return count)
 *   mb[29]:     other hook calls
 *   mb[30]:     wake-frame calls whose first half had wait==0
 *   mb[31]:     other calls whose first half had wait==0
 *   0x0F801000..0x0F804FFF: PEEK32 output buffer
 */

typedef unsigned int u32;
typedef unsigned short u16;
typedef unsigned char u8;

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
#define CMD_PEEK_FAST   10U      /* mb[3]=src, mb[4]=words (<=4096) -> MB_OUT_BASE (bench) */
#define CMD_SAMPLE_PEAK 11U      /* sample RXDFE buffer peak without streaming (bench) */
#define CMD_POKE32      12U      /* mb[3]=addr, mb[4]=value: guarded 32-bit write (bench) */
#define CMD_SNAP        13U      /* mb[3]=src, mb[4]=len bytes -> RING_BASE scratch (bench) */
#define CMD_CALL        14U      /* mb[3]=fn, mb[4]=a0, mb[18]=a1, mb[19]=a2 -> mb[13]=ret */
#define CMD_WATCH       15U      /* set CP watch=1 and send type96 action3 on current freq */
#define CMD_DBG_WRITE   16U      /* mb[3]=addr, mb[4]=val, mb[18]=source, mb[19]=type: send type26 */
#define CMD_X164_BATCH  17U      /* mb[3]=n; MB_OUT_BASE[0..2n) = addr,val pairs: n type26 writes */
#define MAX_STREAM_HALVES 0x7FFFFFFFU /* bounded only by u32 seq; each call stays capped by mb[25] budget */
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

__attribute__((naked))
static void safe_write32_asm(u32 addr, u32 val, u32 *faulted) {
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
        "str  r1, [r0]\n"
        "dsb  sy\n"
        "mcr  p15, 0, r0, c7, c14, 1\n"
        "dsb  sy\n"
        "mcr  p15, 0, r6, c12, c0, 0\n"
        "mcr  p15, 0, r7, c3, c0, 0\n"
        "isb\n"
        "msr  cpsr_c, r5\n"
        "str  r4, [r2]\n"
        "pop  {r4-r7, pc}\n"

        "dabt_w32_trampoline:\n"
        "mov  r4, #1\n"
        "subs pc, lr, #4\n"

        ".balign 32\n"
        "30:\n"
        "b .\n" "b .\n" "b .\n" "b .\n"
        "b dabt_w32_trampoline\n"
        "b .\n" "b .\n" "b .\n"
        ".ltorg\n"
    );
}

/* Bench-only fast block copy: caller guarantees the source range is mapped
 * (use safe_read32_asm on the first/last word first).  Copies count 32-bit
 * words from src to dst; count must be > 0. */
__attribute__((naked))
static void fast_copy32_asm(u32 src, u32 dst, u32 count) {
    __asm__ volatile(
        "1:\n"
        "ldr r3, [r0], #4\n"
        "str r3, [r1], #4\n"
        "subs r2, r2, #1\n"
        "bne 1b\n"
        "bx lr\n"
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
 * right by SH using vqshl.s16 with negative shift in q6 (logical right shift,
 * identical to vshr.u16 / ubfx #SH,#8), vqmovn.s16 narrows to 8 bytes per q,
 * then vstmia stores 32 B.  CPACR=0x00F00000 (cp10/cp11 full access) is already
 * set by the CP firmware; d0-d13 (including q6) are saved/restored around the
 * loop so no CP register state is clobbered. */
__attribute__((naked))
static void copy_half_iq8_sh(u32 src_addr, u32 dst_addr, int neg_sh) {
    __asm__ volatile(
        ".fpu neon\n"
        "push {lr}\n"
        "vpush {d0-d15}\n"
        "vpush {d16-d23}\n"
        "vpush {d30}\n"
        "vdup.16 q15, r2\n"
        "mov  r2, #720\n"
        "1:\n"
        "vldmia r0!, {d0-d7}\n"
        "vldmia r0!, {d8-d15}\n"
        "vqshl.s16 q0, q0, q15\n"
        "vqshl.s16 q1, q1, q15\n"
        "vqshl.s16 q2, q2, q15\n"
        "vqshl.s16 q3, q3, q15\n"
        "vqshl.s16 q4, q4, q15\n"
        "vqshl.s16 q5, q5, q15\n"
        "vqshl.s16 q6, q6, q15\n"
        "vqshl.s16 q7, q7, q15\n"
        "vqmovn.s16 d16, q0\n"
        "vqmovn.s16 d17, q1\n"
        "vqmovn.s16 d18, q2\n"
        "vqmovn.s16 d19, q3\n"
        "vqmovn.s16 d20, q4\n"
        "vqmovn.s16 d21, q5\n"
        "vqmovn.s16 d22, q6\n"
        "vqmovn.s16 d23, q7\n"
        "vstmia r1!, {d16-d23}\n"
        "subs r2, r2, #1\n"
        "bne  1b\n"
        CLEAN_HALF_ASM
        "vpop {d30}\n"
        "vpop {d16-d23}\n"
        "vpop {d0-d15}\n"
        "pop  {pc}\n"
    );
}

/* 2x decimated 7.68 MSPS copy: 2x-unrolled 64 B AXI reads -> 32 B DDR stores.
 * 720 iterations * 128 B in = 92,160 B -> 720 * 32 B out = 23,040 B.
 * vuzp.32 selects the even 32-bit complex IQ16 samples into q0 and q2. */
__attribute__((naked))
static void copy_half_iq8_7m_sh(u32 src_addr, u32 dst_addr, int neg_sh) {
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
        "vqshl.s16 q0, q0, q6\n"
        "vqshl.s16 q2, q2, q6\n"
        "vqmovn.s16 d8, q0\n"
        "vqmovn.s16 d9, q2\n"
        "vldmia r0!, {d0-d7}\n"
        "vuzp.32 q0, q1\n"
        "vuzp.32 q2, q3\n"
        "vqshl.s16 q0, q0, q6\n"
        "vqshl.s16 q2, q2, q6\n"
        "vqmovn.s16 d10, q0\n"
        "vqmovn.s16 d11, q2\n"
        "vstmia r1!, {d8-d11}\n"
        "subs r2, r2, #1\n"
        "bne  1b\n"
        CLEAN_HALF_7M_ASM
        "vpop {d0-d13}\n"
        "pop  {pc}\n"
    );
}

/* Fast NEON peak sampler: 32 cache lines (64 B each) spread across a 1.5 ms
 * half, 1024 IQ16 samples total.  The RXDFE buffer reads are slow per access;
 * loading whole 64 B lines with VLDM keeps this ~10x faster than 256 scattered
 * scalar loads while covering four times as many samples. */
__attribute__((naked))
static u32 sample_peak_fast(const volatile u32 *s) {
    (void)s;
    __asm__ volatile(
        ".fpu neon\n"
        "vpush {d16-d17}\n"
        "veor q8, q8, q8\n"
        "mov r1, #32\n"
        "1:\n"
        "vldmia r0, {d0-d7}\n"
        "vqabs.s16 q0, q0\n"
        "vqabs.s16 q1, q1\n"
        "vqabs.s16 q2, q2\n"
        "vqabs.s16 q3, q3\n"
        "vmax.s16 q8, q8, q0\n"
        "vmax.s16 q8, q8, q1\n"
        "vmax.s16 q8, q8, q2\n"
        "vmax.s16 q8, q8, q3\n"
        "add r0, r0, #2880\n"
        "subs r1, r1, #1\n"
        "bne 1b\n"
        "vmax.s16 d16, d16, d17\n"
        "vpmax.s16 d16, d16, d16\n"
        "vpmax.s16 d16, d16, d16\n"
        "vmov.u16 r0, d16[0]\n"
        "vpop {d16-d17}\n"
        "bx lr\n"
    );
}

/* Pin state lives in reserved mailbox words (mb[16]/mb[17]) because the hook
 * image has no writable .bss/.data: CP maps the hook code region read-only, and
 * an uninitialised .bss previously aliased unrelated cp_RTOS code bytes. */
static int pick_iq_shift_tier(const volatile u32 *s, u32 *peak_out) {
    u32 peak = sample_peak_fast(s);
    *peak_out = peak;
    /* Do not amplify noise-floor halves: peaks below 16 are the SEARCH AGC
     * collapse (pk~9), not a weak carrier; left-shifting them raised noise 8-16x. */
    if (peak < 16U) return 0;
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

void rta7_hook_body(u32 msg_arg) {
    volatile u32 *mb = (volatile u32 *)MB_BASE;
    dcache_inv_line(MB_BASE);
    dcache_inv_line(MB_BASE + 64U);
    dsb_sy();

    mb[0] = mb[0] + 1U;
    mb[1] = MB_MAGIC;
    int is_wake = 0;
    if (msg_arg >= 0x10000000U) {
        const volatile u8 *m8 = (const volatile u8 *)msg_arg;
        const volatile u16 *m16 = (const volatile u16 *)msg_arg;
        if (m16[14] == 2U && m16[18] == 1U && m8[72] == 0x2E)
            is_wake = 1;
    }
    if (is_wake) mb[28] = mb[28] + 1U;
    else mb[29] = mb[29] + 1U;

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
        inv_dcache_half(src);
        inv_dcache_half(src + HALF_WORDS * 4U);
        const volatile u32 *s = (const volatile u32 *)src;
        volatile u32 *d = (volatile u32 *)MB_OUT_BASE;
        for (u32 i = 0U; i < CAP_WORDS; i++) d[i] = s[i];
        for (u32 off = 0U; off < CAP_WORDS * 4U; off += 64U)
            dcache_clean_inv_line(MB_OUT_BASE + off);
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
        /* Poll the first word of each half instead of the two tail words.
         * The DMA writes half0 then half1 continuously; a change of head1
         * means half0 just completed, and a change of head0 means half1 just
         * completed.  One 32-bit LDR is atomic and leaves the full 1.5 ms
         * before that half is overwritten again, so a slow or preempted
         * hook cannot copy a torn half.  If both heads changed since the last
         * poll, resynchronise the baselines and discard that edge instead of
         * replaying a stale half. */
        u32 h0, h1;
        u32 seq, total_wait, timeouts, zero_wait;
        u32 zero_first, zero_inner, torn_halves, resync_edges;
        if (is_stream && mb[20] == 0x53545231U) {
            /* Resume a long stream across RTA7 message-loop iterations. */
            h0 = mb[21]; h1 = mb[22];
            seq = mb[8];
            total_wait = mb[6];
            timeouts = mb[7];
            zero_wait = mb[12];
            zero_first = mb[13];
            zero_inner = mb[14];
            torn_halves = mb[23];
            resync_edges = mb[24];
        } else {
            dcache_inv_line((u32)s);
            dcache_inv_line((u32)(s + HALF_WORDS));
            dsb_sy();
            h0 = s[0]; h1 = s[HALF_WORDS];
            seq = 0U; total_wait = 0U; timeouts = 0U; zero_wait = 0U;
            zero_first = 0U; zero_inner = 0U; torn_halves = 0U; resync_edges = 0U;
            if (is_stream) { mb[20] = 0x53545231U; }
        }
        /* mb[25] caps the halves copied per RTA7 loop iteration, so short
         * chunks keep serving channel-27 messages instead of starving them
         * for seconds (0 = copy the whole limit in this call, old behaviour). */
        u32 budget = is_stream ? mb[25] : 0U;
        if (budget == 0U || budget > limit - seq) budget = limit - seq;
        u32 force_sh = (mb[27] == 0x53484654U && mb[26] <= 8U) ? mb[26] : 0xFFFFFFFFU;
        u32 stride = is_7m68 ? HALF_IQ8_7M : HALF_IQ8_B;

        for (u32 n = 0; n < budget; n++) {
            u32 half = 0U, advanced = 0U;
            u32 w = 0U;
            for (;;) {
                dcache_inv_line((u32)s);
                dcache_inv_line((u32)(s + HALF_WORDS));
                dsb_sy();
                u32 c0 = s[0], c1 = s[HALF_WORDS];
                int d0 = (c0 != h0);
                int d1 = (c1 != h1);
                if (d1 && !d0) { h1 = c1; half = 0U; advanced = 1U; break; }
                if (d0 && !d1) { h0 = c0; half = 1U; advanced = 1U; break; }
                if (d0 && d1) {
                    resync_edges++;
                    h0 = c0; h1 = c1;
                }
                if (++w >= 600000U) break;
            }
            if (!advanced) {
                timeouts++;
                mb[7] = timeouts;
                if (timeouts >= 4U) break;
                continue;
            }
            if (w == 0U) {
                zero_wait++;
                if (n == 0U) {
                    zero_first++;
                    if (is_wake) mb[30] = mb[30] + 1U;
                    else mb[31] = mb[31] + 1U;
                } else {
                    zero_inner++;
                }
            }
            total_wait += w;
            u32 slot = seq & (RING_SLOTS - 1U);
            u32 dst = RING_BASE + slot * stride;
            u32 half_addr = src + (half ? (HALF_WORDS * 4U) : 0U);
            u32 peak = 0U;
            int sh = (force_sh != 0xFFFFFFFFU)
                         ? (int)force_sh
                         : pick_iq_shift_tier((const volatile u32 *)half_addr, &peak);
            if (is_7m68) {
                copy_half_iq8_7m_sh(half_addr, dst, -sh);
            } else {
                copy_half_iq8_sh(half_addr, dst, -sh);
            }
            /* RXDFE is coherent on the current CP mapping; verify the head
             * word did not change during the copy instead of paying a full
             * 92 KiB cache invalidate before every half (measured fresh:
             * dup=0 and clean decoded fields). */
            dcache_inv_line(half_addr);
            dsb_sy();
            u32 v = *(const volatile u32 *)half_addr;
            int copy_ok = (half == 0U) ? (v == h0) : (v == h1);
            if (!copy_ok) {
                /* The DMA started overwriting this half during the copy.
                 * Drop the torn half; the next wait iteration sees the other
                 * head changed and copies the half that just completed. */
                torn_halves++;
                continue;
            }
            mb[10] = (u32)sh;
            mb[11] = peak;
            seq++;
            mb[8] = seq;
            mb[5] = seq;
            mb[6] = total_wait;
            mb[7] = timeouts;
            mb[12] = zero_wait;
            mb[13] = zero_first;
            mb[14] = zero_inner;
            mb[23] = torn_halves;
            mb[24] = resync_edges;
            dcache_clean_inv_line(MB_BASE);
            dcache_clean_inv_line(MB_BASE + 64U);
            dsb_sy();

            if (is_stream) {
                dcache_inv_line(MB_BASE);
                dcache_inv_line(MB_BASE + 64U);
                dsb_sy();
                if (mb[2] != cmd) break;
            }
        }
        mb[5] = seq;
        mb[6] = total_wait;
        mb[7] = timeouts;
        mb[12] = zero_wait;
        mb[13] = zero_first;
        mb[14] = zero_inner;
        mb[23] = torn_halves;
        mb[24] = resync_edges;
        if (is_stream) {
            if (seq >= limit || timeouts >= 4U || mb[2] != cmd) {
                mb[2] = 0U;
                mb[20] = 0U;
            } else {
                mb[20] = 0x53545231U;
                mb[21] = h0; mb[22] = h1;
            }
        } else {
            mb[2] = 0U;
        }
    } else if (cmd == CMD_PEEK_FAST) {
        u32 src = mb[3] & ~3U;
        u32 cnt = mb[4];
        if (cnt > MAX_WORDS) cnt = MAX_WORDS;
        if (cnt > 0U) {
            u32 f = 0U;
            u32 first = safe_read32_asm(src, &f);
            u32 last = safe_read32_asm(src + (cnt - 1U) * 4U, &f);
            if (f == 0U) {
                (void)first; (void)last;
                fast_copy32_asm(src, MB_OUT_BASE, cnt);
            }
            mb[5] = f;
            for (u32 off = 0; off < cnt * 4U; off += 64U) {
                dcache_clean_inv_line(MB_OUT_BASE + off);
            }
        } else {
            mb[5] = 0U;
        }
        mb[2] = 0U;
    } else if (cmd == CMD_SAMPLE_PEAK) {
        u32 src = mb[3] & ~3U;
        if (src == 0U) src = 0xFAD40000U;
        u32 peak = 0U;
        u32 faults = 0U;
        for (u32 half = 0U; half < 2U; half++) {
            u32 base = src + half * HALF_WORDS * 4U;
            u32 hpeak = 0U;
            for (u32 i = 0U; i < 8U; i++) {
                u32 f = 0U;
                dcache_inv_line(base + i * 2800U * 4U);
                dsb_sy();
                u32 w = safe_read32_asm(base + i * 2800U * 4U, &f);
                if (f != 0U) { faults++; continue; }
                int vi = (short)(w & 0xFFFFU);
                int vq = (short)(w >> 16);
                u32 ai = (u32)(vi < 0 ? -vi : vi);
                u32 aq = (u32)(vq < 0 ? -vq : vq);
                if (ai > hpeak) hpeak = ai;
                if (aq > hpeak) hpeak = aq;
            }
            if (half == 0U) mb[13] = hpeak; else mb[14] = hpeak;
            if (hpeak > peak) peak = hpeak;
        }
        mb[11] = peak;
        if (peak <= 80U) mb[10] = 0U;
        else if (peak <= 320U) mb[10] = 2U;
        else if (peak <= 1280U) mb[10] = 4U;
        else if (peak <= 5120U) mb[10] = 6U;
        else mb[10] = 8U;
        mb[5] = faults;
        mb[2] = 0U;
    } else if (cmd == CMD_SNAP) {
        u32 src = mb[3] & ~3U;
        u32 len = mb[4] & ~3U;
        u32 words = len >> 2;
        u32 p0 = 0U, p1 = 0U;
        pick_iq_shift_tier((const volatile u32 *)0xFAD40000U, &p0);
        pick_iq_shift_tier((const volatile u32 *)(0xFAD40000U + HALF_WORDS * 4U), &p1);
        u32 pk = p0 > p1 ? p0 : p1;
        mb[13] = p0; mb[14] = p1; mb[11] = pk;
        if (pk <= 80U) mb[10] = 0U;
        else if (pk <= 320U) mb[10] = 2U;
        else if (pk <= 1280U) mb[10] = 4U;
        else if (pk <= 5120U) mb[10] = 6U;
        else mb[10] = 8U;
        if (words > 0U && len <= 0x200000U) {
            u32 f = 0U;
            u32 first = safe_read32_asm(src, &f);
            u32 last = safe_read32_asm(src + len - 4U, &f);
            if (f == 0U) {
                (void)first; (void)last;
                u32 a = src & ~3U;
                u32 total = len;
                while (total > 0U) {
                    u32 inv = total > HALF_WORDS * 4U ? HALF_WORDS * 4U : total;
                    inv_dcache_half(a);
                    a += inv;
                    total -= inv;
                }
                fast_copy32_asm(src, RING_BASE, words);
            }
            mb[5] = f;
        } else {
            mb[5] = 0xFFFFFFFFU;
        }
        mb[2] = 0U;
    } else if (cmd == CMD_CALL) {
        u32 (*fn)(u32, u32, u32) = (u32 (*)(u32, u32, u32))mb[3];
        mb[13] = fn(mb[4], mb[18], mb[19]);
        mb[2] = 0U;
    } else if (cmd == CMD_WATCH) {
        u32 ctx = ((u32 (*)(void))0x102146BCU)();
        mb[13] = 0U;
        if (ctx != 0U) {
            u32 freq = ((u32 (*)(u32))0x10213C0CU)(ctx);
            ((void (*)(u32))0x101D6E10U)(1U);
            ((void (*)(u32, u32, u32))0x102149D8U)(ctx, freq, 1U);
            mb[13] = freq;
        }
        mb[2] = 0U;
    } else if (cmd == CMD_DBG_WRITE) {
        u8 buf[12];
        u32 addr = mb[3], val = mb[4];
        for (u32 i = 0U; i < 12U; i++) buf[i] = 0U;
        buf[1] = (u8)(addr); buf[2] = (u8)(addr >> 8); buf[3] = (u8)(addr >> 16); buf[4] = (u8)(addr >> 24);
        buf[5] = (u8)(val); buf[6] = (u8)(val >> 8); buf[7] = (u8)(val >> 16); buf[8] = (u8)(val >> 24);
        buf[9] = (u8)mb[18]; buf[10] = (u8)mb[19];
        ((void (*)(u32))0x1019C4C0U)((u32)buf);
        mb[13] = 1U;
        mb[2] = 0U;
#if 0
    } else if (cmd == CMD_APPLY_CFG) {
        u32 f = 0U;
        u32 ctx = safe_read32_asm(0x101D6A74U, &f);
        mb[13] = 0U;
        if (ctx != 0U && !(f & 0x80000000U)) {
            u32 base = ctx + 0x20F1CU;
            u32 cfg0 = safe_read32_asm(base, &f);
            /* Only update an already-configured AMT RX context (field 0 == 1
             * from the CP 0x12 parser); in SEARCH the fields are 0x7fff and a
             * bare msg 0x1d send corrupts the state machine.  Antenna mask is
             * the CP parser's 4-bit byte 11 (1..15), stored at +0x0a/+0x14. */
            if (!(f & 0x80000000U) && (cfg0 & 0xFFFFU) == 1U &&
                mb[3] >= 0x0824U && mb[3] <= 0x0AB2U &&
                mb[4] >= 3U && mb[4] <= 5U &&
                mb[18] >= 1U && mb[18] <= 15U) {
                safe_write16_asm(base + 0x00U, 1U, &f);
                safe_write16_asm(base + 0x06U, 0x7FFFU, &f);
                safe_write16_asm(base + 0x0AU, mb[18] & 0xFFFFU, &f);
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
#endif
    } else if (cmd == CMD_X164_BATCH) {
        u32 n = mb[3];
        if (n > 32U) n = 32U;
        const volatile u32 *pairs = (const volatile u32 *)MB_OUT_BASE;
        u8 buf[12];
        for (u32 i = 0U; i < n; i++) {
            u32 addr = pairs[i * 2U];
            u32 val = pairs[i * 2U + 1U];
            for (u32 j = 0U; j < 12U; j++) buf[j] = 0U;
            buf[1] = (u8)addr; buf[2] = (u8)(addr >> 8);
            buf[3] = (u8)(addr >> 16); buf[4] = (u8)(addr >> 24);
            buf[5] = (u8)val; buf[6] = (u8)(val >> 8);
            buf[7] = (u8)(val >> 16); buf[8] = (u8)(val >> 24);
            buf[9] = 1U;  /* processor_source nonzero -> X164 type 26 */
            buf[10] = 0U; /* data_type */
            ((void (*)(u32))0x1019C4C0U)((u32)buf);
        }
        mb[13] = n;
        mb[2] = 0U;
    } else if (cmd == CMD_POKE32) {
        u32 addr = mb[3] & ~3U;
        u32 f = 0U;
        safe_write32_asm(addr, mb[4], &f);
        mb[5] = f;
        mb[2] = 0U;
    }

    dcache_clean_inv_line(MB_BASE);
    dcache_clean_inv_line(MB_BASE + 64U);
    dsb_sy();
}

__attribute__((naked, section(".text.entry")))
void rta7_hook_entry(void) {
    __asm__ volatile(
        "push {r0-r7, r12, lr}\n"
        "mov r0, r0\n"
        "bl rta7_hook_body\n"
        "pop  {r0-r7, r12, lr}\n"
        "ldr  pc, 1f\n"
        "1: .word 0x100747fc\n"
    );
}
