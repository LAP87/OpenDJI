#!/usr/bin/env python3
"""Build/target profiles for the N3 and G3 SELinux module tooling.

Every profile pins the runtime identity properties, the target kernel vermagic
from the archived ``kheaders.ko`` and the ``dji_services`` entry transport.
Values are static offline checks unless marked otherwise in the findings:

* N3 ``0900``/``29024``: live-verified on stock Enforcing (``19/31`` RCE).
* N3 ``1000``/``32056``: byte-identical policy and ``sys_perf_monitor`` to
  ``0900``; ``19/31`` is closed, so it uses the stock ``sys_perf`` hook
  transport. Live-validated on stock Enforcing (2026-12-23): sys_perf
  transport/shell, dmslice install, permissive/enforcing module load and
  restore; runtime ``dji.prop.external_version`` was stale ``01.00.09.00`` on
  the live build, so identity is device + build.
* N3 ``1100``/``35808``: kernel branch ``g9f5c230d0af7``, ``kheaders.ko`` from
  the decrypted 1100 OTA gives vermagic ``-ab35808``; SELinux policy,
  ``dji_config_store`` and ``sys_perf_monitor`` are byte-identical to ``1000``,
  so it uses the same ``sys_perf`` transport and permissive module mechanism.
  Live-validated on stock Enforcing (2026-12-26) after a slot-1 flash:
  sys_perf transport/shell, dmslice install, permissive/enforcing module load
  and restore; runtime ``dji.prop.external_version`` was stale
  ``01.00.09.00`` on the live build, so identity is device + build.
* N3 ``1300``/``38448``: kernel branch ``g4d0cc6697013`` (same base as G3
  ``1600``), ``kheaders.ko`` from the decrypted 1300 OTA gives vermagic
  ``-ab38448``; ``dji_config_store`` and ``sys_perf_monitor`` are byte-identical
  to ``0900``/``1000``, so it uses the ``sys_perf`` hook transport and the same
  runtime-permissive mechanism with 1300-built modules (live-validated on the
  stock 1300 build 2026-12-24/25).
* G3 ``1600``/``38460``: policy allows ``dji_domain -> system_file module_load``
  and the G3 ``sys_perf_monitor`` has the same unquoted tar sink. The 2026-12-23
  stock G3 ``1600`` Enforcing carrier audit live-validated the carrier path and
  a GPL v2 probe module load/unload (Phase 6 §7); the runtime-permissive
  ``status``/``enable``/``disable``/``restore`` toggle and the Enforcing vs
  Permissive LSM-wall comparison were live-validated on 2026-12-24 (Phase 6 §9),
  so ``g3-1600`` is live-enabled.
* G3 ``1400``/``32055``: policy and transport checks plus the stock ``1400``
  live audit, runtime-permissive ``status``/``enable``/``disable``/``restore``
  toggle and Enforcing vs Permissive LSM-wall comparison were live-validated on
  2026-12-24 after a documented slot-2 boot/return (Phase 6 §10); live-enabled.
"""
from __future__ import annotations

from dataclasses import dataclass


@dataclass(frozen=True)
class TargetProfile:
    name: str
    device: str
    firmware: str
    build: str
    vermagic: str
    transport: str
    live_selinux_tool: bool
    sys_perf_monitor_sha256: str


PROFILES = {
    "n3-0900": TargetProfile(
        name="n3-0900",
        device="e3t_zv300",
        firmware="01.00.09.00",
        build="29024",
        vermagic="5.4.123-rt59-g9f5c230d0af7-ab29024 SMP preempt_rt mod_unload aarch64",
        transport="rce",
        live_selinux_tool=True,
        sys_perf_monitor_sha256=(
            "85bd05f08bee5db35769611c1d09e4c113a027b23ef5f621d59a2acc851418fb"
        ),
    ),
    "n3-1000": TargetProfile(
        name="n3-1000",
        device="e3t_zv300",
        firmware="01.00.10.00",
        build="32056",
        vermagic="5.4.123-rt59-g9f5c230d0af7-ab32056 SMP preempt_rt mod_unload aarch64",
        transport="sys_perf",
        live_selinux_tool=True,
        sys_perf_monitor_sha256=(
            "85bd05f08bee5db35769611c1d09e4c113a027b23ef5f621d59a2acc851418fb"
        ),
    ),
    "n3-1100": TargetProfile(
        name="n3-1100",
        device="e3t_zv300",
        firmware="01.00.11.00",
        build="35808",
        vermagic="5.4.123-rt59-g9f5c230d0af7-ab35808 SMP preempt_rt mod_unload aarch64",
        transport="sys_perf",
        live_selinux_tool=True,
        sys_perf_monitor_sha256=(
            "85bd05f08bee5db35769611c1d09e4c113a027b23ef5f621d59a2acc851418fb"
        ),
    ),
    "n3-1300": TargetProfile(
        name="n3-1300",
        device="e3t_zv300",
        firmware="01.00.13.00",
        build="38448",
        vermagic="5.4.123-rt59-g4d0cc6697013-ab38448 SMP preempt_rt mod_unload aarch64",
        transport="sys_perf",
        live_selinux_tool=True,
        sys_perf_monitor_sha256=(
            "85bd05f08bee5db35769611c1d09e4c113a027b23ef5f621d59a2acc851418fb"
        ),
    ),
    "g3-1400": TargetProfile(
        name="g3-1400",
        device="e3t_zv902",
        firmware="01.00.14.00",
        build="32055",
        vermagic="5.4.123-rt59-g9f5c230d0af7-ab32055 SMP preempt_rt mod_unload aarch64",
        transport="sys_perf",
        live_selinux_tool=True,
        sys_perf_monitor_sha256=(
            "c3a570ebd94bf75de9a61260c04fa0c6739057ca83d3d34075d990ca86573e35"
        ),
    ),
    "g3-1600": TargetProfile(
        name="g3-1600",
        device="e3t_zv902",
        firmware="01.00.16.00",
        build="38460",
        vermagic="5.4.123-rt59-g4d0cc6697013-ab38460 SMP preempt_rt mod_unload aarch64",
        transport="sys_perf",
        live_selinux_tool=True,
        sys_perf_monitor_sha256=(
            "c3a570ebd94bf75de9a61260c04fa0c6739057ca83d3d34075d990ca86573e35"
        ),
    ),
}


def names() -> tuple[str, ...]:
    return tuple(PROFILES)


def by_name(name: str) -> TargetProfile:
    try:
        return PROFILES[name]
    except KeyError as exc:
        raise ValueError(
            f"unknown target {name!r}; expected one of {', '.join(PROFILES)}"
        ) from exc


def _prop_matches(expected: str, observed: str) -> bool:
    # getprop output can carry a trailing CR (and whitespace if not stripped);
    # callers normally strip, but keep this helper strict otherwise.
    return observed.strip() == expected


def select(device: str, firmware: str, build: str) -> TargetProfile:
    """Return the unique profile matching immutable device and build identity.

    ``firmware`` is accepted for API compatibility and included in diagnostics,
    but it is the mutable runtime ``dji.prop.external_version`` property and is
    not used to reject an otherwise exact device/build match.
    """
    matches = [
        profile
        for profile in PROFILES.values()
        if _prop_matches(profile.device, device)
        and _prop_matches(profile.build, build)
    ]
    if len(matches) == 1:
        return matches[0]
    detail = (
        f"device={device.strip()!r} version={firmware.strip()!r} "
        f"build={build.strip()!r}"
    )
    if not matches:
        known = ", ".join(
            f"{p.name} ({p.device}/{p.firmware}/{p.build})"
            for p in PROFILES.values()
        )
        raise LookupError(f"unsupported target: {detail}; known: {known}")
    raise LookupError(f"ambiguous target: {detail}")
