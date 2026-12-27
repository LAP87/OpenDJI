#!/usr/bin/env python3
"""Deterministic G2 analog display latency model (HOST/OFFLINE simulation).

This is a timing model, not an optical measurement.  It combines the constants
measured on the G2 (nominal panel 100.079 Hz / 9.992 ms; a live 2026-12-27
session after stock OMX video mode measured 16.685 ms / ~59.94 Hz, modelled
with panel_period_us; line 8.986 us, VIDEO0 pre-latch guard 1000 us) with the
canvas/rolling-strip geometry and configurable software costs.  It answers
two questions before hardware returns:

  * full-frame legacy output (publish the whole field, scale 1920x1080 ARGB,
    wait for the next VIDEO0 latch): what is the software+scanout path latency?
  * rolling-strip output (publish 4/6/8 bands as their source lines complete,
    scale only dirty ARGB rows, latch each band at the next VIDEO0 vsync):
    does the worst-case row path fit below 25 ms, and how much margin is there?

Not included: camera sensor/ISP/VTX modulation, RF propagation, FM demodulator
group delay, optical response, and any panel timing/genlock or in-place scanout
experiment (not enabled on G2).  Panel active scanout is modelled from vsync
with a configurable vertical blanking offset (default 16 panel rows, the value
Tinkerglass measured on the newer panel; G2 optical calibration is pending).
"""

from __future__ import annotations

import argparse
import json
from dataclasses import dataclass, asdict

# Measured/static G2 panel and CVBS constants.
PANEL_HZ = 100.079
PANEL_PERIOD_US = 9992.0          # 237.6 MHz / (2135 * 1112), measured vsync avg 9992-9995 us
PANEL_ROW_US = 8986.0 / 1000.0    # 2135 line clocks at 237.6 MHz? 1/111.288 kHz = 8.986 us
PANEL_ACTIVE_ROWS = 1080
PANEL_VBLANK_US = 16 * PANEL_ROW_US  # assumption; 16 panel rows from Tinkerglass pace.h

NTSC_LINE_US = 1e6 / 15734.2657
NTSC_FIELD_LINES = 262.5
NTSC_ACTIVE_LINES = 240
NTSC_FIRST_ACTIVE = 20.0

CANVAS_W, CANVAS_H = 640, 360
LATCH_GUARD_US = 1000.0           # mod_g2_video0 guard before next-cfg/vsync IRQ
NEXT_CFG_US = 500.0               # G2 static next-cfg-offset-to-vsync


@dataclass
class Params:
    pipeline_us: float = 2500.0       # USB chunk/demod/blit from line complete to shm visible
    full_scale_us: float = 4000.0     # full 640x360 -> 1920x1080 ARGB scale (live pre-NEON 4-9 ms)
    band_scale_us: float = 0.0        # per-band dirty scale; 0 => full_scale_us / bands
    pace_lead_us: float = 2500.0      # g2-video0-pace lead window; 0 = pacing off
    panel_blank_us: float = PANEL_VBLANK_US
    panel_period_us: float = PANEL_PERIOD_US  # nominal 100.079 Hz; 16685 = observed 60 Hz
    vsync_phase_step_us: float = 250.0
    standard: str = "ntsc"


def field_geometry(p: Params) -> tuple[float, float, float, int]:
    """Return (line_us, field_lines, first_active, active_lines)."""
    if p.standard == "pal":
        return 1e6 / 15625.0, 312.5, 24.0, 288
    return NTSC_LINE_US, NTSC_FIELD_LINES, NTSC_FIRST_ACTIVE, NTSC_ACTIVE_LINES


def capture_time_us(y: float, p: Params) -> float:
    """Scene change at canvas row y arrives at the demod input at this field time."""
    line_us, _, first_active, active_lines = field_geometry(p)
    source_row = y * (active_lines / CANVAS_H)
    return (first_active + source_row) * line_us


def next_latch_us(t_ready: float, phase_us: float, p: Params) -> float:
    """Earliest panel vsync that can select a frame ready at t_ready.

    The worker scales before the pacing wait and pushes no later than
    (vsync - guard); the VOP selects the newest queued frame at that IRQ.
    Pacing lead only moves the push inside the window; if t_ready is already
    inside the window it pushes immediately.  A frame ready after the deadline
    waits for the following vsync.
    """
    period = p.panel_period_us
    deadline_offset = period - LATCH_GUARD_US
    # Smallest k with phase + k*period - guard > t_ready.
    import math
    k = math.floor((t_ready - phase_us) / period) + 1
    while phase_us + k * period - LATCH_GUARD_US <= t_ready:
        k += 1
    while phase_us + (k - 1) * period - LATCH_GUARD_US > t_ready:
        k -= 1
    del deadline_offset
    return phase_us + k * period


def display_time_us(latch_us: float, canvas_row: float, p: Params) -> float:
    panel_row = canvas_row * (PANEL_ACTIVE_ROWS / CANVAS_H)
    return latch_us + p.panel_blank_us + panel_row * PANEL_ROW_US


def simulate_once(mode: str, bands: int, phase_us: float, p: Params) -> list[float]:
    """Latencies (us) for each canvas row 0..359 for one field at vsync phase."""
    line_us, field_lines, first_active, active_lines = field_geometry(p)
    field_us = field_lines * line_us
    lat = [0.0] * CANVAS_H
    if mode == "full":
        # Legacy full-frame: field complete at V-sync boundary, then scale, then latch.
        t_ready = field_us + p.pipeline_us + p.full_scale_us
        latch = next_latch_us(t_ready, phase_us, p)
        for y in range(CANVAS_H):
            lat[y] = display_time_us(latch, y, p) - capture_time_us(y, p)
        return lat

    if mode != "strips":
        raise ValueError(f"unknown mode {mode}")
    if bands not in (4, 6, 8):
        raise ValueError("bands must be 4, 6 or 8")
    rows_per_band = CANVAS_H // bands
    src_per_band = active_lines / bands
    if p.band_scale_us > 0:
        band_scale = p.band_scale_us
    else:
        band_scale = p.full_scale_us / bands
    # Vertical cubic stencil needs up to two more source lines beyond a band's
    # nominal end; model that explicitly.
    stencil_lines = 2.0
    for b in range(bands):
        y0 = b * rows_per_band
        y1 = y0 + rows_per_band
        last_src = (b + 1) * src_per_band + stencil_lines
        if last_src > field_lines:
            last_src = field_lines
        t_band_ready = (first_active + last_src) * line_us + p.pipeline_us + band_scale
        latch = next_latch_us(t_band_ready, phase_us, p)
        for y in range(y0, y1):
            lat[y] = display_time_us(latch, y, p) - capture_time_us(y, p)
    return lat


def summarize(lats: list[float]) -> dict:
    s = sorted(lats)
    n = len(s)
    return {
        "mean_ms": sum(s) / n / 1000.0,
        "p95_ms": s[min(n - 1, int(0.95 * n))] / 1000.0,
        "max_ms": s[-1] / 1000.0,
        "min_ms": s[0] / 1000.0,
    }


def simulate(mode: str, bands: int, p: Params) -> dict:
    all_lats: list[float] = []
    worst_field: dict | None = None
    worst_phase = 0.0
    phases: list[float] = []
    ph = 0.0
    while ph < p.panel_period_us:
        phases.append(ph)
        ph += p.vsync_phase_step_us
    for phase in phases:
        lat = simulate_once(mode, bands, phase, p)
        all_lats.extend(lat)
        field_max = max(lat)
        if worst_field is None or field_max > worst_field["max_latency_us"]:
            worst_field = {
                "phase_us": phase,
                "max_latency_us": field_max,
                "rows_over_25ms": sum(1 for v in lat if v > 25000.0),
                "rows_over_20ms": sum(1 for v in lat if v > 20000.0),
            }
            worst_phase = phase
    s = summarize(all_lats)
    s["worst_field_max_ms"] = worst_field["max_latency_us"] / 1000.0 if worst_field else 0.0
    s["worst_phase_us"] = worst_phase
    s["rows_over_25ms_worst_field"] = worst_field["rows_over_25ms"] if worst_field else 0
    s["mode"] = mode if mode == "full" else f"strips{bands}"
    return s


def self_test() -> int:
    p = Params()
    # Basic sanity: full-frame top-row latency is dominated by waiting for field end.
    assert field_geometry(p)[1] == 262.5
    assert next_latch_us(0.0, 0.0, p) >= LATCH_GUARD_US + 1.0
    assert next_latch_us(1.0, 0.0, p) == PANEL_PERIOD_US
    p60 = Params(panel_period_us=16685.0)
    t60 = next_latch_us(1.0, 0.0, p60)
    assert 15685.0 < t60 <= 16685.0, t60
    # Strips must beat full-frame for worst-case rows under the nominal model.
    full = simulate("full", 0, p)
    s8 = simulate("strips", 8, p)
    s4 = simulate("strips", 4, p)
    assert full["worst_field_max_ms"] > s8["worst_field_max_ms"], (full, s8)
    assert s8["worst_field_max_ms"] <= s4["worst_field_max_ms"] + 0.001, (s8, s4)
    # Pacing lead sweep does not change the ideal latch choice in this model,
    # but validates window arithmetic remains finite.
    for lead in (500.0, 2500.0, 7000.0, 10000.0):
        q = Params(pace_lead_us=lead)
        r = simulate("strips", 8, q)
        assert r["max_ms"] > 0.0
    # A slower pipeline degrades monotonic worst-case latency.
    slow = Params(pipeline_us=p.pipeline_us + 1000.0)
    assert simulate("strips", 8, slow)["worst_field_max_ms"] >= s8["worst_field_max_ms"]
    print("g2_latency_sim self-test: PASS")
    for r in (full, s4, s8):
        print(f"  {r['mode']:8s} mean={r['mean_ms']:5.2f} ms  "
              f"p95={r['p95_ms']:5.2f} ms  worst={r['worst_field_max_ms']:5.2f} ms  "
              f">25ms rows={r['rows_over_25ms_worst_field']}")
    return 0


def main() -> int:
    ap = argparse.ArgumentParser(description=__doc__,
                                 formatter_class=argparse.RawDescriptionHelpFormatter)
    ap.add_argument("--self-test", action="store_true")
    ap.add_argument("--json", action="store_true")
    ap.add_argument("--pipeline-us", type=float, default=Params.pipeline_us)
    ap.add_argument("--full-scale-us", type=float, default=Params.full_scale_us)
    ap.add_argument("--band-scale-us", type=float, default=Params.band_scale_us)
    ap.add_argument("--panel-blank-us", type=float, default=Params.panel_blank_us)
    ap.add_argument("--panel-period-us", type=float, default=Params.panel_period_us)
    ap.add_argument("--std", choices=("ntsc", "pal"), default=Params.standard)
    args = ap.parse_args()
    if args.self_test:
        return self_test()
    p = Params(pipeline_us=args.pipeline_us, full_scale_us=args.full_scale_us,
               band_scale_us=args.band_scale_us, panel_blank_us=args.panel_blank_us,
               panel_period_us=args.panel_period_us, standard=args.std)
    rows = [simulate("full", 0, p), simulate("strips", 4, p),
            simulate("strips", 6, p), simulate("strips", 8, p)]
    if args.json:
        print(json.dumps({"params": asdict(p), "results": rows}, indent=2))
    else:
        print("HOST/OFFLINE timing model (no camera/VTX/RF/optical delays included)")
        print(f"pipeline={p.pipeline_us:.0f}us full_scale={p.full_scale_us:.0f}us "
              f"panel_period={p.panel_period_us:.1f}us panel_blank={p.panel_blank_us:.1f}us "
              f"std={p.standard}")
        print(f"{'mode':8s} {'mean_ms':>8s} {'p95_ms':>8s} {'worst_ms':>9s} "
              f"{'min_ms':>8s} {'>25ms rows':>10s}")
        for r in rows:
            print(f"{r['mode']:8s} {r['mean_ms']:8.2f} {r['p95_ms']:8.2f} "
                  f"{r['worst_field_max_ms']:9.2f} {r['min_ms']:8.2f} "
                  f"{r['rows_over_25ms_worst_field']:10d}")
    return 0


if __name__ == "__main__":
    raise SystemExit(main())
