/*
 * p12gpu.cpp — HIP GPU brute-forcer for PKCS#12 (RFC 7292) MAC password check.
 * Target: DJI N3 device.p12 (MAC sha1, iter 1, salt 550698b325ee8800).
 *
 * Algorithm (validated against p12crack.py / openssl):
 *   uni  = BMPString(password) = 00 c0 00 c1 ... 00 cL-1 00 00   (len 2L+2)
 *   S    = salt repeated to multiple of 64
 *   P    = uni repeated to multiple of 64
 *   I    = S || P
 *   A    = H^iters(0x03*64 || I)          (PKCS#12 KDF, ID=3 MAC key, SHA-1)
 *   key  = A[0..20)
 *   MAC  = HMAC-SHA1(key, authsafe octet-string content)
 *   match iff MAC == stored digest
 *
 * Usage: p12gpu <cfg.bin> <charset> <minlen> <maxlen> [max_candidates_per_len]
 * cfg.bin from p12prep.py. Prints MATCH: <password> on success.
 *
 * Build: hipcc --offload-arch=gfx1201 -O2 p12gpu.cpp -o p12gpu
 * Run:   LD_LIBRARY_PATH=/opt/rocm/lib ./p12gpu device.cfg 'abc...' 1 6
 */
#include <hip/hip_runtime.h>
#include <cstdio>
#include <cstdlib>
#include <cstring>
#include <cstdint>
#include <chrono>

typedef uint8_t  u8;
typedef uint32_t u32;
typedef uint64_t u64;

#define ROL32(x,n) (((x)<<(n)) | ((x)>>(32-(n))))

__device__ __forceinline__ void sha1_compress(u32 *h, const u8 *block) {
    u32 w[16];
    for (int i = 0; i < 16; i++)
        w[i] = ((u32)block[4*i] << 24) | ((u32)block[4*i+1] << 16) |
               ((u32)block[4*i+2] << 8) | (u32)block[4*i+3];
    u32 a = h[0], b = h[1], c = h[2], d = h[3], e = h[4];
    for (int i = 0; i < 80; i++) {
        u32 f, k, t;
        if (i < 16) {
            t = w[i];
        } else {
            t = ROL32(w[(i-3)&15] ^ w[(i-8)&15] ^ w[(i-14)&15] ^ w[i&15], 1);
            w[i&15] = t;
        }
        if (i < 20)      { f = (b & c) | ((~b) & d);       k = 0x5A827999u; }
        else if (i < 40) { f = b ^ c ^ d;                   k = 0x6ED9EBA1u; }
        else if (i < 60) { f = (b & c) | (b & d) | (c & d); k = 0x8F1BBCDCu; }
        else             { f = b ^ c ^ d;                   k = 0xCA62C1D6u; }
        u32 tmp = ROL32(a, 5) + f + e + k + t;
        e = d; d = c; c = ROL32(b, 30); b = a; a = tmp;
    }
    h[0] += a; h[1] += b; h[2] += c; h[3] += d; h[4] += e;
}

__device__ __forceinline__ void sha1_init(u32 *h) {
    h[0] = 0x67452301u; h[1] = 0xEFCDAB89u; h[2] = 0x98BADCFEu;
    h[3] = 0x10325476u; h[4] = 0xC3D2E1F0u;
}

/* generic one-shot SHA-1 over a small buffer (<= ~128B) with padding */
__device__ void sha1_buf(u32 *h, const u8 *buf, u32 len) {
    u32 nblocks = (len + 9 + 63) / 64;
    u8 block[64];
    for (u32 b = 0; b < nblocks; b++) {
        for (int j = 0; j < 64; j++) {
            u32 pos = b * 64 + j;
            if (pos < len) block[j] = buf[pos];
            else if (pos == len) block[j] = 0x80;
            else if (pos >= nblocks * 64 - 8)
                block[j] = (u8)(((u64)len * 8) >> (8 * (nblocks * 64 - 1 - pos)));
            else block[j] = 0;
        }
        sha1_compress(h, block);
    }
}

/* PKCS#12 KDF stream byte: D(64 x 0x03) || S || P */
__device__ __forceinline__ u8 kdf_byte(u32 pos, const u8 *salt, u32 salt_len,
                                       u32 s_len, const u8 *charset,
                                       const u8 *digits, u32 pw_len, u32 uni_len) {
    if (pos < 64) return 0x03;
    if (pos < 64 + s_len) return salt[(pos - 64) % salt_len];
    u32 j = (pos - 64 - s_len) % uni_len;
    if ((j & 1) == 0) return 0;
    u32 k = (u32)(j >> 1);
    if (k < pw_len) return charset[digits[k]];
    return 0;
}

__device__ void sha1_kdf_stream(u32 *h, u32 msg_len, const u8 *salt, u32 salt_len,
                                u32 s_len, const u8 *charset, const u8 *digits,
                                u32 pw_len, u32 uni_len) {
    u32 nblocks = (msg_len + 9 + 63) / 64;
    u64 total_bits = (u64)msg_len * 8;
    u8 block[64];
    for (u32 b = 0; b < nblocks; b++) {
        for (int j = 0; j < 64; j++) {
            u32 pos = b * 64 + j;
            if (pos < msg_len)
                block[j] = kdf_byte(pos, salt, salt_len, s_len, charset, digits, pw_len, uni_len);
            else if (pos == msg_len) block[j] = 0x80;
            else if (pos >= nblocks * 64 - 8)
                block[j] = (u8)(total_bits >> (8 * (nblocks * 64 - 1 - pos)));
            else block[j] = 0;
        }
        sha1_compress(h, block);
    }
}

/* HMAC inner: SHA1(ipad || macdata || pad); macdata in shared memory */
__device__ void sha1_hmac_inner(u32 *h, const u8 *ipad, const u8 *smem, u32 data_len) {
    u32 msg_len = 64 + data_len;
    u32 nblocks = (msg_len + 9 + 63) / 64;
    u64 total_bits = (u64)msg_len * 8;
    u8 block[64];
    for (u32 b = 0; b < nblocks; b++) {
        for (int j = 0; j < 64; j++) {
            u32 pos = b * 64 + j;
            if (pos < 64) block[j] = ipad[pos];
            else if (pos < msg_len) block[j] = smem[pos - 64];
            else if (pos == msg_len) block[j] = 0x80;
            else if (pos >= nblocks * 64 - 8)
                block[j] = (u8)(total_bits >> (8 * (nblocks * 64 - 1 - pos)));
            else block[j] = 0;
        }
        sha1_compress(h, block);
    }
}

__global__ void p12mac_kernel(
    const u8 *salt, u32 salt_len,
    const u8 *digest,
    u32 iters,
    const u8 *macdata, u32 data_len,
    const u8 *charset, u32 cs_len,
    u32 pw_len,
    u64 base, u64 total,
    u32 *result)
{
    extern __shared__ u8 smem[];
    for (u32 i = threadIdx.x; i < data_len; i += blockDim.x)
        smem[i] = macdata[i];
    __syncthreads();

    u64 idx = base + (u64)blockIdx.x * blockDim.x + threadIdx.x;
    if (idx >= base + total) return;

    /* candidate digits, most significant first */
    u8 digits[64];
    u64 x = idx;
    for (int p = (int)pw_len - 1; p >= 0; p--) {
        digits[p] = (u8)(x % cs_len);
        x /= cs_len;
    }

    u32 uni_len = 2 * pw_len + 2;
    u32 s_len = ((salt_len + 63) / 64) * 64;
    u32 n_p = ((uni_len + 63) / 64) * 64;
    u32 msg1 = 64 + s_len + n_p;

    /* KDF: A = H^iters(0x03*64 || S || P) */
    u32 h[5];
    sha1_init(h);
    sha1_kdf_stream(h, msg1, salt, salt_len, s_len, charset, digits, pw_len, uni_len);
    for (u32 it = 1; it < iters; it++) {
        u8 abuf[20];
        for (int i = 0; i < 5; i++) {
            abuf[4*i]   = (u8)(h[i] >> 24);
            abuf[4*i+1] = (u8)(h[i] >> 16);
            abuf[4*i+2] = (u8)(h[i] >> 8);
            abuf[4*i+3] = (u8)(h[i]);
        }
        sha1_init(h);
        sha1_buf(h, abuf, 20);
    }

    /* key bytes (big-endian words) */
    u8 key[20];
    for (int i = 0; i < 5; i++) {
        key[4*i]   = (u8)(h[i] >> 24);
        key[4*i+1] = (u8)(h[i] >> 16);
        key[4*i+2] = (u8)(h[i] >> 8);
        key[4*i+3] = (u8)(h[i]);
    }

    /* HMAC-SHA1(key, macdata) */
    u8 ipad[64], opad[64];
    for (int i = 0; i < 64; i++) {
        u8 k = (i < 20) ? key[i] : 0;
        ipad[i] = k ^ 0x36;
        opad[i] = k ^ 0x5c;
    }
    u32 hi[5];
    sha1_init(hi);
    sha1_hmac_inner(hi, ipad, smem, data_len);
    u8 inner[20];
    for (int i = 0; i < 5; i++) {
        inner[4*i]   = (u8)(hi[i] >> 24);
        inner[4*i+1] = (u8)(hi[i] >> 16);
        inner[4*i+2] = (u8)(hi[i] >> 8);
        inner[4*i+3] = (u8)(hi[i]);
    }
    u8 outer_buf[84];
    for (int i = 0; i < 64; i++) outer_buf[i] = opad[i];
    for (int i = 0; i < 20; i++) outer_buf[64 + i] = inner[i];
    u32 ho[5];
    sha1_init(ho);
    sha1_buf(ho, outer_buf, 84);

    /* compare with stored digest */
    bool match = true;
    for (int i = 0; i < 5; i++) {
        u8 b0 = (u8)(ho[i] >> 24), b1 = (u8)(ho[i] >> 16),
           b2 = (u8)(ho[i] >> 8), b3 = (u8)(ho[i]);
        if (b0 != digest[4*i] || b1 != digest[4*i+1] ||
            b2 != digest[4*i+2] || b3 != digest[4*i+3]) { match = false; break; }
    }
    if (match) {
        u32 old = atomicCAS(&result[0], 0u, 1u);
        if (old == 0u) {
            result[1] = (u32)(idx & 0xffffffffu);
            result[2] = (u32)(idx >> 32);
        }
    }
}

/* ---------------- host ---------------- */

static void die(const char *msg) { fprintf(stderr, "[-] %s\n", msg); exit(1); }

int main(int argc, char **argv) {
    if (argc < 5) {
        fprintf(stderr, "usage: %s <cfg.bin> <charset> <minlen> <maxlen> [max_per_len]\n", argv[0]);
        return 1;
    }
    const char *cfgpath = argv[1];
    const char *charset = argv[2];
    u32 cs_len = (u32)strlen(charset);
    u32 minlen = (u32)atoi(argv[3]);
    u32 maxlen = (u32)atoi(argv[4]);
    u64 max_per_len = (argc > 5) ? strtoull(argv[5], nullptr, 10) : 0;
    if (cs_len == 0 || cs_len > 256 || minlen < 1 || maxlen > 32 || minlen > maxlen)
        die("bad charset/length args");

    /* read cfg */
    FILE *f = fopen(cfgpath, "rb");
    if (!f) die("cannot open cfg");
    u8 magic[4];
    if (fread(magic, 1, 4, f) != 4 || memcmp(magic, "P12G", 4)) die("bad cfg magic");
    u8 salt_len;
    if (fread(&salt_len, 1, 1, f) != 1 || salt_len == 0 || salt_len > 64) die("bad salt len");
    u8 salt[64];
    if (fread(salt, 1, salt_len, f) != salt_len) die("bad salt");
    u8 digest[20];
    if (fread(digest, 1, 20, f) != 20) die("bad digest");
    u32 iters, data_len;
    if (fread(&iters, 4, 1, f) != 1 || fread(&data_len, 4, 1, f) != 1) die("bad cfg fields");
    u8 *macdata = (u8 *)malloc(data_len);
    if (fread(macdata, 1, data_len, f) != data_len) die("bad macdata");
    fclose(f);
    printf("[*] cfg: salt_len=%u iters=%u data_len=%u charset_len=%u lens %u..%u\n",
           salt_len, iters, data_len, cs_len, minlen, maxlen);

    /* HIP init */
    int ndev = 0;
    if (hipGetDeviceCount(&ndev) != hipSuccess || ndev < 1) die("no HIP device");
    hipDeviceProp_t prop;
    hipGetDeviceProperties(&prop, 0);
    printf("[*] device: %s CUs=%d arch=%s\n", prop.name, prop.multiProcessorCount, prop.gcnArchName);

    u8 *d_salt, *d_digest, *d_macdata, *d_charset;
    u32 *d_result;
    hipMalloc(&d_salt, 64);
    hipMalloc(&d_digest, 20);
    hipMalloc(&d_macdata, data_len);
    hipMalloc(&d_charset, 256);
    hipMalloc(&d_result, 3 * sizeof(u32));
    hipMemcpy(d_salt, salt, salt_len, hipMemcpyHostToDevice);
    hipMemcpy(d_digest, digest, 20, hipMemcpyHostToDevice);
    hipMemcpy(d_macdata, macdata, data_len, hipMemcpyHostToDevice);
    hipMemcpy(d_charset, charset, cs_len, hipMemcpyHostToDevice);

    u32 h_result[3];
    const u64 CHUNK = 1ull << 25;   /* 33.5M candidates per launch */
    const int BLOCK = 256;
    bool found = false;
    char found_pw[80];

    for (u32 len = minlen; len <= maxlen && !found; len++) {
        u64 total = 1;
        for (u32 i = 0; i < len; i++) {
            total *= cs_len;
            if (max_per_len && total > max_per_len) { total = max_per_len; break; }
        }
        printf("[*] len=%u space=%llu\n", len, (unsigned long long)total);
        auto t0 = std::chrono::steady_clock::now();
        for (u64 base = 0; base < total && !found; base += CHUNK) {
            u64 chunk = (total - base < CHUNK) ? (total - base) : CHUNK;
            u32 grid = (u32)((chunk + BLOCK - 1) / BLOCK);
            h_result[0] = h_result[1] = h_result[2] = 0;
            hipMemset(d_result, 0, 3 * sizeof(u32));
            hipLaunchKernelGGL(p12mac_kernel, dim3(grid), dim3(BLOCK),
                               (size_t)data_len, 0,
                               d_salt, salt_len, d_digest, iters,
                               d_macdata, data_len, d_charset, cs_len,
                               len, base, chunk, d_result);
            hipDeviceSynchronize();
            hipMemcpy(h_result, d_result, 3 * sizeof(u32), hipMemcpyDeviceToHost);
            if (h_result[0]) {
                u64 idx = (u64)h_result[1] | ((u64)h_result[2] << 32);
                u64 x = idx;
                u8 digits[64];
                for (int p = (int)len - 1; p >= 0; p--) {
                    digits[p] = (u8)(x % cs_len);
                    x /= cs_len;
                }
                for (u32 p = 0; p < len; p++) found_pw[p] = charset[digits[p]];
                found_pw[len] = 0;
                printf("[+] MATCH: password = %s (idx=%llu)\n", found_pw, (unsigned long long)idx);
                found = true;
                break;
            }
            u64 done = base + chunk;
            if ((done % (1ull << 28)) < CHUNK || done == total) {
                auto t1 = std::chrono::steady_clock::now();
                double dt = std::chrono::duration<double>(t1 - t0).count();
                printf("    len=%u %llu/%llu  %.2f M/s\n", len,
                       (unsigned long long)done, (unsigned long long)total, done / dt / 1e6);
                fflush(stdout);
            }
        }
    }
    if (!found) printf("[-] no match in searched space\n");
    return found ? 0 : 2;
}
