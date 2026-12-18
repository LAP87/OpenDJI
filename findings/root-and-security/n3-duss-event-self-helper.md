# N3 — In-process `duss_event_send_self` for the `0x54/0x30` sink (offline helper)

**Status:** ⚠️ built offline; **live attempt 2026-12-14 hit a SELinux ptrace
wall** (see below). The `0x54/0x30` sink is registered on `dji_sys`
(`sys_platform_e1e_wm280_post_init` `0x116480`: `mov w1,#0x54`, `mov w2,#0x30`)
but the event is **self-host** `0x1c01`, which is not in the MB route table.
`duss_event_shell msg_send` calls `duss_event_send` (async router) and returns
`-1007` for self; `target_machine=0x0` returns `e0`; raw DUML `0x54/0x30`
returns `e0`. See [`n3-permaroot-hunt.md`](n3-permaroot-hunt.md) §7.

## Live result (2026-12-14)

- The freestanding static build **segfaults at `_start` on the device** (it runs
  under `qemu-aarch64`). The Android/NDK PIE build works:
  `aarch64-linux-android28-clang -O2 -DODJI_ANDROID -fPIE -pie`.
- `dji_services` cannot execute from `/data/local/tmp` or `/blackbox`
  (`shell_data_file`/`blackbox` exec denied), but **`/vendor/odji_patch_bl`
  executes** (`vendor_file:execute`), pushed with `tools/root/vendor_push.py`.
- `check` finds the right site: `site=0x702b63650c` from the `dji_sys` mapping
  `702b84a000-702b9f8000 r-xp 000be000 /system/lib64/libduml_frwk.so`.
  `/proc/sys/kernel/yama/ptrace_scope` does not exist, so the failure is not Yama.
- **`PTRACE_ATTACH` is denied by SELinux** from `dji_services` to `dji_sys`
  (same root, sibling service). `process_vm_writev`/`/proc/<pid>/mem` use the
  same check. The in-process patch is therefore blocked from the only domain
  that can see the service PID.
- Consequence: the `0x54/0x30` sink remains untriggerable from our host with
  this method; the `sys_perf` hooks remain the working perma-root. A future
  attempt needs a service-born process with ptrace permission (e.g. the sink
  script itself) or a policy change (not possible on dm-verity `/system`).
- Cleanup: helper removed from `/vendor`, `/blackbox/system`, and
  `/data/local/tmp`; `/vendor` is back to `ro`. The helper source stays as an
  offline artifact.

## What the helper does

`duss_event_send_self` (exported, `libduml_frwk.so @ 0x1962b0`) sends through the
**client's local msgq** instead of the router. The `00/89` shell runs inside
`dji_sys`, so its client is the right one; only the call instruction is wrong.
The `msg_send` path has a **direct** `bl` (not a PLT slot):

```
libduml_frwk.so 0x1a850c:  bl 0x1942e0   (duss_event_send)      0x97ffaf75
patch to:                   bl 0x1962b0   (duss_event_send_self) 0x97ffb769
```

`tools/root/odji_patch_bl.c` is a freestanding aarch64 binary (raw syscalls, no
libc) that:

1. finds `libduml_frwk.so`'s executable mapping in `/proc/<pid>/maps` and
   computes the runtime address of `0x1a850c`;
2. `PTRACE_ATTACH` + `PTRACE_PEEKTEXT`, and **refuses** unless the current word
   is the expected one (`0x97ffaf75` for patch, `0x97ffb769` for restore);
3. `PTRACE_POKETEXT` the new word and detaches.

Build (offline, no NDK):

```sh
clang --target=aarch64-linux-gnu -O2 -static -nostdlib \
      -fno-stack-protector -fno-builtin -Wl,-e,_start \
      -o /tmp/opencode/odji_patch_bl tools/root/odji_patch_bl.c
```

## Test plan (executed 2026-12-14; blocked at `PTRACE_ATTACH`)

Run the helper as **`dji_services`** via the proven `19/31` RCE, not `su:s0`
(the latter is denied ptrace on N3). `dji_services` cannot execute from
`/data/local/tmp` or `/blackbox`; install the Android PIE build as a flat
`/vendor` file with [`tools/root/vendor_push.py`](../../tools/root/vendor_push.py)
(the build command is in the header of
[`tools/root/odji_patch_bl.c`](../../tools/root/odji_patch_bl.c)).

```sh
# 0. install the Android/NDK PIE helper as a flat /vendor file
python3 tools/root/vendor_push.py --push mods/build/odji_patch_bl_android \
  /vendor/odji_patch_bl --yes --i-own-this-device

# 1. inspect
python3 tools/duml/exp_blackbox_rce.py \
  --cmd 'foo;/vendor/odji_patch_bl $(pidof dji_sys) check' --send --yes
# 2. patch
python3 tools/duml/exp_blackbox_rce.py \
  --cmd 'foo;/vendor/odji_patch_bl $(pidof dji_sys) patch' --send --yes
# 3. trigger: 00/89 msg_send with a 32-byte payload (session 1 at +0x14,
#    action 1 at +0x18); the call now reaches duss_event_send_self.
# 4. check /blackbox/system/system.log for "SWARM: upgrade control
#    session_id: 1, action_type: 1" and /data/local/tmp/md_upgrade_proof
#    (plant the marker zip first; see n3-permaroot-hunt.md §1).
# 5. restore
python3 tools/duml/exp_blackbox_rce.py \
  --cmd 'foo;/vendor/odji_patch_bl $(pidof dji_sys) restore' --send --yes
```

The 2026-12-14 attempt stopped at step 1: `check` resolved the site but
`PTRACE_ATTACH` was denied by SELinux (`dji_services` → `dji_sys`), so steps
2–5 were not reached.

## Risks / gates

- Patching `dji_sys` text is an in-process change; if the service dies, init
  restarts it or the unit needs a physical power-cycle (the `sys_perf` hooks
  re-root at cold boot; the recovery kit is in place).
- `PTRACE_ATTACH` was denied by SELinux on N3 fw 0900 (2026-12-14,
  `dji_services` → `dji_sys`; Yama is absent); the helper prints the failure and
  writes nothing.
- The helper is word-checked; a different library build is a hard error, not a
  blind write.
- `flock_redirect.so` (build from `tools/controllers/flock_redirect.c`) plus
  `tools/root/patch_dji_json.py` lets `duss_shell` initialise locally for
  debugging, but that is a **separate** client and does not solve the self-send;
  it is not the trigger path.
