# N3 Local IPC Surface Beyond DUSS Abstract Sockets (T20)

**Target:** DJI Goggles N3 (`e3t_zv300`), firmware `01.00.0900` (build `PD1A.180720.031`,
`userdebug/test-keys`), 2026-12-19.
**Method:** read-only live enumeration from the adb root shell (`u:r:su:s0`, SELinux enforcing)
using only `ls`/`cat`/`readlink`/`getprop`; static analysis of the archived `zv300-0900`
`system.img`/`vendor.img`, the ramdisk `/init.rc` and `/init.devtmpfs.rc`, `/system/etc/init/*.rc`,
the extracted sepolicy CIL, and the pre-existing decompilation tree. **No writes, no connects, no
property toggles, no service start/stop, no reboot; no DUSS/DUML/TEE traffic was generated.**
**Evidence labels:** **[LIVE]** observed on the unit this session (2026-12-19);
**[REPLAY]** re-read of preserved 2026-12-19 live evidence (`/tmp/zv900/evidence/`);
**[STATIC]** offline image/binary/config/sepolicy analysis; **[HYPOTHESIS]** inference not
directly verified; **[EXTERNAL]** standard Android/D-Bus behaviour.

Companion findings: [n3-property-gated-daemons.md](n3-property-gated-daemons.md),
[n3-duss-raw-framing.md](n3-duss-raw-framing.md),
[n3-explore-duss-peers.md](n3-explore-duss-peers.md),
[ap-entry-surfaces.md](ap-entry-surfaces.md).

---

## 0. Executive summary

1. **[LIVE/STATIC]** The live `/proc/net/unix` table contains **96 Unix sockets**: 34 named
   entries (28 unique names) and 62 unnamed entries. Beyond the 15 `@/duss/mb/<peer>` abstraction
   sockets, the named surface is: 12 file-backed `/dev/socket/*` endpoints, `/dev/wlm_shm_sync`,
   `@/duss/wlm_fmsg_forward`, and `@jdwp-control`. `/dev/socket/dbus` is absent; `hbl.dbus_service`
   and `init.svc.dbus` are unset **[LIVE]**.
2. **[LIVE/STATIC]** `/proc/sysvipc/shm` exposes **two SysV shared-memory segments with mode
   `0666`, uid/gid `0/0`, fixed keys `0xDA000000` (4,208,640 B, 15 attachments) and
   `0xDA000101` (288 B, 4 attachments)**, both created by PID 306. **[REPLAY/STATIC]** PID 306 is
   `dji_sdrs_agent` (domain `dji_services`); the segments are the DUSS framework's `mb_diag`
   diagnostic ring and `bb_tag_check` blackbox state.
3. **[STATIC/HYPOTHESIS]** The `dji_wlm` daemon owns two non-DUSS IPC artifacts configured in
   `/system/etc/wlm_cfg.json:457-465`: a shared file `/dev/wlm_shm_XXXXXXXXX` (1024 B, created
   with `open(..., 0666)`, `mmap(MAP_SHARED)`) and an abstract/file socket `/dev/wlm_shm_sync`
   (`AF_UNIX`, `SOCK_DGRAM`). Clients send an 18-byte `0xbeef` notification header
   (`magic,pid,tid,offset,len` + payload); the server checks only the magic and does not check
   sender credentials. Live `ls` confirms `/dev/wlm_shm_XXXXXXXXX` and `/dev/wlm_shm_sync` exist
   (`EACCES`), while literal `/dev/wlm_shm` is `ENOENT` **[LIVE]**.
4. **[LIVE/STATIC]** `/tmp` holds two EW-Platform command files (`/tmp/ewplatform-cmd-dji_glasses`,
   `/tmp/ewplatform-cmd-dji_arhome`), `/tmp/event_track_server_inited_flag`, `/tmp/dji_sys_pid`,
   `/tmp/latest_flight` (all `EACCES` to `su`), and `/tmp/init_part_done`
   (`shell_tmpfs`, 0600, readable content `current slot 2`). The EW command files are created
   with `open(O_WRONLY|O_CREAT, 0600)` and watched with `inotify`; modification triggers
   `DispAgent::dumpOnScreenFrame()` rather than parsing commands **[STATIC]**.
5. **[LIVE/STATIC]** `/dev/binder` (10:104), `/dev/hwbinder` (10:103) and `/dev/vndbinder`
   (10:102) exist and are `chmod 666`; `servicemanager` is running, while
   `hwservicemanager`/`vndservicemanager` are absent from live properties. Static Binder
   registrations include `SysModeManagerService` (`dji_sys`, default service type),
   `dji.audioservice` (`dji_audio`), `media_binder` (`dji_media_server`) and
   `dji.media.player` (`dji_media_player`), all typed `dji_service`.
6. **[LIVE/STATIC]** The root D-Bus daemon is **not running** and is statically non-functional
   as shipped: `/system/etc/dbus.conf` is absent live and in both images, there are no D-Bus
   service directories or libdbus consumers, `/system/bin/dbus-daemon` has no `file_contexts`
   executable label or domain transition, and no `dbus` type exists in the shipped policy. The
   `hbl.dbus_service` property falls through to `default_prop` (`plat_property_contexts:94`),
   which `su` cannot set (`plat_sepolicy.cil:10820-10832`).
7. **[STATIC/HYPOTHESIS]** `su:s0` is heavily restricted on this IPC surface even though it is
   uid 0: live `ls` calls on `/dev`, `/dev/socket/*`, `/dev/wlm_shm*` and the `/tmp` daemon files
   return `EACCES`; policy gives `su` no `shm` access, no `unix_dgram_socket sendto` to
   `dji_domain` sockets, and no Binder `call` to DJI service process domains. In contrast, the
   vendor policy grants the `shell` domain broad `unix_dgram_socket {sendto accept}` to all
   `dji_domain` sockets and full `shm` access to `dji_services` segments
   (`vendor_sepolicy.cil:2113,2263`). A shell-domain process such as the live
   `coredump_monitor`/`usb_bulk_raw*` would therefore have IPC reach that `su` lacks.

---

## 1. Live endpoint inventory (2026-12-19, N3 fw 0900)

### 1.1 Device state

- **[LIVE]** `ro.product.device=e3t_zv300`; `ro.build.display.id=e3t_zv300-userdebug 9
  PD1A.180720.031 29024 test-keys`; `ro.boot.selinux=enforcing`; `ro.boot.slot_suffix=2`;
  `service.adb.root=1`; `ro.debuggable=1`; `ro.secure=1`.
- **[LIVE]** adb shell identity: `uid=0(root) gid=0(root) ... context=u:r:su:s0`. The
  `su:s0` shell context is explained by the adbd service definition:
  `service adbd /system/bin/adbd --root_seclabel=u:r:su:s0` with `seclabel u:r:adbd:s0`
  (`/system/etc/init/init.e3t.usb.rc:1-5`).
- **[LIVE]** At capture time `dji.sec_service=1` and `init.svc.dji_sec=running` (left in that
  state by earlier work); `hbl.dbus_service` and `init.svc.dbus` are empty. `init.svc.servicemanager`
  is `running`; `init.svc.vold`, `netd`, `logd`, `tombstoned`, all listed `dji_*` daemons except
  `dji_network`, and `vendor.configstore-hal` are `running`. No `init.svc.hwservicemanager`,
  `vndservicemanager` or `zygote` property is present.

### 1.2 `/proc/net/unix` snapshot

**[LIVE]** `/proc/net/unix` (2026-12-19) has 96 rows (header excluded):

| Category | Count | Details |
|---|---:|---|
| Total Unix sockets | 96 | 58 in state `01` (bound/listening), 38 in state `03` (connected) |
| By type | 46 DGRAM (`0002`), 35 STREAM (`0001`), 15 SEQPACKET (`0005`) | — |
| Named entries | 34 | 28 unique names (table below) |
| Unnamed entries | 62 | Not attributable from `su` (no `/proc/<pid>/fd` access; see gaps) |

Named endpoints in the live table:

- **DUSS message bus (15):** `@/duss/mb/0x0`, `0x500`, `0x1704`, `0x1c00`, `0x1c01`, `0x1c02`,
  `0x1c04`, `0x1c05`, `0x1c06`, `0x1c07`, `0x1d02`, `0x1f00`, `0xe03`, `0xe04`, `0xe07`
  (all DGRAM, state 01; owners/handlers in [n3-explore-duss-peers.md](n3-explore-duss-peers.md)).
- **Other abstract endpoints (2):** `@/duss/wlm_fmsg_forward` (DGRAM, state 01, inode 12814),
  `@jdwp-control` (SEQPACKET, state 01, inode 38857).
- **File endpoints (17):** `/dev/socket/logd` (STREAM, inode 2430), `/dev/socket/logdr`
  (SEQPACKET: listener inode 2435 + 3 accepted inodes 1019/1020/11315), `/dev/socket/logdw`
  (DGRAM, inode 2438, refcount 0x1B), `/dev/socket/vold` (STREAM: listener inode 3492 +
  accepted inode 12819), `/dev/socket/netd` (3522), `/dev/socket/dnsproxyd` (3527),
  `/dev/socket/mdns` (3530), `/dev/socket/fwmarkd` (3533), `/dev/socket/tombstoned_crash`
  (4055), `/dev/socket/tombstoned_intercept` (4060), `/dev/socket/tombstoned_java_trace`
  (4063), `/dev/socket/property_service` (1254) — all STREAM/SEQPACKET state 01 — plus
  `/dev/wlm_shm_sync` (DGRAM, inode 9839).

`/proc/net/unix_dji_extend` also exists and was readable **[LIVE]**. It contains the same 96
rows with two extra columns (`Rcv_Qlen Max_backlog`) and no additional endpoints; the path is
referenced by `libduml_frwk.so` (`decomp/libduml_frwk.so.c:58620-58667`).

### 1.3 SysV IPC, mounts, shared-memory devices

- **[LIVE]** `/proc/sysvipc/shm` has two rows; `/proc/sysvipc/msg` and `/proc/sysvipc/sem` are
  empty. Details in §4.
- **[LIVE]** `/proc/mounts`: `devtmpfs /dev`, `tmpfs /tmp` (32 MB), no `/dev/shm`, no `/run` or
  `/var/run` (both `ENOENT`).
- **[LIVE]** `/sys/class/misc/<name>/dev`:
  `binder=10:104`, `hwbinder=10:103`, `vndbinder=10:102`, `ashmem=10:109`, `ion=10:127`.
  `uevent` for the three binders confirms `DEVNAME=binder|hwbinder|vndbinder`.
- **[LIVE]** Access failures from `su:s0`: `ls -laZ /dev` → `Permission denied`;
  `ls -laZ /dev/socket/` lists `.`/`..` (dir label `socket_device`) and returns
  `Permission denied` for every socket entry; `ls -laZ /dev/wlm_shm_sync` and
  `ls -laZ /dev/wlm_shm_XXXXXXXXX` → `Permission denied`; `ls -laZ /sys/kernel/debug/binder` and
  `cat /sys/kernel/debug/binder/state` → `Permission denied`; `/proc/misc` → `Permission denied`;
  `cat /proc/306/cmdline` → `Permission denied`.
- **[LIVE]** `/dev/wlm_shm` → `No such file or directory`; `/dev/socket/dbus` → `No such file or
  directory`; `/system/etc/dbus.conf` → `No such file or directory`.

---

## 2. File-backed Unix sockets and `/dev/socket` owners

Socket modes/users come from the init rc definitions **[STATIC]**; live `ls` cannot read
child attributes from `su` **[LIVE]** (`EACCES`). `plat_file_contexts` labels are from
`/system/etc/selinux/plat_file_contexts`.

| Path | Type / mode / owner (rc) | Service & process domain | SELinux label (source) | Live | Reachability / notes |
|---|---|---|---|---|---|
| `/dev/socket/logd` | STREAM `0666 logd:logd` (`logd.rc:2`) | `logd` (PID 305, domain `logd`) | `logd_socket` (`plat_file_contexts:285`) | present, inode 2430 | `su` has no `unix_stream_socket connectto` to `logd`; not reachable from `su` by policy |
| `/dev/socket/logdr` | SEQPACKET `0666 logd:logd` (`logd.rc:3`) | `logd` | `logdr_socket` (`:295`) | listener + 3 accepted | same; `su` lacks connect |
| `/dev/socket/logdw` | DGRAM+passcred `0222 logd:logd` (`logd.rc:4`) | `logd` | `logdw_socket` (`:296`) | present, refcount 0x1B | world-writable DAC, but SELinux `unix_dgram_socket sendto` not granted to `su` |
| `/dev/socket/vold` | STREAM `0660 root:mount` (`vold.rc:5`) | `vold` (PID 310, domain `vold`) | no `/dev/socket/vold` entry in extracted file_contexts; wildcard `/dev/socket(/.*)?` → `socket_device` (`plat_file_contexts:77`) [STATIC/HYPOTHESIS] | listener + accepted | `su` lacks `connectto` to `vold`; prior finding notes vold `attach_pc` etc are not reachable from stock host (`ap-entry-surfaces.md:122-123`) |
| `/dev/socket/netd` | STREAM `0660 root:system` (`init.rc:530-535`; duplicate `netd.rc` ignored per `kmsg2.log:942`) | `netd` (PID 319, domain `netd`) | `netd_socket` (`plat_file_contexts:283`) | present, inode 3522 | `su` lacks connectto |
| `/dev/socket/dnsproxyd` | STREAM `0660 root:inet` (`init.rc:533`) | `netd` | `dnsproxyd_socket` (`:346`) | present, inode 3527 | `su` lacks connectto |
| `/dev/socket/mdns` | STREAM `0660 root:system` (`init.rc:534`) | `netd` | `mdns_socket` (`:281`) | present, inode 3530 | `su` lacks connectto |
| `/dev/socket/fwmarkd` | STREAM `0660 root:system` (`init.rc:535`; `netd.rc:6` says `root:inet` but is the ignored duplicate) | `netd` | `fwmarkd_socket` (`:325`) | present, inode 3533 | `su` lacks connectto |
| `/dev/socket/tombstoned_crash` | SEQPACKET `0666 system:system` (`tombstoned.rc:8`) | `tombstoned` (PID 707, user `tombstoned`) | `tombstoned_crash_socket` (`:406`) | present, inode 4055 | `su` lacks connectto |
| `/dev/socket/tombstoned_intercept` | SEQPACKET `0666 system:system` (`tombstoned.rc:9`) | `tombstoned` | `tombstoned_intercept_socket` (`:414`) | present, inode 4060 | same |
| `/dev/socket/tombstoned_java_trace` | SEQPACKET `0666 system:system` (`tombstoned.rc:10`) | `tombstoned` | `tombstoned_java_trace_socket` (`:416`) | present, inode 4063 | same |
| `/dev/socket/property_service` | STREAM; created by init (not in `socket` rc line) | `init` property service | `property_socket` (`:407`) | present, inode 1254 | `su` allowed `sock_file {write lock append map open}` and `init unix_stream_socket connectto` (`plat_sepolicy.cil:10755,10818-10831`); `setprop dji.*` works live per [n3-property-gated-daemons.md](n3-property-gated-daemons.md) |
| `/dev/socket/dbus` | STREAM `0660 root:root` (`dbus.rc:3`) if started | `dbus` service (never observed running) | no explicit entry; wildcard `/dev/socket(/.*)?` → `socket_device` (`plat_file_contexts:77`) | **absent** (`ENOENT` live, no row in `/proc/net/unix`) | see §9 |
| `/dev/wlm_shm_sync` | DGRAM file socket; no rc entry (created by `dji_wlm` at runtime) | `dji_wlm` (PID 922 from replay logs; domain `dji_wlm`, file context `vendor_file_contexts:91`, transition `vendor_sepolicy.cil:1803`) | no file_contexts entry; parent `/dev` is `device` via `fsuse trans devtmpfs device` (`plat_sepolicy.cil:68`) → **likely `device`** [HYPOTHESIS] | present, inode 9839, DGRAM state 01; `ls` EACCES | see §5 |

**[LIVE]** Directory contexts observed with `ls -ldZ`: `/dev` = `u:object_r:device:s0`,
`/dev/socket` = `u:object_r:socket_device:s0`, `/tmp` = `u:object_r:tmpfs:s0`.

---

## 3. Abstract Unix sockets outside `@/duss/mb/*`

### 3.1 DUSS message-bus endpoints (summary only)

**[LIVE/REPLAY]** 15 `@/duss/mb/<peer-id>` DGRAM sockets were present (including `0x1c04`
because `dji.sec_service=1` was left set). Ownership, handler tables and reachability are mapped
in [n3-explore-duss-peers.md](n3-explore-duss-peers.md). Raw `sendto()` from `su:s0` to
`@/duss/mb/0x1c04` is blocked with `EACCES` **[REPLAY, recorded live in
n3-duss-raw-framing.md §5]**; this matches the absence of an `allow su dji_domain
unix_dgram_socket sendto` rule (`plat_sepolicy.cil:5776-5781` only grants `su` permissions on its
own sockets and `domain → su`, not `su → dji_domain`).

### 3.2 `@/duss/wlm_fmsg_forward` — `dji_wlm`

- **[LIVE]** Present as abstract DGRAM socket, state 01, inode 12814.
- **[STATIC]** Created by `wlm_msg_forward_init` (`hardware/dji/service/wl_manager/modules/dev_mgr/dev_node/msg_consumer/wlm_msg_consumer_comm.c`,
  decompiled in `decomp/dji_wlm.c:34440-34565`): `socket(1, 2, 0)` (`AF_UNIX`, `SOCK_DGRAM`),
  `unlink`, `bind` to abstract name `@/duss/wlm_fmsg_forward`, and `setsockopt(SO_SNDBUF,
  0x80000)`. The name is not one of the host-id `@/duss/mb/0x...` router endpoints; it is a
  WLM-specific FMSG forwarding endpoint.
- **[STATIC/HYPOTHESIS]** Because it is created by a `dji_wlm` task, its socket SID is the
  creator domain `dji_wlm`; policy grants `dji_domain → dji_domain` and `shell_28_0 → dji_domain`
  `unix_dgram_socket {sendto accept}` (`vendor_sepolicy.cil:2113` and the per-domain rules
  e.g. `:1140,:1245,:1338`), but no rule grants `su` sendto to `dji_domain`. Message payload format
  was not decoded.

### 3.3 `@jdwp-control` — `adbd`

- **[LIVE]** Present as abstract SEQPACKET socket, state 01, inode 38857.
- **[STATIC]** `system/bin/adbd` contains the string `jdwp-control` and JDWP service code
  (`system/core/adb/jdwp_service.cpp`, strings “weird accept() failed on jdwp control socket”,
  “sending new file descriptor to JDWP ...”). The adbd service runs in domain `adbd` with
  `--root_seclabel=u:r:su:s0` (`init.e3t.usb.rc:1-5`), which explains the `su:s0` adb shell.
- **[STATIC]** No `file_contexts` or sepolicy entry mentions `jdwp` (grep of
  `plat_file_contexts`, `vendor_file_contexts`, `plat_sepolicy.cil`, `vendor_sepolicy.cil`).
  The abstract socket therefore has the creator process label `adbd` **[HYPOTHESIS/STANDARD
  SELINUX BEHAVIOUR]**. It is used by adbd to pass file descriptors to debuggable processes; not
  probed.

### 3.4 Unnamed sockets

**[LIVE]** 62 of the 96 entries have no path (38 connected/state 03, plus unnamed state 01).
They are not attributable from `su:s0`: `/proc` is mounted `hidepid=2` and `cat /proc/306/...`
is denied; `ps` output from `su` omits the `dji_services` processes (see
[n3-property-gated-daemons.md](n3-property-gated-daemons.md)). Likely internal connections of
logd/vold/netd/adbd/DJI daemons, but unverified — listed as a gap.

---

## 4. SysV shared memory (`/proc/sysvipc/shm`)

### 4.1 Live table

**[LIVE]** `/proc/sysvipc/shm` (2026-12-19):

| key (signed) | key (hex) | shmid | perms | size | cpid | lpid | nattch | uid/gid | cuid/cgid | rss |
|---:|---|---:|---:|---:|---:|---:|---:|---|---|---:|
| `-637534208` | `0xDA000000` | 0 | `666` | `4,208,640` (`0x403800`) | 306 | 2750 | 15 | 0/0 | 0/0 | 4,210,688 |
| `-637533951` | `0xDA000101` | 1 | `666` | `288` (`0x120`) | 306 | 941 | 4 | 0/0 | 0/0 | 4,096 |

`/proc/sysvipc/msg` and `/proc/sysvipc/sem` are empty **[LIVE]**.

### 4.2 Creator identification

- **[REPLAY]** `/tmp/zv900/evidence/kmsg2.log` shows `logd` child PID 305 at `0.872704`
  (line 961), `init: starting service 'dji_sdrs_agent'` at `0.876155` (line 975), and
  `watchdogd` PID 307 at `0.975765` (line 996). A `T306` log line at `1.585043` names the
  process `dji_sdrs_agent` (`enter dji_sdrs_agent main()`, line 1058).
- **[STATIC]** `/init.rc:54-57,602-605` starts `dji_sdrs_agent` in `early-init-normal` and
  assigns `seclabel u:r:dji_services:s0`; `vendor_file_contexts:123` maps
  `/system/bin/dji_sdrs_agent` to `dji_services_exec`.
- **[STATIC]** `dji_sdrs_agent` links `libduml_frwk.so`/`libduml_osal.so`/`libwlm.so` and
  imports `duss_event_create_client`/`duss_event_start_client` (readelf/strings), making it the
  first DUSS client to initialize the shared framework state. Therefore PID 306 =
  `dji_sdrs_agent` in domain `dji_services`, and the two SysV segments carry the `dji_services`
  creator label **[STATIC/HYPOTHESIS]** (kernel SysV IPC inheritance from creating task SID).

### 4.3 Segment 0 — `mb_diag` (key `0xDA000000`)

- **[STATIC]** `libduml_frwk.so` `mb_diag_init_client @ 0x229120` calls
  `mb_diag_shm_create @ 0x2286d0` (`decomp/libduml_frwk.so.c:64708-64960` and `:65580-65622`).
  It builds a parameter block at stack `local_140 = 0xda000000`, with the name string from
  rodata `"mb_diag"` (binary string at file offset `123846`), computes size
  `util_lfq_cal_buffer_size(0x4000, ...) + 0x2800` = `0x403800`, and calls:
  `shmget(key, size, 0x7b6)` → `0x7b6 = IPC_CREAT|IPC_EXCL|0666`; on `EEXIST` falls back to
  `shmget(key, size, 0x1b6)` (`0666`) and `shmat`.
- **[STATIC]** `mb_diag_record_message @ 0x22a980` (`decomp/libduml_frwk.so.c:66155-66320`)
  records DUSS message-bus metadata (source/target machine/host, message id/sequence/attr, length,
  flags, timestamp, caller info) into the shared LFQ/diagnostic structure under a process-shared
  pthread mutex; it also contains shared counters and pointers. It does not copy the whole
  message payload in this function, but the shared structure is writable by any attaching
  process.
- **[LIVE]** 15 attachments; `uid=gid=0`, mode `0666`.
- **[STATIC]** Policy: `allow dji_domain dji_services shm {getattr read write associate unix_read
  unix_write}` (`vendor_sepolicy.cil:1211`) lets every DJI domain attach/read/write the segment;
  self-create rules exist for `dji_sec`, `dji_amt`, `dji_services`, `dji_upgrade`,
  `start_dji_camera` (`vendor_sepolicy.cil:1348,1404,1412,1416,1420`).
- **[LIVE/STATIC]** `su` has **no** `shm` or `ipc` allow at all (grep of `allow su` in
  `plat_sepolicy.cil`/`vendor_sepolicy.cil`), so despite mode `0666`, `shmat()` from `su`
  should be denied by SELinux (not tested; no attach attempted).

### 4.4 Segment 1 — `bb_tag_check` (key `0xDA000101`)

- **[STATIC]** `libduml_frwk.so` `duss_bb_init_shm @ 0x32f110` (`decomp/libduml_frwk.so.c:232911-233830`)
  builds key `0xda000101`, name rodata `"bb_tag_check"` (binary string at file offset `610009`),
  size `0x120` (288), and calls `duss_osal_shm_create @ 0x10e230`
  (`decomp/libduml_osal.so.c:3350-3620`, same `shmget(...,0x7b6)`/`0x1b6` + `shmat` logic).
  The code initializes/clears a set of shared tag-check fields/counters (`bb_core.c`,
  `hardware/dji/duml/framework/bb-dls/bb_core.c`). It is the blackbox tag-check shared state.
- **[LIVE]** 4 attachments; `uid=gid=0`, mode `0666`.
- **[STATIC]** Same `dji_domain`/`dji_services` shm permissions as segment 0; `shell` has full
  `shm` control of `dji_services` segments (`vendor_sepolicy.cil:2263` includes `create destroy
  getattr setattr read write associate unix_read unix_write`). `su` has none.

**Risk:** both segments use fixed, predictable keys and world-RW DAC permissions; SELinux is the
only boundary. Any process in a `dji_domain` can read/modify the 4 MB diagnostic ring or 288 B
blackbox tag-check state; `shell` domain can additionally `destroy`/`setattr` them. A leaked or
corrupted `mb_diag` shared structure could disclose DUSS metadata across 15 peer processes or
corrupt framework state. No content dump was attempted (requires `shmat`, outside the read-only
command set and denied to `su`).

---

## 5. `/dev/wlm_shm_sync` and the WLM share-info shared memory

### 5.1 Configuration

**[STATIC]** `/system/etc/wlm_cfg.json:457-465`:

```json
"share_info": {
    "enable":         1,
    "channel":        "shm",
    "shm_file":       "/dev/wlm_shm",
    "shm_size_bytes": 1024,
    "shm_key":        123,
    "shm_sync":       "socket",
    "socket_path":    "/dev/wlm_shm_sync"
}
```

The `dev_mid` block (`wlm_cfg.json:222-231`) configures `"shm_file":
"/tmp/wlm_mid_share_memory"`, `shm_size: 3096`, but `"mid_enable": 0`; that file is not present in
the live `/tmp` listing. `shm_key: 123` is not parsed by `wlm_parse_share_info_config` (it reads
`enable`, `channel`, `sync_on`, `shm_sync`, `socket_path`, `shm_file`, `shm_size_bytes` only;
`decomp/libwlm.so.c:20110-20348`), and no SysV key `123` exists in `/proc/sysvipc/shm`.

### 5.2 Shared file `/dev/wlm_shm_XXXXXXXXX`

- **[STATIC]** `libwlm.so` `wlm_share_info_shm_mmap_init @ 0x1483b0`
  (`decomp/libwlm.so.c:24803-25015`; source `hardware/dji/common/lib/lib_wlm/libwlm/share/wlm_shm_mmap.c`)
  formats the path as `snprintf(buf, 100, "%s_XXXXXXXXX", shm_file)` — the literal format string
  `%s_XXXXXXXXX` is present in `libwlm.so` — then calls
  `open(buf, 0x80042, 0x1b6)`: `0x80042` = `O_RDWR|O_CREAT|O_CLOEXEC`, mode `0666`; `ftruncate(fd,
  1024)`; `mmap(NULL, 1024, PROT_READ|PROT_WRITE, MAP_SHARED, fd, 0)`. `wlm_share_info_init`
  (`@0x141a00`, lines 20672-20865) calls this for the `shm` channel and initializes a shared
  header containing a process-shared pthread mutex + condvar, record table/bitmap, and fields
  at offsets described by the decomp (`wlm_share_info.c`).
- **[LIVE]** `ls -laZ /dev/wlm_shm_XXXXXXXXX` returns `Permission denied` (path exists but
  `su` lacks getattr/search), while `ls -laZ /dev/wlm_shm` returns `No such file or directory`.
  This confirms the suffixed path is the live file name.
- **[STATIC/HYPOTHESIS]** Owner is root (dji_wlm runs as root; `/init.rc:555-558`), mode is
  `0666 & ~umask` (exact umask not observable through `su`), and the SELinux label is expected
  to be `device` because `/dev` is devtmpfs with root type `device` (`plat_sepolicy.cil:68`)
  and there is no `typetransition` for `dji_wlm` on `devtmpfs`. The only `dji_wlm` file type
  transition is `typetransition dji_wlm tmpfs file dji_wlm_tmpfs` (`vendor_sepolicy.cil:1804`),
  which applies to `tmpfs` directories such as `/tmp`, not `/dev`.
- **[STATIC]** Policy grants `dji_wlm` create/read/write/open on `device_28_0` files
  (`vendor_sepolicy.cil:1790`), and several other DJI domains read/write `device_28_0` files:
  `dji_amt` (`:1153`), `dji_gfsk_agent` (`:1230`), `dji_sec` (`:1346`), `dji_services`
  (`:1422,1432`), `dji_upgrade` (`:1757`). `shell_28_0` also has `device_28_0 file` access
  (`:2262`). `su` has only `device chr_file` access (`plat_sepolicy.cil:10788`), no directory
  read/search on `device` and no `device file` allow, consistent with the live `ls` denial.

### 5.3 Socket `/dev/wlm_shm_sync`

- **[LIVE]** `/dev/wlm_shm_sync` appears in `/proc/net/unix` as a DGRAM (`0002`) socket in
  state `01` (bound), inode 9839; `ls` from `su` returns `Permission denied`.
- **[STATIC]** Server side: `dji_wlm` `wlm_master_ic_task_v1 @ 0x1a04b0`
  (`decomp/dji_wlm.c:22201-22540`, source
  `hardware/dji/service/wl_manager/modules/data_sync/master/wlm_ds_master.c`) is started by
  `wlm_ds_master_start` when `shm_sync` option == 1 (socket), matching
  `wlm_cfg.json` `"shm_sync": "socket"` (option index 1). It calls `socket(1, 2, 0)`,
  `unlink(path)`, `bind()` to the path from the share-info config (`/dev/wlm_shm_sync`), and
  `recvfrom()` in a loop. No `chmod` call is present; socket file mode therefore follows
  `bind()` default `0777 & ~umask` **[HYPOTHESIS]** (not stat-able from `su`). Its label is
  expected to be `device` for the same devtmpfs/parent-type reason (no `file_contexts` entry;
  grep for `wlm_shm` in `plat_file_contexts`/`vendor_file_contexts` is empty).
- **[STATIC]** Policy for `/dev/wlm_shm_sync` path access: `dji_wlm` has full `sock_file`
  access on `device_28_0` (`vendor_sepolicy.cil:1791`, including `create unlink bind`-related
  `write/open` permissions); `dji_services` has `device_28_0 sock_file {write create setattr
  unlink}` (`:1702`). `dji_domain → dji_domain` `unix_dgram_socket sendto` rules let DJI peers
  send to sockets created by `dji_wlm` (`vendor_sepolicy.cil:1140,1245,1338,1498,1728,1747,
  1792,1861,...`); `shell_28_0 → dji_domain` allows `{accept sendto}` (`:2113`). `su` has no
  sendto allow to `dji_domain` and no `device sock_file`/dir access.
- **[STATIC] Protocol** (`libwlm.so` `wlm_sync_write_modify_data @ 0x144c60` and inlined
  `wlm_sync_write_socket`, `decomp/libwlm.so.c:22725-22850`; server in `dji_wlm.c:22400-22530`):
  - Client side (`libwlm`, any process that initializes share-info, including `dji_wlm` itself
    and processes importing `wlm_share_info_*` such as `dji_gfsk_agent`, which imports
    `wlm_share_info_peek`): on each write (`wlm_share_info_write_byte` → store into mapped
    shared file + `wlm_sync_write_modify_data`), if sync flag requires socket notification it
    sends a datagram to `/dev/wlm_shm_sync` with `sendto(fd, buf, len+0x12, 0x40, ...)`;
    `0x40 = MSG_DONTWAIT`. No `bind()` or credential exchange is performed by the client.
  - 18-byte (`0x12`) header prepended:
    | Offset | Size | Field | Source |
    |---:|---:|---|---|
    | 0 | 2 | magic `0xbeef` (u16) | `local_440 = 0xbeef` |
    | 2 | 4 | `caller_pid` (u32) | `getpid()` |
    | 6 | 4 | `caller_tid` (u32) | `syscall(0xb2)` (`gettid`) |
    | 10 | 4 | `offset` (u32) | record offset (`param_3`) |
    | 14 | 4 | `len` (u32) | payload length (`param_2`) |
    | 18 | `len` | payload bytes | `memcpy(auStack_42e, param_4, len)` |
  - Server side (`wlm_master_ic_task_v1`): `recvfrom(..., 1000, 0x3ea, ...)`; it checks only that
    the first u16 is `0xbeef` (error log if not), then reads `caller_pid/tid/offset/len`
    directly from the packet. It maps `offset` to a sync field with switch cases `0x00`,
    `0x20`, `0xe9`, `0xf4`, `0xf7`, `0x13d` (builds `sync_msg_v2`), then forwards a
    `libwlm_channel_send` sync message to the SDR slave route(s). **No `SO_PEERCRED`, PID check
    or caller authentication is performed**; the PID/TID fields are informational/logged.
    `len` is used to size/copy payload into the outgoing sync message; bounds are not
    independently revalidated against the fixed 1024-byte shared object beyond the receive
    buffer limit.
  - `dji_wlm` also has a legacy/shm-only path `wlm_master_ic_task_v0 @ 0x19fe00`
    (`dji_wlm.c:21858-21980`) and `wlm_shm_sync_task @ 0x1a00e0` (`:21984-22190`) that read the
    shared record table directly when the sync option is 0; live config uses option 1 (socket).
- **[STATIC]** `wlm_share_info_init` is called by `dji_wlm` during early WLM initialization
  (`decomp/dji_wlm.c:2272-2275`), which creates/maps the shared file. Live system.log from
  14:43 onwards shows repeated `wlm_share_info-------size-[32]...` dumps from PID 922
  (`dji_wlm`) **[REPLAY]**, consistent with active share-info shared memory.

**Risk / value:** the `/dev/wlm_shm_sync` datagram path is an unauthenticated (magic-only) local
trigger into WLM master sync logic and the SDR slave forwarding path; the shared file holds
mutable WLM routing/bandwidth/link-mode state mapped read/write by every share-info user. The
practical boundary is SELinux: `su:s0` is denied (`EACCES` on stat; no policy allow), while
`dji_domain` and `shell` policy grants are broad. Any compromised process in one of those
domains could tamper with WLM state or inject sync notifications.

---

## 6. Other `/tmp` IPC/state artifacts

**[LIVE]** `ls -laZ /tmp` on 2026-12-19 shows the following entries. `su` can readdir `/tmp`
(`tmpfs` dir), can stat `/tmp/init_part_done` (`shell_tmpfs`, mode `0600`, content
`current slot 2`), and gets `Permission denied` on the other five entries:

| Path | Live stat | Creator (static) | Purpose / permissions | Label / policy |
|---|---|---|---|---|
| `/tmp/ewplatform-cmd-dji_glasses` | EACCES | `dji_glasses` (runs in `dji_services` domain: `vendor_file_contexts:107`) via `libewplatform_unity.so` | `EW_PLATFORM::CommandListener::start @ 0x1f960`: `prctl(PR_GET_NAME)` builds `"/tmp/ewplatform-cmd-"+comm` (rodata string), `open(path, 0x41, 0x180)` = `O_WRONLY|O_CREAT`, mode `0600`; `loop @ 0x1f3d0` sets `inotify_add_watch(..., IN_MODIFY=2)`; on modification (rate-limited ≥ 0x12d units) calls attached `DispAgent::dumpOnScreenFrame()`. Does **not** parse file content. | `dji_services_tmpfs` via `typetransition dji_services tmpfs file dji_services_tmpfs` (`vendor_sepolicy.cil:1713`); `dji_services` full file/dir rw (`:1505-1506,1714`). Other domains with `dji_services_tmpfs` file rw: `dji_amt` (`:1154`), `dji_sec` (`:1347`), `dji_upgrade` (`:1758`), `start_dji_camera` (`:2333`). `su` has no rule and live EACCES. |
| `/tmp/ewplatform-cmd-dji_arhome` | EACCES | `dji_arhome` (also `dji_services_exec` → `dji_services`, `vendor_file_contexts:104`) | Same CommandListener path; `open` mode 0600; trigger file for display frame dump. | same |
| `/tmp/event_track_server_inited_flag` | EACCES | `dji_sys` (`decomp/dji_sys.c:22778`) and `dji_blackbox` (`decomp/dji_blackbox.c:61209`) both call `duss_event_track_server_init` (`libduml_frwk.so @ 0x311e10`); both domains `dji_services`. | `decomp/libduml_frwk.so.c:211243`: `open(path, 0x42, 0x1a4)` = `O_RDWR|O_CREAT`, mode `0644`; `flock(fd, 6)` = `LOCK_EX|LOCK_NB`; reads/writes server instance flag/PID; used as single-instance lock, not a command socket. | expected `dji_services_tmpfs`; `su` denied live. |
| `/tmp/dji_sys_pid` | EACCES | `dji_sys` (`decomp/dji_sys.c:157871-157926`) | Crash-detection marker: reads prior content (`duss_access_file`) and writes `"normal boot"` or crash info via `sysmode_write_file`. Not a socket. | expected `dji_services_tmpfs`; `su` denied live. |
| `/tmp/latest_flight` | EACCES | `libduml_frwk.so` `bb_init_latest_flight` (`decomp/libduml_frwk.so.c:234761`: `symlink(..., "/tmp/latest_flight")`), read by HMS/blackbox code (`:200598-200610`, `:234455`) | Symlink to the latest flight directory/path; not an IPC endpoint. | symlink label inferred/uncertain; `su` denied live. |
| `/tmp/init_part_done` | readable, `shell_tmpfs` 0600 root:root | `init_part` (`/system/bin/init_part 0`, `/init.e3t.rc:59-63`, `seclabel u:r:shell:s0`) | One-shot early boot marker; content `current slot 2`. | `shell_tmpfs` (`typetransition shell tmpfs file shell_tmpfs`, `plat_sepolicy.cil:14776`); `su` has rw on `shell_tmpfs` files (`plat_sepolicy.cil:15017`). |

`/tmp/wlm_mid_share_memory` is configured but `mid_enable=0` and is **not** in the live `/tmp`
listing **[LIVE/STATIC]**.

---

## 7. Binder / hwbinder / vndbinder

### 7.1 Device nodes and managers

- **[LIVE]** Sysfs misc minors: `/dev/binder` `10:104`, `/dev/hwbinder` `10:103`,
  `/dev/vndbinder` `10:102`; all three are `chmod 666` in `/init.devtmpfs.rc:7-11` **[STATIC]**.
  Labels: `binder_device` (`plat_file_contexts:247`), `hwbinder_device` (`:259`),
  `vndbinder_device` (`:264`).
- **[LIVE]** `init.svc.servicemanager=running`, PID 309 (`replay kmsg`/earlier ps evidence),
  domain `servicemanager`. `init.svc.vndservicemanager` and `init.svc.hwservicemanager` are
  absent; no rc file for them exists in `/system/etc/init` or `/init.rc` **[STATIC]**
  (only `start servicemanager` at `/init.rc:276` and the `servicemanager.rc` service).
  `vendor.configstore-hal` is `running` (`android.hardware.configstore@1.1-service`, rc
  `class hal animation`, `user system`); its HIDL service
  `android.hardware.configstore::ISurfaceFlingerConfigs` is declared in
  `plat_hwservice_contexts:17`, but with no `hwservicemanager` running its registration could
  not be verified (gap).
- **[STATIC]** `su:s0` policy:
  - `binder_device` chr_file rw/ioctl/map (`plat_sepolicy.cil:10790`); `servicemanager`
    binder `call transfer` (`:10813`); `vndbinder_device` chr_file rw (`:10834`) and
    `vndservicemanager` binder call (`:10835`); no `hwbinder_device` rule.
  - `su` can `service_manager {add find}` only for the `dji_service` name type (`:15016`);
    it cannot `find` `default_android_service`, `dji_system_service`, or standard
    `*_service` labels.
  - No `su → dji_audio/dji_services/dji_sec/...` `binder call` rule exists (grep of
    `allow su` in both CIL files).
- **[LIVE]** `ls /sys/kernel/debug/binder` and `cat state` from `su` return
  `Permission denied`, so binderfs/debugfs process/service enumeration was not possible.

### 7.2 Static Binder service registrations

| Service name | Registrar / library evidence | Service-manager type | Live process | `su` reachability |
|---|---|---|---|---|
| `SysModeManagerService` | `dji_sys` calls `defaultServiceManager()` and `addService` with `ISysModeManager::kServiceName` (`decomp/dji_sys.c:4598-4640`); `libsysmode_util.so.c:2170-2171` constructs the String16 as `"SysModeManagerService"`, interface descriptor `android.os.ISysModeManager`. | Not in `plat_service_contexts`; falls to `* default_android_service` (`plat_service_contexts:195`). `dji_domain` has `service_manager add/find` on `default_android_service` (`plat_sepolicy.cil:5590`). | `dji_sys` running | `su` has `service_manager add/find` only for `dji_service` (`:15016`), not `default_android_service`; and no binder call to `dji_services` process. Denied by policy. |
| `dji.audioservice` | `dji_audio` main (`decomp/dji_audio.c:54-64`) calls `addService("dji.audioservice", AudioService)`; process domain `dji_audio` (`vendor_file_contexts:102`, transition `vendor_sepolicy.cil:1198`). | `dji_service` (`plat_service_contexts:189`) | `dji_audio` running | `su` can `find` a `dji_service` name, but lacks binder `call` to `dji_audio` process. |
| `media_binder` | `dji_media_server` initializes `dji::MediaBinderService` and calls `MediaBinderService::start()` (`decomp/dji_media_server.c:1875-1893`); `libmediabinder.so.c:362-380` calls `defaultServiceManager()->addService("media_binder", ...)`. | `dji_service` (`plat_service_contexts:192`) | `dji_media_server` running | `su` lacks binder call to `dji_services` process. |
| `dji.media.player` | `dji_media_player` links `libmedia_player_service.so`; `libDjiMediaPlayerServer.so.c` `DjiMediaPlayerService::instantiate()` calls `defaultServiceManager()->addService("dji.media.player", ...)` (`:3696-3711`); `libDjiMediaPlayer.so.c:258` gets `dji.media.player`. | `dji_service` (`plat_service_contexts:193`) | `dji_media_player` running | `su` lacks binder call to `dji_services` process. |
| `vold`, `netd` (standard) | `vold`/`netd` import `defaultServiceManager` (readelf dynsym) and are running. | standard platform service types (not enumerated here) | running | standard `su` restrictions; not probed. |
| `android.hardware.configstore@1.1::ISurfaceFlingerConfigs` | `vendor.configstore-hal` (`/system/etc/init/android.hardware.configstore@1.1-service.rc`; `plat_hwservice_contexts:17`). | HIDL hwservice | process `running`; `hwservicemanager` absent | hwbinder not allowed to `su`; registration unverified. |
| `dji_lazymanager`, `dji.asr_service`, `dji.display`, `dji_gui_main_server` | Entries exist in `plat_service_contexts:188,190,191,194` but no matching string was found in the N3 system image binaries/libraries (`dji_lazymanager` only in `plat_service_contexts`); likely unused on this minimal N3 image. | `dji_system_service`/`dji_service` | not confirmed | — |

**[LIVE] limitation:** No `service list`/`service check` or binder transaction was issued (the
task restricted live commands to `ls`/`cat`/`readlink`/`getprop`). Service registrations above
are **STATIC**; live liveness only proves the registrar daemons are running via `getprop`.
Also note the `shell` domain has `service_manager list` (`plat_sepolicy.cil:10613`) and
`binder transfer` to `dji_domain` (`:5582`), unlike `su`.

---

## 8. Other shared-memory devices and global IPC state

- **[LIVE/STATIC]** `/dev/ashmem` = misc `10:109`, label `ashmem_device`
  (`plat_file_contexts:248`), `chmod 666 /dev/ashmem` (`/init.devtmpfs.rc:11`);
  `/dev/ion` = misc `10:127`, label `ion_device` (`plat_file_contexts:228`),
  `chmod 0666 /dev/ion` (`/init.e3t.rc:25`). Both are world-RW shared-memory allocator
  character devices. `su` policy includes `binder_device`, `ion_device` and generic domain
  `ashmem_device` chr_file open/read/write/map (`plat_sepolicy.cil:5796,10790,10793`).
  These are allocator devices, not named IPC channels; no content enumeration was done.
- **[LIVE]** No POSIX shared-memory mount (`/dev/shm` absent), no `/run`/`/var/run`, no
  `/dev/mqueue` in `/proc/mounts`; SysV message queues and semaphores are empty. File-backed
  shared memory in use is therefore `/dev/wlm_shm_XXXXXXXXX` (+ `/tmp` tmpfs files) and the two
  SysV segments in §4.

---

## 9. Root `dbus-daemon --system` analysis

### 9.1 Init definition and live state (facts)

- **[STATIC]** `/system/etc/init/dbus.rc:1-11`:
  ```
  service dbus /system/bin/dbus-daemon --system --nofork
      class core
      socket dbus stream 0660 root root
      user root
      group root

  on property:hbl.dbus_service=1
      start   dbus
  on property:hbl.dbus_service=0
      stop    dbus
  ```
  The service is **not** marked `disabled`; `/init.rc:421` runs `class_start core` in the
  `on boot` action and `/init.rc:419` starts `class hal`.
- **[LIVE]** At capture time `hbl.dbus_service` is unset, `init.svc.dbus` is unset,
  `/dev/socket/dbus` is `ENOENT`, `/dev/socket/dbus` is absent from `/proc/net/unix`, and
  `/dev/socket` contains no dbus entry. `/system/etc/dbus.conf` is `ENOENT`.
- **[REPLAY]** Boot kmsg (`/tmp/zv900/evidence/kmsg2.log:918`) records only
  `Parsing file /system/etc/init/dbus.rc...`; no `starting service 'dbus'` line appears in the
  captured log, and `ro.boottime.dbus` is absent from live `getprop`. So the bus was not
  running during this boot despite the non-disabled `class core` declaration.

### 9.2 Config, executable label, and policy (static facts)

- **[STATIC]** `/system/bin/dbus-daemon` is a **statically linked**, stripped AArch64 ELF
  (1,339,280 bytes; `readelf -h/-d`: no `DT_NEEDED` libraries). It contains the full D-Bus
  daemon (1.3 MB, `external/dbus` strings).
- **[STATIC]** `main` (`decomp-rest/dbus-daemon.c:14189+`) handles `--system` by calling
  `_dbus_get_system_config_file`, which appends `"/system/etc/dbus.conf"`
  (`:74940-74955`); `--session` uses `"/system/etc/session.conf"` (`:74957-74968`). For
  `--system --nofork`, the only config path requested is `/system/etc/dbus.conf`.
- **[STATIC]** `dbus-daemon` is absent from `plat_file_contexts` and `vendor_file_contexts`
  (grep `dbus` returns no file_contexts line); it falls under `/system(/.*)? →
  system_file` (`plat_file_contexts:45`) with no type_transition/domain. `init` policy has
  only `system_file {dir ioctl read getattr lock search open; file ioctl read getattr lock map
  open; lnk_file ...}` — **no `execute` permission** (`plat_sepolicy.cil:8953-8955`) — so the
  `init` domain cannot execute `/system/bin/dbus-daemon` as shipped. `su` can execute
  `system_file` with `execute_no_trans` (`plat_sepolicy.cil:10785,10808`), but that would run
  the daemon in `su` domain and still hit the missing config.
- **[STATIC]** Config files/directories are absent from both images: `/etc/dbus.conf`,
  `/etc/session.conf`, `/etc/dbus-1`, `/usr/share/dbus-1` (and its `system-services`
  directory) do not exist in `system.img`; `/etc/dbus.conf` and `/etc/dbus-1` do not exist in
  `vendor.img`. `_dbus_get_standard_system_servicedirs` searches
  `/usr/local/share:/usr/share:/data:/lib` + `/dbus-1/system-services` (`decomp-rest/
  dbus-daemon.c:74920-74937`); none exist. `bus_config_load` (`:3851+`) opens the config
  with `_dbus_file_get_contents`; failure produces `Failed to open "%s": %s`, and `main`
  calls `_dbus_warn("Failed to start message bus: %s", ...)` and exits without a loop
  (`:14498-14510`). With no config there is no `<listen>` address, no `<policy>`, and no
  activation service directory (**[EXTERNAL]** standard D-Bus requires a config with at least
  one `<listen>` element: string `Configuration file needs one or more <listen> elements`).
- **[STATIC]** No D-Bus clients/services on the device: a NEEDED scan of all 582
  `/system/bin` files and `/system/lib64` libraries found `libdbus.so` referenced only by
  itself, and string search for `dbus_bus_get`/`dbus_connection_open`/`org.freedesktop.DBus`/
  `DBUS_SYSTEM_BUS_ADDRESS` matched only `dbus-daemon` and `libdbus.so`. There is no
  `hbl` reference outside `dbus.rc`.
- **[STATIC]** Socket label/path: if init created the declared socket, the rc mode/owner is
  `0660 root:root`; with no specific file_contexts entry, `/dev/socket(/.*)? →
  socket_device` (`plat_file_contexts:77`). There is **no `dbus` SELinux type or rule** in
  either CIL file; no domain has a dbus-specific allow. `su` has no `unix_stream_socket
  connectto` to `socket_device` (only to `init` and `adbd`, `plat_sepolicy.cil:10723,10807`).
- **[STATIC]** Property `hbl.dbus_service`: `plat_property_contexts` has no `hbl.` prefix;
  it matches `* default_prop` (`plat_property_contexts:94`). `su` property-setting rules cover
  only `ffs_prop`, `system_prop`, `debug_prop`, `ctl_default_prop`
  (`plat_sepolicy.cil:10820-10832`); `su` has no `default_prop` set rule, so a
  `setprop hbl.dbus_service 1` from the adb root shell would be denied by SELinux
  **[STATIC/HYPOTHESIS, not attempted]**.

### 9.3 Conclusion on D-Bus

- **[LIVE]** Bus is not running in the current boot; no `/dev/socket/dbus`, no dbus process
  property, no objects/services.
- **[STATIC/HYPOTHESIS]** Even if an authorized toggle were attempted, the shipped daemon
  cannot load `/system/etc/dbus.conf` (absent), and the init service has no executable label /
  policy transition; the socket (if created) would be generic `socket_device` with no D-Bus
  policy. Therefore `dbus-daemon --system` is effectively **dead/parked code**, not a usable
  local IPC endpoint. If a config were ever supplied and the daemon started, its surface would
  be the standard D-Bus SASL `EXTERNAL` authentication (uid via `SO_PEERCRED`), XML policy
  matching, and activation via service directories — none of which is configured here.
- **Gap:** why the non-disabled `class core` service never produced `starting service 'dbus'`
  in the captured boot log (probable exec-label denial before/at start, but not proven) is not
  resolved without a boot-log/avc capture or an authorized start attempt.

---

## 10. Reachability summary (`su:s0` vs other domains)

| Endpoint / surface | From `su:s0` (live + policy) | From `shell` domain (policy only; not live-tested) | From `dji_*` domains (policy) |
|---|---|---|---|
| 15 `@/duss/mb/*` DGRAM sockets | **Blocked**: live raw sendto to `0x1c04` returned `EACCES`; no `allow su dji_domain unix_dgram_socket sendto` | `allow shell_28_0 dji_domain unix_dgram_socket {accept sendto}` (`vendor:2113`); also `unix_stream_socket sendto` (`:2112`) | `dji_domain` peers have explicit sendto grants; each peer's own socket label is its domain |
| `/duss/wlm_fmsg_forward` | Blocked (same lack of sendto to `dji_domain`) | Allowed `sendto` to `dji_domain` (`vendor:2113`) | `dji_domain → dji_domain` sendto rules; owner `dji_wlm` |
| `/dev/wlm_shm_sync` file DGRAM socket | `ls` EACCES; no `device` dir/file/`sock_file`/sendto allow | `device_28_0 file` rw (`vendor:2262`), `dji_domain` sendto (`:2113`); dir search not confirmed | `dji_wlm` full `device sock_file` (`:1791`); `dji_services` `device sock_file {write create setattr unlink}` (`:1702`); other `dji_domain` sendto to `dji_domain` |
| `/dev/wlm_shm_XXXXXXXXX` file (1024 B shared) | `ls` EACCES; `su` has only `device chr_file`, no `device file`/dir | `device_28_0 file` rw (`vendor:2262`); dir search not confirmed | `dji_wlm` create/rw (`:1790`); `dji_amt`/`dji_gfsk_agent`/`dji_sec`/`dji_services`/`dji_upgrade` `device file` rw (`:1153,1230,1346,1422,1757`) |
| SysV shm `0xDA000000` / `0xDA000101` (0666, root) | **Denied by SELinux**: no `su` `shm`/`ipc` allow (DAC 0666 irrelevant) | `shell_28_0 dji_services shm {create destroy getattr setattr read write associate unix_read unix_write}` (`vendor:2263`); `shell self shm` (`:2175`) | `dji_domain dji_services shm {getattr read write associate unix_read unix_write}` (`vendor:1211`); self-create for listed domains |
| `/dev/socket/property_service` | Allowed `sock_file write/open` + connectto init (`plat:10755,10818-10831`); `setprop dji.*` proven live | `property_socket write`, connectto init (`plat:10553-10554`) | standard |
| `/dev/socket/{logd,logdr,logdw,vold,netd,dnsproxyd,mdns,fwmarkd,tombstoned_*}` | Live `ls` EACCES; no connectto allows except `init`/`adbd` | `shell` has some logd/logdr/socket rules (`plat:10516-10519`), not vold/netd | domain-specific standard rules; `vold` `attach_pc` etc not directly exposed to su |
| `/tmp/ewplatform-cmd-*`, `/tmp/event_track_server_inited_flag`, `/tmp/dji_sys_pid`, `/tmp/latest_flight` | Live EACCES; no `dji_services_tmpfs` allow | `shell` has `tmpfs` full rw (`vendor:2237-2238`), but typetransition to `dji_services_tmpfs` not allowed to `shell` | `dji_services` full rw on `dji_services_tmpfs` (`vendor:1505-1506,1714`); `dji_amt`/`dji_sec`/`dji_upgrade`/`start_dji_camera` file rw (`:1154,1347,1758,2333`) |
| `/dev/binder` + `servicemanager` | Allowed chr_file rw + binder call/transfer (`plat:10790,10813`); `service_manager add/find` only `dji_service` (`:15016`) | `service_manager list` (`plat:10613`), find base types (`:10614`), binder call to some services | `dji_domain` `service_manager add/find` default_android_service (`plat:5590`), dji_service etc. |
| `/dev/vndbinder` + `vndservicemanager` | Allowed chr_file rw + binder call (`plat:10834-10835`); manager not running live | — | standard vendor |
| `/dev/hwbinder` | No `su` rule; `ls`/open not tested | `hwservicemanager` call allowed to shell in platform policy, but manager absent | HIDL configstore only, manager absent |
| `/dev/socket/dbus` (if started) | Absent; if present label `socket_device`, no `su` connectto | no dbus policy | no dbus policy |
| `/dev/ashmem` (10:109), `/dev/ion` (10:127) | World-RW chmod 666; `su` allowed `chr_file`/domain ashmem | allowed | allowed as standard |

**Key asymmetry [STATIC/HYPOTHESIS]:** the device runs several `shell`-domain services
(`coredump_monitor`, `usb_bulk_raw*`: `/init.rc:567-571`, `init.e3t.usb.rc:7-30`, all
`seclabel u:r:shell:s0` and running per live getprop). The vendor policy gives that domain
broad DUSS/shared-memory access while `su:s0` is the restricted one. This makes the
shell-domain daemons (and any shell-domain execution) an interesting path to the local IPC
surface, although no exploit/probe was attempted here.

---

## 11. High-value targets and safe next-step tests

### 11.1 Ranked targets

1. **WLM share-info shared file + `/dev/wlm_shm_sync`** — cross-domain mutable state for WLM
   routing/link/bandwidth and sync triggers; server accepts any `0xbeef` header without sender
   authentication; shared by `dji_wlm`, `dji_gfsk_agent` (`wlm_share_info_peek`) and any linked
   libwlm user.
2. **SysV segments `mb_diag` (4 MB) and `bb_tag_check` (288 B)** — fixed keys, mode 0666,
   root-created but readable/writable by all `dji_domain` (and fully controllable by `shell`);
   DUSS metadata/blackbox tag-check state exposure/tamper risk. `su` blocked by SELinux.
3. **Binder services in `servicemanager`** — `SysModeManagerService` (`dji_sys`,
   `default_android_service`), `media_binder`, `dji.audioservice`, `dji.media.player`
   (`dji_service`); `su` is confined to servicemanager discovery of `dji_service` names and
   lacks binder call to DJI process domains. Method-level attack surface inside these
   interfaces was not reversed in this task.
4. **EW-Platform `/tmp/ewplatform-cmd-{dji_glasses,dji_arhome}`** — root-only 0600 files,
   watched with inotify; writing triggers `dumpOnScreenFrame()` (frame-dump trigger, not a
   command parser). Accessible to `dji_services` and several `dji_*` domains via
   `dji_services_tmpfs`; not reachable from `su`.
5. **Root D-Bus** — currently absent/non-functional (missing config, no exec domain/label,
   property `default_prop` not settable by `su`, no clients). Low practical priority unless a
   future image adds `/system/etc/dbus.conf` and a dbus exec label.
6. **Standard `/dev/socket` services** — vold/netd/logd/tombstoned/property endpoints; normal
   Android SELinux boundaries apply, `su` only reaches property_service.

### 11.2 Safe read-only follow-ups (if authorized; none executed here)

- From an already-running allowed domain (not `su`), obtain `ls -laZ` / stat metadata for
  `/dev/wlm_shm_sync`, `/dev/wlm_shm_XXXXXXXXX`, `/dev/socket/*`, `/tmp/ewplatform-cmd-*`,
  `/tmp/event_track_server_inited_flag`, `/tmp/dji_sys_pid`, `/tmp/latest_flight` to confirm
  owners/modes/labels; alternatively verify expected labels from policy and a single
  `ls -Z` in a `dji_services`/`dji_wlm` context if a read-only helper already exists.
- Run a read-only Binder query (`service list` / `service check <name>`) if allowed by the
  engagement constraints, to confirm the statically mapped services and whether `SysModeManagerService`
  is registered under `default_android_service` (no mutation; binder call to servicemanager).
- Read-only `cat` of `/proc/net/unix`/`unix_dji_extend`/`sysvipc/shm` snapshots at different
  idle times to check attachment counts and transient endpoints; correlate inodes with
  processes only from a domain permitted to inspect `/proc/<pid>/fd`.
- Static-only next steps: reverse the `@/duss/wlm_fmsg_forward` message format and
  `wlm_share_info_*` field offsets; map `bb_tag_check`/`mb_diag` shared layouts and all
  `mb_diag_record_message` call sites; enumerate Binder transaction layouts for
  `SysModeManagerService`, `media_binder`, `dji.audioservice`, `dji.media.player`; confirm
  whether any other binary calls `wlm_share_info_peek`; examine `/system/bin/dbus-daemon`
  config parser failure path if a config ever exists.
- **Do not** (without explicit authorization and a hazard entry): toggle `hbl.dbus_service`,
  `adb unroot`, send to `/dev/wlm_shm_sync` or any `@/duss/*` socket even from `shell`, attach
  to or destroy the SysV segments, write to `/tmp/ewplatform-cmd-*` or `/tmp` daemon files,
  start/stop services, or connect to `/dev/socket/*` services. These are state-changing or
  prohibited by the task's read-only constraint.

---

## 12. Gaps and limitations

1. **No live attribute reads for restricted IPC files/sockets:** `su:s0` gets `EACCES` on
   `/dev/wlm_shm_sync`, `/dev/wlm_shm_XXXXXXXXX`, all `/dev/socket/*` entries, and the five
   restricted `/tmp` entries. Their modes/owners/SELinux labels in this report are inferred from
   rc/static policy; exact runtime labels and umask-derived modes are not verified. `/dev/wlm_shm_XXXXXXXXX`
   existence is proven only indirectly (`EACCES` vs `ENOENT` for `/dev/wlm_shm`).
2. **No live Binder service enumeration:** `service list`, `service check`, `dumpsys` and
   binder debugfs (`/sys/kernel/debug/binder` denied) were not used due the command
   restriction. Registered services are static mappings; `vendor.configstore-hal` registration
   and absence/presence of `dji_lazymanager`/`dji.display`/`dji.asr_service`/`dji_gui_main_server`
   are unverified.
3. **SysV shm contents not read:** `su` has no `shm` permission; no attach/read was attempted.
   The exact `mb_diag` (4 MB) and `bb_tag_check` (288 B) layouts, record contents and whether any
   payload bytes are stored were inferred from decomp, not dumped.
4. **No `su`-side live probe of `/dev/wlm_shm_sync` or `/duss/wlm_fmsg_forward`:** `su` is
   denied by SELinux; no message was sent. Protocol details are static; `wlm_fmsg_forward`
   payload format and server/client roles were not fully decoded.
5. **62 unnamed Unix sockets unmapped:** `/proc` hidepid/SELinux prevents fd/inode-to-PID
   mapping from `su`; `ps` also omits `dji_services` processes.
6. **dbus start behaviour not live-tested:** no property toggle was performed; why the
   non-disabled `class core` service never logged a start in the available boot capture is not
   resolved. Static analysis shows missing config, no executable label/transition and no
   `su` property permission; these are sufficient to predict non-functionality but not a
   substitute for a controlled authorized test.
7. **Single boot/snapshot:** one device (N3 fw 0900) and one snapshot date; live `dji.sec_service=1`
   was left set by earlier work, which accounts for the `@/duss/mb/0x1c04` socket. No claim is
   made about other firmware or stock boot state.
8. **`/dev` and `/proc/misc` not listable from `su`:** device inventory beyond
   `/sys/class/misc/*/dev` and static file_contexts is incomplete.
