/* Host test for the input-guard pure logic (x86-64, no device). */
#include <stdint.h>
#include <stdio.h>
#include <string.h>
#include <assert.h>

#define ODJI_INPUT_TEST 1
#include "input_guard.c"

static uint32_t rd32(const uint8_t *p)
{
    uint32_t v;
    memcpy(&v, p, 4);
    return v;
}

static uint64_t rd64(const uint8_t *p)
{
    uint64_t v;
    memcpy(&v, p, 8);
    return v;
}

static void *kargs[4];
static void *targs[5];

static void fake_key(void *a, void *b, void *c, void *d)
{
    kargs[0] = a; kargs[1] = b; kargs[2] = c; kargs[3] = d;
}

static void fake_touch(void *a, void *b, void *c, void *d, void *e)
{
    targs[0] = a; targs[1] = b; targs[2] = c; targs[3] = d; targs[4] = e;
}

int main(void)
{
    /* suppression decision */
    assert(ig_should_suppress(0) == 0);
    assert(ig_should_suppress(1) == 1);

    /* 1600 touch ABI: preserve all 5 args; key remains 4 args */
    ig_forward_key(fake_key, (void *)11, (void *)22, (void *)33, (void *)44);
    assert(kargs[0] == (void *)11 && kargs[1] == (void *)22 &&
           kargs[2] == (void *)33 && kargs[3] == (void *)44);
    ig_forward_touch(fake_touch, (void *)1, (void *)2, (void *)3,
                     (void *)4, (void *)5);
    assert(targs[0] == (void *)1 && targs[1] == (void *)2 &&
           targs[2] == (void *)3 && targs[3] == (void *)4 &&
           targs[4] == (void *)5);

    /* absolute jump encoding: ldr x16,#8 ; br x16 ; .quad target */
    uint8_t j[16];
    ig_encode_jump(j, 0x1234567890abcdefULL);
    assert(rd32(j) == 0x58000050u);          /* ldr x16, #8 */
    assert(((rd32(j) >> 5) & 0x7ffff) == 2); /* literal at PC+8 */
    assert((rd32(j) & 0x1f) == 16);          /* Rt = x16 */
    assert(rd32(j + 4) == 0xD61F0200u);      /* br x16 */
    assert(rd64(j + 8) == 0x1234567890abcdefULL);

    /* trampoline = saved prologue + jump back to target+16 */
    uint8_t saved[16], tr[32];
    for (int i = 0; i < 16; i++) saved[i] = (uint8_t)(0xA0 + i);
    ig_build_trampoline(tr, saved, 0x400000ULL);
    assert(memcmp(tr, saved, 16) == 0);
    assert(rd32(tr + 16) == 0x58000050u);
    assert(rd64(tr + 24) == 0x400000ULL);

    /* patch: save the original prologue, write the jump, leave the tail */
    uint8_t code[32], out[16], orig[16];
    for (int i = 0; i < 32; i++) code[i] = (uint8_t)i;
    memcpy(orig, code, 16);
    ig_patch(code, 0xDEADBEEFULL, out);
    assert(memcmp(out, orig, 16) == 0);
    assert(rd32(code) == 0x58000050u);
    assert(rd64(code + 8) == 0xDEADBEEFULL);
    for (int i = 16; i < 32; i++) assert(code[i] == (uint8_t)i);

    printf("test_input_guard: OK\n");
    return 0;
}
