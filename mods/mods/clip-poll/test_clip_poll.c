/* Host test for the clip-poll cache (x86-64, no device).
 *
 * Covers: cache hit, the 10 s pause rule, our 10 s freshness rule,
 * pass-through of every other query, another handle, a failed call,
 * analog off, and the analog.conf mode parser.
 */
#include <assert.h>
#include <stdio.h>
#include <string.h>

#define ODJI_CLIP_POLL_TEST 1
#include "clip_poll.c"

static int g_analog = 1;
int cp_analog(void) { return g_analog; }

/* A stand-in for libMediaRecorderServer: writes the path like the real one. */
static int g_asked;
static int g_answer;
static char g_clip[16] = "7.mov";
static int g_fail_after;

static int server(void *handle, void *param)
{
    (void)handle;
    g_asked++;
    if (g_fail_after && g_asked >= g_fail_after) return -1007; /* NO_RSRC */
    if (param && !g_answer) strcpy((char *)param + CP_PATH_OFF, g_clip);
    return g_answer;
}

static uint8_t q[0x200];
static int ask(uint32_t mask, uint32_t id, void *handle, int64_t ms)
{
    memset(q, 0, sizeof q);
    q[0x160] = 0xAA;                    /* canary: must survive a hit */
    memcpy(q, &mask, 4);
    memcpy(q + 4, &id, 4);
    return cp_ask(server, handle, q, ms);
}
#define CLIP(want) (!strcmp((char *)q + CP_PATH_OFF, want))
static int asked(void) { const int n = g_asked; g_asked = 0; return n; }

static void reset_cache(void)
{
    cp_begin_write();
    K.known = 0;
    cp_end_write();
}

static void test_parser(void)
{
    assert(cp_parse_mode("mode=1\nband=R\n") == 1);
    assert(cp_parse_mode("mode=0\n") == 0);
    assert(cp_parse_mode("mode = 1\n") == 1);
    assert(cp_parse_mode("  mode=2\n") == 2);
    assert(cp_parse_mode("xmode=1\n") == -1);
    assert(cp_parse_mode("mode=\n") == -1);
    assert(cp_parse_mode("band=R\nchannel=3\n") == -1);
    assert(cp_parse_mode("") == -1);
    assert(cp_parse_mode("mode=12\n") == 12);
}

static void test_rules(void)
{
    int a, b;
    void *h = &a, *h2 = &b;
    int64_t t = 0;

    /* analog off: every question reaches the service */
    g_analog = 0;
    ask(0x10, 1, h, t); ask(0x10, 1, h, t += 1000);
    assert(asked() == 2);

    /* analog on: the first one is asked, then the answer is kept */
    g_analog = 1;
    assert(ask(0x10, 1, h, t += 1000) == 0 && CLIP("7.mov") && asked() == 1);
    for (int i = 0; i < 9; i++) {       /* within the 10 s freshness window */
        assert(ask(0x10, 1, h, t += 1000) == 0 && CLIP("7.mov"));
        assert(q[0x160] == 0xAA);
    }
    assert(asked() == 0);

    /* other queries pass and leave the kept answer alone */
    ask(0x40, 0, h, t); ask(0x40, 1, h, t); ask(0x10, 0, h, t); ask(1, 1, h, t);
    ask(0x11, 1, h, t);                 /* combined mask: not this query */
    assert(asked() == 5);
    assert(ask(0x10, 1, h, t += 1000) == 0 && CLIP("7.mov") && asked() == 0);

    /* another handle: ask again, keep the new answer */
    strcpy(g_clip, "6.mov");
    assert(ask(0x10, 1, h2, t += 1000) == 0 && CLIP("6.mov") && asked() == 1);
    assert(ask(0x10, 1, h2, t += 1000) == 0 && asked() == 0);

    /* a pause longer than 10 s in the asking */
    strcpy(g_clip, "0.mov");
    assert(ask(0x10, 1, h2, t += CP_GAP_MS + 1) == 0 && CLIP("0.mov") && asked() == 1);

    /* our extra rule: continuous polling still re-asks every 10 s */
    int64_t base = t;
    strcpy(g_clip, "1.mov");
    for (int i = 0; i < CP_FRESH_MS / 1000; i++) {
        assert(ask(0x10, 1, h2, t += 1000) == 0 && asked() == 0);
    }
    assert(ask(0x10, 1, h2, t += 1000) == 0 && CLIP("1.mov") && asked() == 1);
    assert(t - base > CP_FRESH_MS);

    /* analog off clears it and passes */
    g_analog = 0;
    ask(0x10, 1, h2, t += 1000); ask(0x10, 1, h2, t += 1000);
    assert(asked() == 2);

    /* back in analog: the old answer is not reused */
    g_analog = 1;
    strcpy(g_clip, "2.mov");
    assert(ask(0x10, 1, h2, t += 1000) == 0 && CLIP("2.mov") && asked() == 1);

    /* a failure is not kept; the next success is (another handle forces the
     * real call, so the kept answer cannot hide the failure) */
    g_answer = -1007;
    assert(ask(0x10, 1, h, t += 1000) == -1007);
    assert(ask(0x10, 1, h, t += 1000) == -1007);
    assert(asked() == 2);
    g_answer = 0;
    assert(ask(0x10, 1, h, t += 1000) == 0 && asked() == 1);
    assert(ask(0x10, 1, h, t += 1000) == 0 && asked() == 0);

    /* a NULL param and a NULL handle are passed through, never cached */
    assert(cp_ask(server, h, NULL, t) == 0);
    reset_cache();
    assert(cp_ask(NULL, h, q, t) == -1);
}

int main(void)
{
    test_parser();
    test_rules();
    printf("ok\n");
    return 0;
}
