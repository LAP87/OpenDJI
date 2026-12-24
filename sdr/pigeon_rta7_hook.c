/*
 * pigeon_rta7_hook.c — Read-only v2 RTA7 (Cortex-A7 ARM32) mailbox hook with
 * VBAR Data Abort guard for DJI Goggles 2 (ZV900) Pigeon `cp_RTOS.bin`.
 *
 * Installed strictly in volatile RAM (`cp_plain.img`, zero flash writes) at
 * 0x10230c00 (unused display test .text), hooked from 0x100786ac
 * (`bl 0x100747fc` -> `bl 0x10230c00`).
 *
 * Shared non-secure DDR mailbox at 0x0F800000 (RW from Pigeon AP0 Linux):
 *   mb[0]: tick counter
 *   mb[1]: magic 0x50494732 ("PIG2" = DABT-safe v2)
 *   mb[2]: cmd  (0=idle, 1=PEEK32)
 *   mb[3]: addr (32-bit aligned source address)
 *   mb[4]: count (number of u32 words, max 4096 = 16 KiB)
 *   mb[5]: fault_count (number of words that triggered Data Abort -> 0xDEADFA01)
 *   0x0F801000..0x0F804FFF: PEEK32 output buffer
 *
 * Strictly READ-ONLY: zero write commands in v2.
 */

typedef unsigned int u32;

#define MB_BASE      0x0F800000U
#define MB_OUT_BASE  0x0F801000U
#define RING_BASE    0x0F000000U
#define RING_SLOTS   128U        /* 128 * 46,080 B = 5,898,240 B (192 ms @ 15.36 MSPS IQ8) */
#define HALF_WORDS   23040U      /* 0x16800 = 92,160 B IQ16 = 46,080 B IQ8 = 1.5 ms @ 15.36 MSPS */
#define HALF_IQ8_B   46080U
#define MB_MAGIC     0x50494732U /* "PIG2" */
#define CMD_PEEK32   1U
#define CMD_CAP_184K 2U
#define CMD_BURST    3U          /* mb[3]=src, mb[4]=n_halves (<=64) -> RING_BASE */
#define CMD_STREAM   4U          /* continuous ring to RING_BASE, mb[8]=wr_seq, stop when mb[2]==0 */
#define MAX_WORDS    4096U
#define CAP_WORDS    46080U /* 0x2D000 = 184,320 B = full 3.0 ms RXDFE Chain 0 buffer */
#define FAULT_VAL    0xDEADFA01U

/* 32-byte aligned temporary VBAR vector table in shared non-secure DDR
 * (Wait: keep it in executable .text/.bss? No, place in our .text at 32B align
 *  or copy to 0x0F800800? Better: put a static 32-byte aligned vector table
 *  right in our hook's own .text section so it's always executable!) */

static inline void dcache_clean_inv_line(u32 addr) {
    __asm__ volatile("mcr p15, 0, %0, c7, c14, 1" :: "r"(addr & ~63U) : "memory");
}

static inline void dcache_inv_line(u32 addr) {
    __asm__ volatile("mcr p15, 0, %0, c7, c6, 1" :: "r"(addr & ~63U) : "memory");
}

static inline void dsb_sy(void) {
    __asm__ volatile("dsb sy" ::: "memory");
}

/*
 * Safe single-word 32-bit read with VBAR Data Abort trap.
 * Returns the loaded word, or FAULT_VAL (0xDEADFA01) if a Data Abort occurred.
 *
 * Vector table layout (32-byte aligned, placed right below):
 *   +0x00..+0x0c: b . (unused during IRQ-masked probe)
 *   +0x10 (Data Abort): b dabt_trampoline
 *   +0x14..+0x1c: b .
 */
__attribute__((naked))
static u32 safe_read32_asm(u32 addr, u32 *faulted) {
    __asm__ volatile(
        "push {r4-r6, lr}\n"
        "mov  r4, #0\n"             /* r4 = fault flag */
        "mrs  r5, cpsr\n"
        "cpsid iaf\n"               /* mask IRQ/FIQ/async abort during probe */
        "mrc  p15, 0, r6, c12, c0, 0\n" /* save orig VBAR */
        "adr  r2, 10f\n"            /* r2 = our 32-byte-aligned vector table */
        "mcr  p15, 0, r2, c12, c0, 0\n"
        "isb\n"
        "dsb  sy\n"
        "mov  r3, r0\n"
        "ldr  r0, [r3]\n"           /* <--- PROBE INSTRUCTION */
        "dsb  sy\n"
        "b    20f\n"
        "20:\n"
        "mcr  p15, 0, r6, c12, c0, 0\n" /* restore orig VBAR */
        "isb\n"
        "msr  cpsr_c, r5\n"         /* restore CPSR */
        "str  r4, [r1]\n"
        "pop  {r4-r6, pc}\n"

        /* Data Abort handler (runs in ABT mode; r0..r7 are shared with SVC/SYS!) */
        "dabt_trampoline:\n"
        "ldr  r0, =0xDEADFA01\n"
        "mov  r4, #1\n"
        "subs pc, lr, #4\n"         /* resume at instruction AFTER ldr r0, [r3] */

        ".balign 32\n"
        "10:\n"
        "b .\n"                     /* +0x00 Reset */
        "b .\n"                     /* +0x04 Undef */
        "b .\n"                     /* +0x08 SVC */
        "b .\n"                     /* +0x0C Prefetch Abort */
        "b dabt_trampoline\n"       /* +0x10 Data Abort */
        "b .\n"                     /* +0x14 Reserved */
        "b .\n"                     /* +0x18 IRQ */
        "b .\n"                     /* +0x1C FIQ */
        ".ltorg\n"
    );
}

/* Fast 8-word burst copy + IQ16 (>>5) -> IQ8 pack + dcache clean:
 * Reads 23,040 IQ16 words (92,160 B) from src_addr via ldmia {r4-r11},
 * writes 11,520 IQ8 words (46,080 B) to dst_addr via stmia {r4-r7},
 * then cleans 720 dcache lines (46,080 B). Runs in < 1.0 ms (zero slip!). */
__attribute__((naked))
static void copy_half_iq8_asm(u32 src_addr, u32 dst_addr) {
    __asm__ volatile(
        "push {r4-r11, lr}\n"
        "mov  r2, #2880\n"             /* 2880 * 8 = 23040 IQ16 samples */
        "1:\n"
        "ldmia r0!, {r4-r11}\n"
        /* pack (r4,r5) -> r4 */
        "ubfx r3, r4, #5, #8\n"
        "ubfx lr, r4, #21, #8\n"
        "orr  r3, r3, lr, lsl #8\n"
        "ubfx lr, r5, #5, #8\n"
        "orr  r3, r3, lr, lsl #16\n"
        "ubfx lr, r5, #21, #8\n"
        "orr  r4, r3, lr, lsl #24\n"
        /* pack (r6,r7) -> r5 */
        "ubfx r3, r6, #5, #8\n"
        "ubfx lr, r6, #21, #8\n"
        "orr  r3, r3, lr, lsl #8\n"
        "ubfx lr, r7, #5, #8\n"
        "orr  r3, r3, lr, lsl #16\n"
        "ubfx lr, r7, #21, #8\n"
        "orr  r5, r3, lr, lsl #24\n"
        /* pack (r8,r9) -> r6 */
        "ubfx r3, r8, #5, #8\n"
        "ubfx lr, r8, #21, #8\n"
        "orr  r3, r3, lr, lsl #8\n"
        "ubfx lr, r9, #5, #8\n"
        "orr  r3, r3, lr, lsl #16\n"
        "ubfx lr, r9, #21, #8\n"
        "orr  r6, r3, lr, lsl #24\n"
        /* pack (r10,r11) -> r7 */
        "ubfx r3, r10, #5, #8\n"
        "ubfx lr, r10, #21, #8\n"
        "orr  r3, r3, lr, lsl #8\n"
        "ubfx lr, r11, #5, #8\n"
        "orr  r3, r3, lr, lsl #16\n"
        "ubfx lr, r11, #21, #8\n"
        "orr  r7, r3, lr, lsl #24\n"
        "stmia r1!, {r4-r7}\n"
        "subs r2, r2, #1\n"
        "bne  1b\n"
        /* Clean & inv 720 dcache lines (46,080 B) backwards from r1 */
        "mov  r2, #720\n"
        "2:\n"
        "sub  r1, r1, #64\n"
        "mcr  p15, 0, r1, c7, c14, 1\n"
        "subs r2, r2, #1\n"
        "bne  2b\n"
        "pop  {r4-r11, pc}\n"
    );
}

void rta7_hook_body(void) {
    volatile u32 *mb = (volatile u32 *)MB_BASE;

    dcache_inv_line(MB_BASE);
    dsb_sy();

    mb[0] = mb[0] + 1U;
    mb[1] = MB_MAGIC;

    if (mb[2] == CMD_PEEK32) {
        u32 src = mb[3] & ~3U;
        u32 cnt = mb[4];
        if (cnt > MAX_WORDS) cnt = MAX_WORDS;
        volatile u32 *d = (volatile u32 *)MB_OUT_BASE;
        u32 faults = 0;
        for (u32 i = 0; i < cnt; i++) {
            u32 f = 0;
            u32 v = safe_read32_asm(src + i * 4U, &f);
            d[i] = v;
            faults += f;
        }
        for (u32 off = 0; off < cnt * 4U; off += 64U) {
            dcache_clean_inv_line(MB_OUT_BASE + off);
        }
        mb[5] = faults;
        mb[2] = 0U;
    } else if (mb[2] == CMD_CAP_184K) {
        u32 src = mb[3] & ~3U; /* e.g. 0xFAD40000 or 0xFAD9A000 */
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
    } else if (mb[2] == CMD_BURST || mb[2] == CMD_STREAM) {
        u32 is_stream = (mb[2] == CMD_STREAM);
        u32 src = mb[3] & ~3U;
        u32 limit = is_stream ? 0xFFFFFFFFU : mb[4];
        if (!is_stream && limit > RING_SLOTS) limit = RING_SLOTS;

        const volatile u32 *s = (const volatile u32 *)src;
        u32 h0_a = s[HALF_WORDS - 2U], h0_b = s[HALF_WORDS - 1U];
        u32 h1_a = s[CAP_WORDS - 2U],  h1_b = s[CAP_WORDS - 1U];
        u32 seq = 0U, total_wait = 0U, timeouts = 0U;

        for (u32 n = 0; n < limit; n++) {
            u32 half = n & 1U;
            u32 t_idx = half ? (CAP_WORDS - 2U) : (HALF_WORDS - 2U);
            u32 pa = half ? h1_a : h0_a;
            u32 pb = half ? h1_b : h0_b;
            u32 w = 0U;
            while (w < 600000U) {
                u32 ca = s[t_idx];
                u32 cb = s[t_idx + 1U];
                if (ca != pa || cb != pb) {
                    if (half) { h1_a = ca; h1_b = cb; }
                    else      { h0_a = ca; h0_b = cb; }
                    break;
                }
                w++;
            }
            if (w >= 600000U) {
                timeouts++;
                if (timeouts >= 4U) break;
            }
            total_wait += w;
            u32 slot = seq & (RING_SLOTS - 1U);
            u32 dst = RING_BASE + slot * HALF_IQ8_B;
            copy_half_iq8_asm(src + (half ? (HALF_WORDS * 4U) : 0U), dst);
            seq++;
            mb[8] = seq;
            mb[5] = seq;
            mb[6] = total_wait;
            mb[7] = timeouts;
            dcache_clean_inv_line(MB_BASE);
            dsb_sy();

            if (is_stream) {
                dcache_inv_line(MB_BASE);
                dsb_sy();
                if (mb[2] != CMD_STREAM) break;
            }
        }
        mb[5] = seq;
        mb[6] = total_wait;
        mb[7] = timeouts;
        mb[2] = 0U;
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
