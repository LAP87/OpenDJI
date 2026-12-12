/* LD_PRELOAD integration test for clip_poll.c on the host.
 *
 * Topology copied from the goggles: this program is dji_glasses/libapp_util
 * (it calls media_recorder_get_param through the PLT), libfake.so is
 * libMediaRecorderClient (the real function behind RTLD_NEXT), and
 * mod_clip_poll.so is the LD_PRELOAD. It proves the interposition binds, that
 * the mod is inert until init() (the loader's enable marker) arms it, and that
 * the answer is kept while analog.conf says mode=1.
 */
#include <dlfcn.h>
#include <stdint.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>

#include "../../api.h"

extern int fake_calls(void);
extern int media_recorder_get_param(void *handle, void *param);

static uint8_t q[0x200];

static int ask(void)
{
    memset(q, 0, sizeof q);
    const uint32_t head[2] = {0x10, 1};
    memcpy(q, head, sizeof head);
    return media_recorder_get_param((void *)0x1234, q);
}
#define CLIP(want) (!strcmp((char *)q + 0x54, want))

static int fails;
#define CHECK(c, what) do { if (!(c)) { fails++; printf("FAILED: %s\n", what); } } while (0)

int main(void)
{
    /* Before init(): preloaded but not enabled -> every call reaches the lib. */
    ask(); ask();
    CHECK(fake_calls() == 2, "inert until init() arms it");

    const odji_mod_t *(*entry)(void) =
        (const odji_mod_t *(*)(void))dlsym(RTLD_DEFAULT, "odji_mod_entry");
    const odji_mod_t *m = entry ? entry() : NULL;
    CHECK(m && m->init, "odji_mod_entry exported by the preload");
    if (!m || !m->init) return 1;
    CHECK(m->init() == 0, "init ok");

    /* Armed + analog (the script writes analog.conf mode=1) -> asked once. */
    int before = fake_calls();
    CHECK(ask() == 0 && CLIP("7.mov"), "first analog call reaches the service");
    CHECK(fake_calls() == before + 1, "and the service saw it");
    for (int i = 0; i < 5; i++)
        CHECK(ask() == 0 && CLIP("7.mov"), "answer kept");
    CHECK(fake_calls() == before + 1, "no further calls");

    /* Another query still passes through (mask 0x40). */
    memset(q, 0, sizeof q);
    const uint32_t other[2] = {0x40, 0};
    memcpy(q, other, sizeof other);
    media_recorder_get_param((void *)0x1234, q);
    CHECK(fake_calls() == before + 2, "other queries pass");

    if (m->exit) m->exit();
    printf(fails ? "%d failed\n" : "ok\n", fails);
    return fails != 0;
}
