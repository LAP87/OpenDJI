/*
 * pigeon_amt_rx.c — Freestanding ARMv7 (Pigeon Linux) STRICTLY RECEIVE-ONLY
 * tool to enter/exit Pigeon CP AMT continuous RX mode (cp_state = 6) via
 * /dev/dmi_msg_amt_cmd (msg_id 0x0608 / 0x0602).
 *
 * Why:
 *   In stock OFDM SEARCH mode (cp_state = 7), Pigeon's X164/RXDFE drops
 *   198 samples (12.9 us) every 10,540 samples (0.700 ms = ~11 NTSC lines)
 *   and periodically sweeps RF band/AGC. AMT RX-only mode (cp_state = 6,
 *   msg_id 0x0608, mode = 2 or 3) sets u16_tx_ant_bitmap = 0x7fff (TX OFF),
 *   stops OFDM search scheduling, and locks continuous RX on the target NF.
 *
 * Safety:
 *   STRICTLY RECEIVE-ONLY. Only mode 2 (RX auto-AGC) and mode 3 (RX manual
 *   gain) are ever encoded for 0x0608; modes 0/1 (TX) are impossible to emit.
 *   0x0602 is only emitted with mode = 0 (clean exit AMT -> idle).
 *
 * Build:
 *   clang --target=armv7a-linux-gnueabihf -O2 -Wall \
 *     -fno-stack-protector -nostdlib -nostdinc -fno-builtin \
 *     -static -fuse-ld=lld -Wl,--build-id=none \
 *     -o pigeon_amt_rx pigeon_amt_rx.c
 *
 * Usage on Pigeon:
 *   pigeon_amt_rx status
 *   pigeon_amt_rx rx [nf_hex=0a39] [bw=3] [ant_mask=3] [manual_gain_dbm] [p9=0]
 *   pigeon_amt_rx exit
 */

typedef unsigned char  u8;
typedef unsigned short u16;
typedef short          i16;
typedef unsigned int   u32;
typedef int            i32;
typedef unsigned long long u64;

/* ARM EABI Linux syscall numbers */
#define SYS_read        3
#define SYS_write       4
#define SYS_open        5
#define SYS_close       6
#define SYS_munmap      91
#define SYS_nanosleep   162
#define SYS_poll        168
#define SYS_mmap2       192
#define SYS_exit_group  248
#define SYS_clock_gettime 263

#define O_RDWR      2
#define O_CREAT     0100
#define O_TRUNC     01000
#define O_SYNC      04010000
#define O_NONBLOCK  04000
#define PROT_READ   1
#define PROT_WRITE  2
#define MAP_SHARED  1
#define POLLIN      1

#define MB_PHYS              0x0F800000U
#define MB_OUT_OFF           0x1000U
#define CAP_BYTES            (46080U * 4U) /* 184,320 B */
#define CAP_MAP_SIZE         0x30000U      /* 192 KiB covering mb + out */

#define CP_STATUS_PHYS_PAGE  0xFFFC1000U
#define CP_STATE_OFF         0x11CU  /* 0xFFFC111C: 0=idle..6=amt, 7=search */

#define AMT_MAGIC            0x4D54U /* "MT" */
#define AMT_MSG_MODE_REQ     0x0602U
#define AMT_MSG_RF_RX_REQ    0x0608U

/* Strictly RX-only mode values in cp_RTOS.bin FUN_1018d9dc() */
#define AMT_RX_MODE_AUTO_AGC 2U
#define AMT_RX_MODE_MAN_GAIN 3U

struct pollfd {
    int fd;
    short events;
    short revents;
};

struct timespec {
    i32 tv_sec;
    i32 tv_nsec;
};

static inline i32 sc3(i32 n, i32 a0, i32 a1, i32 a2) {
    register i32 r7 __asm__("r7") = n;
    register i32 r0 __asm__("r0") = a0;
    register i32 r1 __asm__("r1") = a1;
    register i32 r2 __asm__("r2") = a2;
    __asm__ volatile("svc #0" : "+r"(r0) : "r"(r7), "r"(r1), "r"(r2) : "memory");
    return r0;
}

static inline i32 sc6(i32 n, i32 a0, i32 a1, i32 a2, i32 a3, i32 a4, i32 a5) {
    register i32 r7 __asm__("r7") = n;
    register i32 r0 __asm__("r0") = a0;
    register i32 r1 __asm__("r1") = a1;
    register i32 r2 __asm__("r2") = a2;
    register i32 r3 __asm__("r3") = a3;
    register i32 r4 __asm__("r4") = a4;
    register i32 r5 __asm__("r5") = a5;
    __asm__ volatile("svc #0"
                     : "+r"(r0)
                     : "r"(r7), "r"(r1), "r"(r2), "r"(r3), "r"(r4), "r"(r5)
                     : "memory");
    return r0;
}

static u32 xstrlen(const char *s) {
    u32 n = 0;
    while (s[n]) n++;
    return n;
}

static int xstreq(const char *a, const char *b) {
    while (*a && *b && *a == *b) { a++; b++; }
    return *a == 0 && *b == 0;
}

static void out_str(const char *s) {
    sc3(SYS_write, 1, (i32)s, (i32)xstrlen(s));
}

static void out_hex_byte(u8 b) {
    static const char h[] = "0123456789abcdef";
    char buf[2];
    buf[0] = h[b >> 4];
    buf[1] = h[b & 0xf];
    sc3(SYS_write, 1, (i32)buf, 2);
}

static void out_hex16(u16 v) {
    out_hex_byte((u8)(v >> 8));
    out_hex_byte((u8)(v & 0xff));
}

static void out_dec(i32 v) {
    char buf[16];
    int p = 15;
    int neg = 0;
    if (v < 0) { neg = 1; v = -v; }
    if (v == 0) buf[p--] = '0';
    while (v > 0) { buf[p--] = (char)('0' + (v % 10)); v /= 10; }
    if (neg) buf[p--] = '-';
    sc3(SYS_write, 1, (i32)(buf + p + 1), 15 - p);
}

static int parse_hex(const char *s, u32 *out) {
    u32 v = 0;
    int any = 0;
    if (s[0] == '0' && (s[1] == 'x' || s[1] == 'X')) s += 2;
    while (*s) {
        char c = *s++;
        u32 d;
        if (c >= '0' && c <= '9') d = (u32)(c - '0');
        else if (c >= 'a' && c <= 'f') d = (u32)(c - 'a' + 10);
        else if (c >= 'A' && c <= 'F') d = (u32)(c - 'A' + 10);
        else return -1;
        v = (v << 4) | d;
        any = 1;
    }
    if (!any) return -1;
    *out = v;
    return 0;
}

static int parse_int(const char *s, i32 *out) {
    i32 v = 0;
    int neg = 0, any = 0;
    if (*s == '-') { neg = 1; s++; }
    while (*s >= '0' && *s <= '9') {
        v = v * 10 + (*s++ - '0');
        any = 1;
    }
    if (!any || *s != 0) return -1;
    *out = neg ? -v : v;
    return 0;
}

static i32 read_cp_state(void) {
    i32 fd = sc3(SYS_open, (i32)"/dev/mem", O_RDWR | O_SYNC, 0);
    if (fd < 0) return -1;
    i32 map = sc6(SYS_mmap2, 0, 4096, PROT_READ, MAP_SHARED, fd,
                  (i32)(CP_STATUS_PHYS_PAGE >> 12));
    sc3(SYS_close, fd, 0, 0);
    if (map < 0 && map > -4096) return -2;
    volatile u32 *p = (volatile u32 *)((u32)map + CP_STATE_OFF);
    u32 val = *p;
    sc3(SYS_munmap, map, 4096, 0);
    return (i32)val;
}

static void sleep_ms(u32 ms) {
    struct timespec ts;
    ts.tv_sec = (i32)(ms / 1000U);
    ts.tv_nsec = (i32)((ms % 1000U) * 1000000U);
    sc3(SYS_nanosleep, (i32)&ts, 0, 0);
}

static int send_amt_frame(u16 msg_id, const u8 *payload, u32 plen) {
    u8 tx[64];
    u8 rx[256];

    if (plen > sizeof(tx) - 8) return -1;

    /* Hard runtime safety guard: never allow anything except RX-only 0x0608
     * (mode 2 or 3) or clean-exit 0x0602 (mode 0). */
    if (msg_id == AMT_MSG_RF_RX_REQ) {
        if (plen != 13) return -2;
        u8 mode = payload[1] & 0x0fU;
        if (mode != AMT_RX_MODE_AUTO_AGC && mode != AMT_RX_MODE_MAN_GAIN) {
            out_str("REFUSED: non-RX mode blocked\n");
            return -3;
        }
    } else if (msg_id == AMT_MSG_MODE_REQ) {
        if (plen != 10 || payload[0] != 0 || payload[1] != 0) {
            out_str("REFUSED: 0x0602 only allowed with mode=0 (exit)\n");
            return -4;
        }
    } else {
        out_str("REFUSED: unsupported msg_id\n");
        return -5;
    }

    tx[0] = (u8)(AMT_MAGIC & 0xff);
    tx[1] = (u8)(AMT_MAGIC >> 8);
    tx[2] = (u8)(msg_id & 0xff);
    tx[3] = (u8)(msg_id >> 8);
    tx[4] = (u8)(plen & 0xff);
    tx[5] = (u8)((plen >> 8) & 0xff);
    tx[6] = (u8)((plen >> 16) & 0xff);
    tx[7] = (u8)((plen >> 24) & 0xff);
    for (u32 i = 0; i < plen; i++) tx[8 + i] = payload[i];

    i32 fd = sc3(SYS_open, (i32)"/dev/dmi_msg_amt_cmd", O_RDWR | O_NONBLOCK, 0);
    if (fd < 0) {
        out_str("open /dev/dmi_msg_amt_cmd failed: ");
        out_dec(fd);
        out_str("\n");
        return fd;
    }

    out_str("TX (");
    out_dec((i32)(8 + plen));
    out_str("B): ");
    for (u32 i = 0; i < 8 + plen; i++) {
        out_hex_byte(tx[i]);
        out_str(" ");
    }
    out_str("\n");

    i32 w = sc3(SYS_write, fd, (i32)tx, (i32)(8 + plen));
    if (w < 0) {
        out_str("write failed: ");
        out_dec(w);
        out_str("\n");
        sc3(SYS_close, fd, 0, 0);
        return w;
    }

    struct pollfd pfd;
    pfd.fd = fd;
    pfd.events = POLLIN;
    pfd.revents = 0;
    i32 pr = sc3(SYS_poll, (i32)&pfd, 1, 1500);
    if (pr > 0 && (pfd.revents & POLLIN)) {
        i32 r = sc3(SYS_read, fd, (i32)rx, (i32)sizeof(rx));
        if (r > 0) {
            out_str("RX (");
            out_dec(r);
            out_str("B): ");
            for (i32 i = 0; i < r; i++) {
                out_hex_byte(rx[i]);
                out_str(" ");
            }
            out_str("\n");
            if (r >= 10) {
                u16 rmagic = (u16)(rx[0] | ((u16)rx[1] << 8));
                u16 rmsg   = (u16)(rx[2] | ((u16)rx[3] << 8));
                i16 rres   = (i16)(rx[8] | ((u16)rx[9] << 8));
                out_str("reply magic=0x");
                out_hex16(rmagic);
                out_str(" msg_id=0x");
                out_hex16(rmsg);
                out_str(" result=");
                out_dec(rres);
                out_str("\n");
            }
        }
    } else {
        out_str("RX timeout (dji_hdvt_gnd may have consumed reply; check cp_state)\n");
    }

    sc3(SYS_close, fd, 0, 0);
    return 0;
}

static int cap_rxdfe(u32 src_addr, const char *out_path) {
    i32 fd = sc3(SYS_open, (i32)"/dev/mem", O_RDWR | O_SYNC, 0);
    if (fd < 0) {
        out_str("open /dev/mem failed\n");
        return -1;
    }
    i32 map = sc6(SYS_mmap2, 0, (i32)CAP_MAP_SIZE, PROT_READ | PROT_WRITE,
                  MAP_SHARED, fd, (i32)(MB_PHYS >> 12));
    sc3(SYS_close, fd, 0, 0);
    if (map < 0 && map > -4096) {
        out_str("mmap2 failed\n");
        return -2;
    }

    volatile u32 *mb = (volatile u32 *)(u32)map;
    if (mb[1] != 0x50494732U) {
        out_str("RTA7 hook magic missing\n");
        sc3(SYS_munmap, map, (i32)CAP_MAP_SIZE, 0);
        return -3;
    }

    mb[3] = src_addr & ~3U;
    struct timespec t0, t1;
    sc3(SYS_clock_gettime, 1, (i32)&t0, 0);
    mb[2] = 2U; /* CMD_CAP_184K */
    int ok = 0;
    for (int i = 0; i < 1000; i++) {
        struct timespec ts = {0, 500000};
        sc3(SYS_nanosleep, (i32)&ts, 0, 0);
        if (mb[2] == 0U) { ok = 1; break; }
    }
    sc3(SYS_clock_gettime, 1, (i32)&t1, 0);
    i32 ms = (t1.tv_sec - t0.tv_sec) * 1000 + (t1.tv_nsec - t0.tv_nsec) / 1000000;
    if (!ok) {
        out_str("CAP_184K timeout\n");
        sc3(SYS_munmap, map, (i32)CAP_MAP_SIZE, 0);
        return -4;
    }
    out_str("CAP ms="); out_dec(ms); out_str(" ");

    const volatile i16 *iq = (const volatile i16 *)((u32)map + MB_OUT_OFF);
    i32 pk = 0;
    u32 nz = 0;
    for (u32 i = 0; i < 46080U * 2U; i++) {
        i32 v = iq[i];
        if (v != 0) nz++;
        if (v < 0) v = -v;
        if (v > pk) pk = v;
    }
    out_str("CAP src=0x");
    out_hex16((u16)(src_addr >> 16));
    out_hex16((u16)(src_addr & 0xffff));
    out_str(" pk=");
    out_dec(pk);
    out_str(" nz=");
    out_dec((i32)nz);
    out_str("/92160\n");

    if (out_path) {
        i32 ofd = sc3(SYS_open, (i32)out_path, O_RDWR | O_CREAT | O_TRUNC, 0644);
        if (ofd >= 0) {
            const u8 *buf = (const u8 *)((u32)map + MB_OUT_OFF);
            u32 off = 0;
            while (off < CAP_BYTES) {
                i32 w = sc3(SYS_write, ofd, (i32)(buf + off), (i32)(CAP_BYTES - off));
                if (w <= 0) break;
                off += (u32)w;
            }
            sc3(SYS_close, ofd, 0, 0);
            out_str("wrote ");
            out_dec((i32)off);
            out_str(" B -> ");
            out_str(out_path);
            out_str("\n");
        }
    }

    sc3(SYS_munmap, map, (i32)CAP_MAP_SIZE, 0);
    return 0;
}

static int cap_once(volatile u32 *mb, u32 src_addr) {
    mb[3] = src_addr & ~3U;
    mb[2] = 2U; /* CMD_CAP_184K */
    for (int i = 0; i < 4000; i++) {
        struct timespec ts = {0, 500000};
        sc3(SYS_nanosleep, (i32)&ts, 0, 0);
        if (mb[2] == 0U) return 0;
    }
    mb[2] = 0U;
    return -1;
}

/* Capture two 184 KiB snapshots and compare 4800-byte (1200 complex sample)
 * blocks; AMT mode 3 updates only alternating blocks, so only the changed
 * blocks carry live RX data. */
static u8 g_capdiff_a[CAP_BYTES];
static u8 g_capdiff_b[CAP_BYTES];

static u32 udiv32(u32 a, u32 b) {
    u32 q = 0, r = 0;
    if (!b) return 0;
    for (int i = 31; i >= 0; i--) {
        r = (r << 1) | ((a >> i) & 1U);
        if (r >= b) { r -= b; q |= (1U << i); }
    }
    return q;
}

static int cap_diff(u32 src_addr, u32 gap_ms) {
    i32 fd = sc3(SYS_open, (i32)"/dev/mem", O_RDWR | O_SYNC, 0);
    if (fd < 0) { out_str("open /dev/mem failed\n"); return -1; }
    i32 map = sc6(SYS_mmap2, 0, (i32)CAP_MAP_SIZE, PROT_READ | PROT_WRITE,
                  MAP_SHARED, fd, (i32)(MB_PHYS >> 12));
    sc3(SYS_close, fd, 0, 0);
    if (map < 0 && map > -4096) { out_str("mmap2 failed\n"); return -2; }
    volatile u32 *mb = (volatile u32 *)(u32)map;
    if (mb[1] != 0x50494732U) {
        out_str("RTA7 hook magic missing\n");
        sc3(SYS_munmap, map, (i32)CAP_MAP_SIZE, 0);
        return -3;
    }
    const u8 *out = (const u8 *)((u32)map + MB_OUT_OFF);
    if (cap_once(mb, src_addr) != 0) {
        out_str("CAP1 timeout\n");
        sc3(SYS_munmap, map, (i32)CAP_MAP_SIZE, 0);
        return -4;
    }
    for (u32 i = 0; i < CAP_BYTES; i++) g_capdiff_a[i] = out[i];
    if (gap_ms) sleep_ms(gap_ms);
    if (cap_once(mb, src_addr) != 0) {
        out_str("CAP2 timeout\n");
        sc3(SYS_munmap, map, (i32)CAP_MAP_SIZE, 0);
        return -4;
    }
    for (u32 i = 0; i < CAP_BYTES; i++) g_capdiff_b[i] = out[i];
    sc3(SYS_munmap, map, (i32)CAP_MAP_SIZE, 0);

    const u32 blk = 4800U; /* 1200 complex i16 samples */
    u32 nblk = CAP_BYTES / blk;
    u32 nchg = 0;
    u32 mean_chg_sum = 0, mean_frz_sum = 0;
    u32 pk_chg = 0, pk_frz = 0;
    out_str("CAPDIFF src=0x");
    out_hex16((u16)(src_addr >> 16)); out_hex16((u16)(src_addr & 0xffff));
    out_str(" gap_ms="); out_dec((i32)gap_ms);
    out_str("\n");
    for (u32 b = 0; b < nblk; b++) {
        u32 off = b * blk;
        int chg = 0;
        for (u32 j = 0; j < blk; j++) {
            if (g_capdiff_a[off + j] != g_capdiff_b[off + j]) { chg = 1; break; }
        }
        u32 sum = 0; u32 pk = 0;
        const i16 *s = (const i16 *)(const void *)&g_capdiff_b[off];
        for (u32 j = 0; j < blk / 2U; j++) {
            i32 v = s[j];
            if (v < 0) v = -v;
            sum += (u32)v;
            if ((u32)v > pk) pk = (u32)v;
        }
        u32 mean = udiv32(sum, blk / 2U);
        if (chg) {
            nchg++; mean_chg_sum += mean; if (pk > pk_chg) pk_chg = pk;
            out_str("  b"); out_dec((i32)b); out_str(" chg m="); out_dec((i32)mean);
            out_str(" p="); out_dec((i32)pk); out_str("\n");
        } else {
            mean_frz_sum += mean; if (pk > pk_frz) pk_frz = pk;
        }
    }
    u32 nfrz = nblk - nchg;
    out_str("CAPDIFF blocks="); out_dec((i32)nblk);
    out_str(" chg="); out_dec((i32)nchg);
    out_str(" mean="); out_dec(nchg ? (i32)udiv32(mean_chg_sum, nchg) : 0);
    out_str(" pk="); out_dec((i32)pk_chg);
    out_str(" frz_mean="); out_dec(nfrz ? (i32)udiv32(mean_frz_sum, nfrz) : 0);
    out_str(" frz_pk="); out_dec((i32)pk_frz);
    out_str("\n");
    return 0;
}

/* Send CMD_STREAM against an arbitrary source and report the hook counters.
 * With a static source the hook burns its 600000-spin wait four times, which
 * calibrates the wait-loop iteration cost; with the live RXDFE source it
 * reports the real copy+wait mix. */
static int bench_stream(u32 src_addr, u32 n_halves, int is7m) {
    i32 fd = sc3(SYS_open, (i32)"/dev/mem", O_RDWR | O_SYNC, 0);
    if (fd < 0) { out_str("open /dev/mem failed\n"); return -1; }
    i32 map = sc6(SYS_mmap2, 0, (i32)CAP_MAP_SIZE, PROT_READ | PROT_WRITE,
                  MAP_SHARED, fd, (i32)(MB_PHYS >> 12));
    sc3(SYS_close, fd, 0, 0);
    if (map < 0 && map > -4096) { out_str("mmap2 failed\n"); return -2; }
    volatile u32 *mb = (volatile u32 *)(u32)map;
    if (mb[1] != 0x50494732U) {
        out_str("RTA7 hook magic missing\n");
        sc3(SYS_munmap, map, (i32)CAP_MAP_SIZE, 0);
        return -3;
    }

    struct timespec t0, t1;
    sc3(SYS_clock_gettime, 1, (i32)&t0, 0);
    mb[3] = src_addr & ~3U;
    mb[4] = n_halves;
    mb[20] = 0U;
    mb[25] = 0U; /* whole limit in one hook call for bench */
    mb[2] = is7m ? 6U : 4U; /* CMD_STREAM_7M68 / CMD_STREAM */
    int ok = 0;
    for (int i = 0; i < 60000; i++) {
        struct timespec ts = {0, 500000}; /* 0.5 ms */
        sc3(SYS_nanosleep, (i32)&ts, 0, 0);
        if (mb[2] == 0U) { ok = 1; break; }
    }
    sc3(SYS_clock_gettime, 1, (i32)&t1, 0);
    i32 ms = (t1.tv_sec - t0.tv_sec) * 1000 + (t1.tv_nsec - t0.tv_nsec) / 1000000;
    out_str("BENCH ms="); out_dec(ms);
    out_str(" done="); out_dec(ok);
    out_str(" seq="); out_dec((i32)mb[5]);
    out_str(" wait="); out_dec((i32)mb[6]);
    out_str(" timeouts="); out_dec((i32)mb[7]);
    out_str(" zw="); out_dec((i32)mb[12]);
    out_str(" pk="); out_dec((i32)mb[11]);
    out_str(" sh="); out_dec((i32)mb[10]);
    out_str("\n");
    if (!ok) mb[2] = 0U;
    sc3(SYS_munmap, map, (i32)CAP_MAP_SIZE, 0);
    return 0;
}

static int mmu_info(u32 va) {
    i32 fd = sc3(SYS_open, (i32)"/dev/mem", O_RDWR | O_SYNC, 0);
    if (fd < 0) { out_str("open /dev/mem failed\n"); return -1; }
    i32 map = sc6(SYS_mmap2, 0, (i32)CAP_MAP_SIZE, PROT_READ | PROT_WRITE,
                  MAP_SHARED, fd, (i32)(MB_PHYS >> 12));
    sc3(SYS_close, fd, 0, 0);
    if (map < 0 && map > -4096) { out_str("mmap2 failed\n"); return -2; }
    volatile u32 *mb = (volatile u32 *)(u32)map;
    if (mb[1] != 0x50494732U) {
        out_str("RTA7 hook magic missing\n");
        sc3(SYS_munmap, map, (i32)CAP_MAP_SIZE, 0);
        return -3;
    }
    mb[3] = va;
    mb[2] = 7U; /* CMD_MMU_INFO */
    int ok = 0;
    for (int i = 0; i < 200; i++) {
        struct timespec ts = {0, 1000000};
        sc3(SYS_nanosleep, (i32)&ts, 0, 0);
        if (mb[2] == 0U) { ok = 1; break; }
    }
    out_str("MMU ok="); out_dec(ok);
    out_str(" ttbr0=0x"); out_hex16((u16)(mb[13] >> 16)); out_hex16((u16)mb[13]);
    out_str(" ttbcr=0x"); out_hex16((u16)(mb[14] >> 16)); out_hex16((u16)mb[14]);
    out_str(" ttbr1=0x"); out_hex16((u16)(mb[9] >> 16)); out_hex16((u16)mb[9]);
    out_str(" l1desc=0x"); out_hex16((u16)(mb[15] >> 16)); out_hex16((u16)mb[15]);
    out_str(" cpacr=0x"); out_hex16((u16)(mb[12] >> 16)); out_hex16((u16)mb[12]);
    out_str("\n");
    if (!ok) mb[2] = 0U;
    sc3(SYS_munmap, map, (i32)CAP_MAP_SIZE, 0);
    return 0;
}

static int pin_gain(u32 gain, u32 on) {
    i32 fd = sc3(SYS_open, (i32)"/dev/mem", O_RDWR | O_SYNC, 0);
    if (fd < 0) { out_str("open /dev/mem failed\n"); return -1; }
    i32 map = sc6(SYS_mmap2, 0, (i32)CAP_MAP_SIZE, PROT_READ | PROT_WRITE,
                  MAP_SHARED, fd, (i32)(MB_PHYS >> 12));
    sc3(SYS_close, fd, 0, 0);
    if (map < 0 && map > -4096) { out_str("mmap2 failed\n"); return -2; }
    volatile u32 *mb = (volatile u32 *)(u32)map;
    if (mb[1] != 0x50494732U) {
        out_str("RTA7 hook magic missing\n");
        sc3(SYS_munmap, map, (i32)CAP_MAP_SIZE, 0);
        return -3;
    }
    mb[3] = gain & 0xFFFFU;
    mb[4] = on ? 1U : 0U;
    mb[2] = 8U; /* CMD_PIN_GAIN */
    int ok = 0;
    for (int i = 0; i < 1000; i++) {
        struct timespec ts = {0, 1000000};
        sc3(SYS_nanosleep, (i32)&ts, 0, 0);
        if (mb[2] == 0U) { ok = 1; break; }
    }
    out_str("PIN ok="); out_dec(ok);
    out_str(" on="); out_dec((i32)mb[13]);
    out_str(" gain=0x"); out_hex16((u16)mb[14]);
    out_str("\n");
    if (!ok) mb[2] = 0U;
    sc3(SYS_munmap, map, (i32)CAP_MAP_SIZE, 0);
    return 0;
}

/* Read up to 64 words through the hook's VBAR-guarded CMD_PEEK32 path. */
static int apply_cfg(u32 nf, u32 bw, u32 ant, u32 gain) {
    i32 fd = sc3(SYS_open, (i32)"/dev/mem", O_RDWR | O_SYNC, 0);
    if (fd < 0) { out_str("open /dev/mem failed\n"); return -1; }
    i32 map = sc6(SYS_mmap2, 0, (i32)CAP_MAP_SIZE, PROT_READ | PROT_WRITE,
                  MAP_SHARED, fd, (i32)(MB_PHYS >> 12));
    sc3(SYS_close, fd, 0, 0);
    if (map < 0 && map > -4096) { out_str("mmap2 failed\n"); return -2; }
    volatile u32 *mb = (volatile u32 *)(u32)map;
    if (mb[1] != 0x50494732U) { out_str("RTA7 hook magic missing\n"); return -3; }
    mb[3] = nf & 0xFFFFU;
    mb[4] = bw & 0xFFFFU;
    mb[18] = ant & 0xFFFFU;
    mb[19] = gain & 0xFFFFU;
    mb[2] = 9U; /* CMD_APPLY_CFG */
    int ok = 0;
    for (int i = 0; i < 1000; i++) {
        struct timespec ts = {0, 1000000};
        sc3(SYS_nanosleep, (i32)&ts, 0, 0);
        if (mb[2] == 0U) { ok = 1; break; }
    }
    out_str("CFG ok="); out_dec(ok);
    out_str(" applied="); out_dec((i32)mb[13]);
    out_str("\n");
    if (!ok) mb[2] = 0U;
    sc3(SYS_munmap, map, (i32)CAP_MAP_SIZE, 0);
    return 0;
}

static int peek_words(u32 va, u32 count) {
    if (count == 0U || count > 64U) count = 16U;
    i32 fd = sc3(SYS_open, (i32)"/dev/mem", O_RDWR | O_SYNC, 0);
    if (fd < 0) { out_str("open /dev/mem failed\n"); return -1; }
    i32 map = sc6(SYS_mmap2, 0, (i32)CAP_MAP_SIZE, PROT_READ | PROT_WRITE,
                  MAP_SHARED, fd, (i32)(MB_PHYS >> 12));
    sc3(SYS_close, fd, 0, 0);
    if (map < 0 && map > -4096) { out_str("mmap2 failed\n"); return -2; }
    volatile u32 *mb = (volatile u32 *)(u32)map;
    if (mb[1] != 0x50494732U) {
        out_str("RTA7 hook magic missing\n");
        sc3(SYS_munmap, map, (i32)CAP_MAP_SIZE, 0);
        return -3;
    }
    mb[3] = va & ~3U;
    mb[4] = count;
    mb[5] = 0U;
    mb[2] = 1U; /* CMD_PEEK32 */
    int ok = 0;
    for (int i = 0; i < 1000; i++) {
        struct timespec ts = {0, 1000000};
        sc3(SYS_nanosleep, (i32)&ts, 0, 0);
        if (mb[2] == 0U) { ok = 1; break; }
    }
    out_str("PEEK ok="); out_dec(ok);
    out_str(" faults="); out_dec((i32)mb[5]);
    out_str("\n");
    if (ok) {
        const volatile u32 *out = (const volatile u32 *)((u32)map + MB_OUT_OFF);
        for (u32 i = 0; i < count; i++) {
            u32 addr = (va & ~3U) + i * 4U;
            out_str("0x"); out_hex16((u16)(addr >> 16));
            out_hex16((u16)addr);
            out_str(": 0x"); out_hex16((u16)(out[i] >> 16));
            out_hex16((u16)out[i]);
            out_str("\n");
        }
    } else {
        mb[2] = 0U;
    }
    sc3(SYS_munmap, map, (i32)CAP_MAP_SIZE, 0);
    return 0;
}

int c_main(int argc, char **argv) {
    if (argc >= 2 && xstreq(argv[1], "pin")) {
        u32 g = 0xFFDEU;
        if (argc >= 3 && parse_hex(argv[2], &g) != 0) {
            out_str("bad gain_hex\n");
            return 1;
        }
        u32 mode = 1U;
        if (argc >= 4 && xstreq(argv[3], "once")) mode = 2U;
        return pin_gain(g, mode);
    }
    if (argc >= 2 && xstreq(argv[1], "unpin")) {
        return pin_gain(0U, 0U);
    }

    if (argc >= 2 && xstreq(argv[1], "cfg")) {
        u32 nf = 0x0A3AU;
        i32 bw = 4, ant = 3, gain = -25;
        if (argc >= 3 && parse_hex(argv[2], &nf) != 0) { out_str("bad nf_hex\n"); return 1; }
        if (argc >= 4 && parse_int(argv[3], &bw) != 0) { out_str("bad bw\n"); return 1; }
        if (argc >= 5 && parse_int(argv[4], &ant) != 0) { out_str("bad ant\n"); return 1; }
        if (argc >= 6 && parse_int(argv[5], &gain) != 0) { out_str("bad gain\n"); return 1; }
        return apply_cfg(nf, (u32)bw, (u32)ant, (u32)(u16)(i16)gain);
    }

    if (argc >= 2 && xstreq(argv[1], "peek")) {
        u32 va = 0x110772D4U;
        u32 count = 16U;
        if (argc >= 3 && parse_hex(argv[2], &va) != 0) {
            out_str("bad va_hex\n");
            return 1;
        }
        if (argc >= 4 && parse_hex(argv[3], &count) != 0) {
            out_str("bad count_hex\n");
            return 1;
        }
        return peek_words(va, count);
    }

    if (argc >= 2 && xstreq(argv[1], "mmu")) {
        u32 va = 0xFAD40000U;
        if (argc >= 3 && parse_hex(argv[2], &va) != 0) {
            out_str("bad va_hex\n");
            return 1;
        }
        return mmu_info(va);
    }

    if (argc >= 2 && xstreq(argv[1], "bench")) {
        u32 src = 0xFAD40000U;
        u32 n = 8U;
        int is7m = 0;
        if (argc >= 3 && parse_hex(argv[2], &src) != 0) {
            out_str("bad src_hex\n");
            return 1;
        }
        if (argc >= 4 && parse_int(argv[3], (i32 *)&n) != 0) {
            out_str("bad n\n");
            return 1;
        }
        if (argc >= 5 && xstreq(argv[4], "7m")) is7m = 1;
        return bench_stream(src, n, is7m);
    }

    if (argc >= 2 && xstreq(argv[1], "cap")) {
        u32 src = 0xFAD40000U;
        const char *opath = 0;
        if (argc >= 3 && parse_hex(argv[2], &src) != 0) {
            out_str("bad src_hex\n");
            return 1;
        }
        if (argc >= 4) opath = argv[3];
        return cap_rxdfe(src, opath) < 0 ? 1 : 0;
    }

    if (argc >= 2 && xstreq(argv[1], "capdiff")) {
        u32 src = 0xFAD40000U;
        u32 gap = 80U;
        if (argc >= 3 && parse_hex(argv[2], &src) != 0) {
            out_str("bad src_hex\n");
            return 1;
        }
        if (argc >= 4 && parse_int(argv[3], (i32 *)&gap) != 0) {
            out_str("bad gap_ms\n");
            return 1;
        }
        return cap_diff(src, gap) < 0 ? 1 : 0;
    }

    if (argc < 2 || xstreq(argv[1], "status")) {
        i32 st = read_cp_state();
        out_str("cp_state=");
        out_dec(st);
        out_str(" (0=idle 2=normal 6=amt 7=search)\n");
        return 0;
    }

    if (xstreq(argv[1], "exit")) {
        u8 p[10];
        for (int i = 0; i < 10; i++) p[i] = 0;
        i32 st0 = read_cp_state();
        int rc = send_amt_frame(AMT_MSG_MODE_REQ, p, 10);
        sleep_ms(150);
        i32 st1 = read_cp_state();
        out_str("cp_state: ");
        out_dec(st0);
        out_str(" -> ");
        out_dec(st1);
        out_str("\n");
        return rc < 0 ? 1 : 0;
    }

    if (xstreq(argv[1], "rx")) {
        u32 nf = 0x0A39U; /* 5803.5 MHz (Raceband R5 centered) */
        i32 bw = 3;       /* valid ground RX BW: 3, 4, or 5 */
        i32 ant = 3;      /* 4-bit antenna/RX-path mask accepted by CP parser */
        i32 p9 = 0;       /* CP RX-context selector byte 9 (0..4) */
        u8 mode = AMT_RX_MODE_AUTO_AGC;
        i32 gain = -30;   /* 0xffe2 default auto-AGC target */

        if (argc >= 3 && parse_hex(argv[2], &nf) != 0) {
            out_str("bad nf_hex\n");
            return 1;
        }
        if (argc >= 4 && parse_int(argv[3], &bw) != 0) {
            out_str("bad bw\n");
            return 1;
        }
        if (argc >= 5 && parse_int(argv[4], &ant) != 0) {
            out_str("bad ant_mask\n");
            return 1;
        }
        if (argc >= 6) {
            if (parse_int(argv[5], &gain) != 0) {
                out_str("bad gain_dbm\n");
                return 1;
            }
            mode = AMT_RX_MODE_MAN_GAIN;
        }
        if (argc >= 7) {
            if (parse_int(argv[6], &p9) != 0) {
                out_str("bad p9\n");
                return 1;
            }
        }

        /* Validate against FUN_1018d90c & FUN_1018d7e0 bounds */
        int nf_ok = ((nf >= 0x3e9U && nf <= 0x43bU) || (nf >= 0x824U && nf <= 0xab2U));
        if (!nf_ok) {
            out_str("nf out of range (2.4G: 03e9..043b, 5.8G: 0824..0ab2)\n");
            return 1;
        }
        if (bw < 3 || bw > 5) {
            out_str("bw must be 3, 4, or 5\n");
            return 1;
        }
        if (ant < 1 || ant > 15) {
            out_str("ant_mask must be 1..15 (CP parser 4-bit byte 11)\n");
            return 1;
        }
        if (p9 < 0 || p9 > 4) {
            out_str("p9 must be 0..4\n");
            return 1;
        }

        u8 p[13];
        for (int i = 0; i < 13; i++) p[i] = 0;
        p[0]  = 0;
        p[1]  = mode; /* 2=RX auto-AGC, 3=RX manual gain; TX impossible */
        p[2]  = 0;
        p[3]  = 0;
        p[4]  = 0;
        p[5]  = (u8)((u16)(i16)gain & 0xff);
        p[6]  = (u8)(((u16)(i16)gain >> 8) & 0xff);
        p[7]  = (u8)(nf & 0xff);
        p[8]  = (u8)((nf >> 8) & 0xff);
        p[9]  = (u8)p9;
        p[10] = (u8)bw;
        p[11] = (u8)ant;
        p[12] = 0;

        i32 st0 = read_cp_state();
        out_str("AMT RX-only: nf=0x");
        out_hex16((u16)nf);
        out_str(" bw=");
        out_dec(bw);
        out_str(" ant=");
        out_dec(ant);
        out_str(" p9=");
        out_dec(p9);
        out_str(" mode=");
        out_dec(mode);
        out_str(" gain=");
        out_dec(gain);
        out_str("\n");

        int rc = send_amt_frame(AMT_MSG_RF_RX_REQ, p, 13);
        sleep_ms(200);
        i32 st1 = read_cp_state();
        out_str("cp_state: ");
        out_dec(st0);
        out_str(" -> ");
        out_dec(st1);
        out_str("\n");
        return rc < 0 ? 1 : 0;
    }

    out_str("usage: pigeon_amt_rx <status | rx [nf_hex=0a39] [bw=3] [ant=3] [gain_dbm] [p9=0] | cfg [nf_hex=0a3a] [bw=4] [ant=3] [gain_dbm=-25] | pin [gain_hex] [once] | unpin | mmu [va_hex] | peek [va_hex] [count_hex] | cap [va_hex] [out] | capdiff [va_hex] [gap_ms] | bench [src_hex] [n] | exit>\n");
    return 1;
}

__attribute__((naked)) void _start(void) {
    __asm__ volatile(
        "ldr r0, [sp]\n"
        "add r1, sp, #4\n"
        "bl c_main\n"
        "mov r7, #248\n"
        "svc #0\n"
    );
}
