# mod_clip_poll — DJI's background-clip question, answered once in analog

While O4's background recorder is idle, `RecordManager::bgRecTask` in
`dji_glasses` asks the media service for the last background clip, sleeps 1 s
and asks again. The service keeps no answer: it opens every `.mov` in
`/mnt/media_rw/emulated` and runs `avformat_find_stream_info` on it to read the
length. In analog that recorder never starts, so the polling runs for the whole
flight at UI priority.

This mod defines `media_recorder_get_param` (exported by
`libMediaRecorderClient.so`, called through `libapp_util.so`'s PLT) and answers
exactly one query — **mask `0x10`, recorder id 1** — from the first successful
reply while ODJI analog is selected. Everything else forwards through
`dlsym(RTLD_NEXT, ...)`, including DJI's frame-rate and record-state calls.

Upstream reference: tinkerglass PR #139 (`mods/analog/clip_poll.c`), measured on
G3 01.00.1600: `dji_media_server` 9.2–9.4 % → 2.6–2.7 % of all four cores, idle
15.0–15.8 % → 22.1–24.0 %. Those numbers are theirs, not ours.

## Firmware 0900 evidence

| Where | What |
|---|---|
| `libapp_util.so` `RecordManager::bgRecTask` @ `0x19c2f0` | `param[0]=0x10, param[1]=1` (literal at `.rodata 0x1241d0`), `media_recorder_get_param(handle, param)` @ `0x19c558`, `sleep(1)` @ `0x19c520`, handle = `RecordManager+0x18` (created once) |
| `libapp_util.so` `RecordManager::init` @ `0x19be20` | the other two queries: mask `0x1` id `0` (normal) and mask `0x1` id `1` (background state) — passed through |
| `libMediaRecorderServer.so` `MediaBackgroundRecorderObj::getParameter` @ `0x2da00` | mask bit 4 → `getPlayBackUrl()`; answer `__strcpy_chk(param+0x54, url, 0x100)` |
| `MediaBackgroundRecorderObj::getPlayBackUrl` @ `0x2d200` | `opendir("/mnt/media_rw/emulated")`, skip dirs and `*.trinf`, per `.mov` → `getVideoFileDuriation` |
| `getVideoFileDuriation` @ `0x2cd60` | `avformat_open_input` + `avformat_find_stream_info` + `avformat_close_input` |

## Firmware G3 1600 evidence (static)

- `libMediaRecorderClient.so` (134,800 B) and `libMediaRecorderServer.so`
  (267,616 B) are **byte-identical** between G3 1400 and G3 1600, so the
  `+0x54`/`0x100` reply layout and the `media_recorder_get_param` export are
  unchanged.
- `libapp_util.so` 1600 still imports `media_recorder_get_param` via
  `R_AARCH64_JUMP_SLOT` (`@0x37e8a0`), and `RecordManager::bgRecTask`
  (`@0x23eefc` on 1600; `@0x19c2f0` on 1400) initializes the query struct
  from vaddr `0x316b50` (`DAT_00316b50`) = `0x0000000100000010`
  (`mask=0x10`, recorder id `1`) and calls the PLT with handle
  `RecordManager+0x18` (Ghidra `libapp_util.so` artifacts; 1400 literal was
  `.rodata 0x1241d0`).
- State paths honor `ODJI_STATE_DIR` and auto-detect G3
  `/data/local/odji`; manifest lists `devices = ["n3", "g3"]`.
- G3 1600 SD OS staging/hash verification passed live 2026-12-20; live UI
  runtime (`clip-poll.log` arming + `clip-poll.state` counters) is still
  pending/blocked after the first modded-UI start lost `G3SDADB`
  (`findings/mods-and-ui/g3-1600-mods-audit.md` §7).

## Safety rules

The kept answer is dropped and the service asked again when:

0. the mod is not enabled — `init()` is what arms the interposition, and the
   loader calls it only for a mod with an `enabled/<so>` marker; a preloaded but
   disabled copy is a pure pass-through;
1. `/data/local/tmp/odji/analog.conf` is absent or does not say `mode=1`;
2. the recorder handle differs;
3. more than 10 s passed since the last question (a pause in the polling);
4. the kept answer is more than 10 s old (**our addition** — with only rule 3,
   continuous 1 Hz polling refreshes the timer forever and a new O4 background
   clip would never be seen; one real query per 10 s still saves ~90 %);
5. the real call fails (nothing is kept).

Only the 8-byte head and the 256-byte path at `+0x54` are copied back; the rest
of the caller's `media_rec_param` is untouched. DJI asks only while the background
recorder is **idle** (`bgRecTask` takes the state-`3` branch and asks nothing while
it records), so a kept answer can only span the gap between recordings.

## Load it

Must be in `LD_PRELOAD` — a mod that is only `dlopen()`ed by the loader is not
in the lookup order of a PLT already bound to `libMediaRecorderClient.so`.

```sh
python3 mods/host/install_mods.py --probe      # read-only
# then enable it like any other mod (marker + preload), see mods/README.md
```

`init()` logs a warning to `clip-poll.log` when another object answers the
symbol first, and is also the arm switch: without the loader's enable marker the
mod stays a pure pass-through. `clip-poll.state` counts `hits=`, `fetches=` and
`passes=`.

## Test

```sh
sh mods/mods/clip-poll/test_host.sh
```

Host test (`test_clip_poll.c`) covers the hit, the pause rule, the freshness
rule, pass-through of every other query, another handle, a failure, analog off,
the `analog.conf` parser and that a hit writes only the head and the path.

`test_interpose.sh` builds the mod as an `LD_PRELOAD` beside a fake
`libMediaRecorderClient` and a driver that calls the symbol through the PLT,
exactly like `libapp_util.so`; it proves the binding, that the mod is inert until
`init()` arms it, and that one real call then serves the following ones.
