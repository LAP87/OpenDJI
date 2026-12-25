#!/usr/bin/env python3
"""Host-side decoder for `codec_ioctl_logger` records and N3 codec/ION ABI.

Read-only/offline.  Logger C source: sdr/codec_ioctl_logger.c; shared ABI:
sdr/codec_abi.h.  Evidence: findings/firmware/n3-dvr-media-storage.md and
findings/mods-and-ui/n3-display-vsync-input-dvr.md.
"""
from __future__ import annotations

import argparse
import json
import struct
import sys
from pathlib import Path
from typing import Iterable, Sequence

SCHEMA = 1

AVC_IOCTLS = {
    0x0000610b: "TRACE",
    0x80086101: "GET_REG_BASE",
    0x80086102: "GET_REG_SIZE",
    0x80086103: "GET_INST_ID",
    0x40086104: "SET_INIT_PAR",
    0x80086105: "RESERVE_CORE",
    0x80086106: "RELEASE_CORE",
    0x80086107: "WAIT_IRQ_NORMAL",
    0x80086108: "WRITE_CHAIN",
    0xc0086109: "WAIT_IRQ_WITH_CHAIN",
    0x8008610a: "GET_IRQ_PARAM",
}
CDMA_IOCTLS = {
    0x80086301: "CDMA_GET_REG_BASE",
    0x80086302: "CDMA_GET_REG_SIZE",
    0x80086303: "CDMA_GET_HEVC0_CHAIN_ADDR",
    0x80086304: "CDMA_GET_HEVC0_CHAIN_SIZE",
    0x80086305: "CDMA_GET_HEVC1_CHAIN_ADDR",
    0x80086306: "CDMA_GET_HEVC1_CHAIN_SIZE",
    0x80086307: "CDMA_GET_R2T_CHAIN_ADDR",
    0x80086308: "CDMA_GET_R2T_CHAIN_SIZE",
    0x80086309: "CDMA_GET_AVC_CHAIN_ADDR",
    0x8008630a: "CDMA_GET_AVC_CHAIN_SIZE",
    0x8008630b: "CDMA_RESERVE_HEVC0_CHAIN",
    0x8008630c: "CDMA_RELEASE_HEVC0_CHAIN",
    0x8008630d: "CDMA_RESERVE_HEVC1_CHAIN",
    0x8008630e: "CDMA_RELEASE_HEVC1_CHAIN",
    0x8008630f: "CDMA_RESERVE_R2T_CHAIN",
    0x80086310: "CDMA_RELEASE_R2T_CHAIN",
    0x80086311: "CDMA_RESERVE_AVC_CHAIN",
    0x80086312: "CDMA_RELEASE_AVC_CHAIN",
    0x80086313: "CDMA_WAIT_IRQ",
}
CDMA_8BYTE_OUT = {
    0x80086301: "reg_base",
    0x80086303: "hevc0_chain_bus_addr",
    0x80086305: "hevc1_chain_bus_addr",
    0x80086307: "r2t_chain_bus_addr",
    0x80086309: "avc_chain_bus_addr",
}
CDMA_4BYTE_OUT = {
    0x80086302: "reg_size",
    0x80086304: "hevc0_chain_buf_size",
    0x80086306: "hevc1_chain_buf_size",
    0x80086308: "r2t_chain_buf_size",
    0x8008630a: "avc_chain_buf_size",
}
ION_IOCTLS = {
    0xc0044901: "ION_FREE",
    0xc0204900: "ION_ALLOC",
    0xc0084904: "ION_SHARE",
    0xc0084905: "ION_IMPORT",
    0xc0084902: "ION_MAP",
    0xc0084907: "ION_SYNC_FD",
    0xc0184900: "ION_ALLOC_FD",
    0xc0104906: "ION_CUSTOM",
}
ION_CUSTOM_GET_PA = 0xc018490a


def _unhex(text: str | None) -> bytes:
    if not text or text == "-":
        return b""
    try:
        return bytes.fromhex(text)
    except ValueError:
        return b""


def parse_log_line(line: str) -> dict[str, object] | None:
    line = line.strip()
    if not line.startswith("odji_ioctl "):
        return None
    rec: dict[str, object] = {"schema": SCHEMA}
    for token in line.split():
        if token == "odji_ioctl":
            continue
        if "=" not in token:
            continue
        k, v = token.split("=", 1)
        if k in ("pid", "tid", "fd", "ret", "v"):
            try:
                rec[k] = int(v, 0)
            except ValueError:
                rec[k] = v
        elif k in ("ts_ns",):
            try:
                rec[k] = int(v)
            except ValueError:
                rec[k] = v
        elif k in ("req", "arg"):
            try:
                rec[k] = int(v, 16)
            except ValueError:
                rec[k] = v
        elif k in ("pre", "post", "inner_pre", "inner_post"):
            rec[k] = _unhex(v)
        else:
            rec[k] = v
    return rec


def decode_enc_init_par(data: bytes) -> dict[str, object]:
    if len(data) < 36:
        return {"valid": False, "error": "short_enc_init_par_expected_36",
                "length": len(data), "raw_hex": data.hex()}
    vals = struct.unpack_from("<IIIIIIIIB", data, 0)
    return {
        "valid": True,
        "enc_width": vals[0],
        "enc_height": vals[1],
        "frame_rate": vals[2],
        "slice_cfg_cnt": vals[3],
        "cfg_num_each_task": vals[4],
        "odd_even_mode": vals[5],
        "drv_work_mode": vals[6],
        "dvfs_enable": vals[7],
        "slice_rdy_check_enable": bool(vals[8]),
    }


def decode_cmd_node(data: bytes) -> dict[str, object]:
    if len(data) < 264:
        return {"valid": False, "error": "short_cmd_node_expected_264",
                "length": len(data), "raw_hex": data.hex()}
    (inst_id, res0, enc_num, send_otc, process_oct, hardlink, r2t,
     r2t_mask, h264_mask, wait_mask, slice_cfg, slice_rdy_cnt) = \
        struct.unpack_from("<IIQQQIIIIIII", data, 0)
    sizes = list(struct.unpack_from("<16I", data, 60))
    reserved1 = struct.unpack_from("<I", data, 124)[0]
    pts = list(struct.unpack_from("<16Q", data, 128))
    irq_status, res2 = struct.unpack_from("<II", data, 256)
    return {
        "valid": True,
        "inst_id": inst_id,
        "reserved0": res0,
        "enc_num": enc_num,
        "send_otc_us": send_otc,
        "process_oct_us": process_oct,
        "hardlink_enable": hardlink,
        "r2t_enable": r2t,
        "ctx_id_mask_r2t": r2t_mask,
        "ctx_id_mask_h264": h264_mask,
        "avc_wait_irq_id_mask": wait_mask,
        "slice_cfg_cnt": slice_cfg,
        "irq_slice_rdy_cnt": slice_rdy_cnt,
        "irq_slice_size": sizes,
        "reserved1": reserved1,
        "irq_slice_pts": pts,
        "irq_status": irq_status,
        "reserved2": res2,
    }


def decode_ion_alloc(data: bytes) -> dict[str, object]:
    if len(data) < 32:
        return {"valid": False, "error": "short_ion_allocation_expected_32",
                "length": len(data), "raw_hex": data.hex()}
    length, align, mask, flags, handle, reserved = struct.unpack_from("<QQIIiI", data, 0)
    return {
        "valid": True,
        "len": length,
        "align": align,
        "heap_id_mask": mask,
        "flags": flags,
        "handle": handle,
        "reserved": reserved,
    }


def decode_ion_handle_fd(data: bytes) -> dict[str, object]:
    if len(data) < 8:
        return {"valid": False, "error": "short_ion_handle_fd_expected_8",
                "length": len(data), "raw_hex": data.hex()}
    handle, fd = struct.unpack_from("<Ii", data, 0)
    return {"valid": True, "handle": handle, "fd": fd}


def decode_ion_custom(rec: dict[str, object]) -> dict[str, object]:
    pre = rec.get("pre", b"")
    post = rec.get("post", b"")
    if not isinstance(pre, (bytes, bytearray)) or len(pre) < 16:
        return {"valid": False, "error": "short_ion_custom_expected_16",
                "length": len(pre) if isinstance(pre, (bytes, bytearray)) else 0}
    cmd, reserved, ptr = struct.unpack_from("<IIQ", pre, 0)
    out: dict[str, object] = {
        "valid": True,
        "cmd": cmd,
        "reserved": reserved,
        "arg_ptr": ptr,
    }
    if cmd == ION_CUSTOM_GET_PA:
        inner_pre = rec.get("inner_pre", b"")
        inner_post = rec.get("inner_post", b"")
        if isinstance(inner_pre, (bytes, bytearray)) and len(inner_pre) >= 24:
            share_fd, r0, phys_pre, r1 = struct.unpack_from("<IIQQ", inner_pre, 0)
            out["get_pa_pre"] = {
                "valid": True, "share_fd": share_fd, "reserved0": r0,
                "phys_addr": phys_pre, "reserved1": r1,
            }
        else:
            out["get_pa_pre"] = {"valid": False, "error": "short_inner_expected_24"}
        if isinstance(inner_post, (bytes, bytearray)) and len(inner_post) >= 24:
            share_fd, r0, phys_post, r1 = struct.unpack_from("<IIQQ", inner_post, 0)
            out["get_pa_post"] = {
                "valid": True, "share_fd": share_fd, "reserved0": r0,
                "phys_addr": phys_post, "reserved1": r1,
            }
        else:
            out["get_pa_post"] = {"valid": False, "error": "short_inner_expected_24"}
    return out


def decode_record(rec: dict[str, object]) -> dict[str, object]:
    req = rec.get("req")
    pre = rec.get("pre", b"")
    post = rec.get("post", b"")
    if not isinstance(pre, (bytes, bytearray)):
        pre = b""
    if not isinstance(post, (bytes, bytearray)):
        post = b""
    out = {k: v for k, v in rec.items()
           if k not in ("pre", "post", "inner_pre", "inner_post")}
    out["pre_hex"] = bytes(pre).hex()
    out["post_hex"] = bytes(post).hex()
    if "inner_pre" in rec:
        ip = rec["inner_pre"]
        out["inner_pre_hex"] = bytes(ip).hex() if isinstance(ip, (bytes, bytearray)) else ""
    if "inner_post" in rec:
        ip = rec["inner_post"]
        out["inner_post_hex"] = bytes(ip).hex() if isinstance(ip, (bytes, bytearray)) else ""
    if not isinstance(req, int):
        return out
    out["ioctl_name"] = (AVC_IOCTLS.get(req) or CDMA_IOCTLS.get(req) or
                         ION_IOCTLS.get(req) or "UNKNOWN")
    if req == 0x40086104:
        out["decoded"] = {"enc_init_par": decode_enc_init_par(pre)}
    elif req in (0x80086108,):
        out["decoded"] = {"cmd_node_in": decode_cmd_node(pre)}
    elif req == 0xc0086109:
        out["decoded"] = {"cmd_node_in": decode_cmd_node(pre),
                          "cmd_node_out": decode_cmd_node(post)}
    elif req == 0x8008610a:
        out["decoded"] = {"cmd_node_out": decode_cmd_node(post)}
    elif req == 0x80086101:
        out["decoded"] = {"reg_base": int.from_bytes((post or pre)[:8], "little") if len(post or pre) >= 8 else None}
    elif req in CDMA_8BYTE_OUT:
        src = post if len(post) >= 8 and rec.get("ret") == 0 else pre
        out["decoded"] = {CDMA_8BYTE_OUT[req]: int.from_bytes(src[:8], "little") if len(src) >= 8 else None}
    elif req in CDMA_4BYTE_OUT:
        src = post if len(post) >= 4 and rec.get("ret") == 0 else pre
        out["decoded"] = {CDMA_4BYTE_OUT[req]: int.from_bytes(src[:4], "little") if len(src) >= 4 else None}
    elif req in (0x80086102, 0x80086103, 0x80086105, 0x80086106, 0x80086107):
        src = post if len(post) >= 4 and rec.get("ret") == 0 else pre
        out["decoded"] = {"u32": int.from_bytes(src[:4], "little") if len(src) >= 4 else None}
    elif req in CDMA_IOCTLS and 0x8008630b <= req <= 0x80086313:
        src = post if len(post) >= 4 and rec.get("ret") == 0 else pre
        out["decoded"] = {"u32": int.from_bytes(src[:4], "little") if len(src) >= 4 else None}
    elif req == 0xc0204900:
        out["decoded"] = {"ion_alloc_pre": decode_ion_alloc(pre),
                          "ion_alloc_post": decode_ion_alloc(post)}
    elif req == 0xc0084904:
        out["decoded"] = {"ion_handle_fd_pre": decode_ion_handle_fd(pre),
                          "ion_handle_fd_post": decode_ion_handle_fd(post)}
    elif req == 0xc0104906:
        out["decoded"] = {"ion_custom": decode_ion_custom(rec)}
    return out


def decode_lines(lines: Iterable[str]) -> list[dict[str, object]]:
    out: list[dict[str, object]] = []
    for line in lines:
        rec = parse_log_line(line)
        if rec is not None:
            out.append(decode_record(rec))
    return out


def _selftest() -> int:
    node = bytearray(264)
    struct.pack_into("<I", node, 0, 7)
    struct.pack_into("<Q", node, 8, 0x1122334455667788)
    struct.pack_into("<I", node, 60, 10)
    struct.pack_into("<I", node, 120, 160)
    struct.pack_into("<Q", node, 128, 1000)
    struct.pack_into("<Q", node, 248, 9000)
    struct.pack_into("<I", node, 256, 1)
    d = decode_cmd_node(bytes(node))
    assert d["valid"] and d["inst_id"] == 7 and d["enc_num"] == 0x1122334455667788
    assert d["irq_slice_size"][0] == 10 and d["irq_slice_size"][15] == 160
    assert d["irq_slice_pts"][0] == 1000 and d["irq_slice_pts"][15] == 9000
    assert d["irq_status"] == 1

    init = bytearray(36)
    struct.pack_into("<IIIIIIIIB", init, 0, 640, 288, 50, 1, 1, 0, 0, 0, 1)
    di = decode_enc_init_par(bytes(init))
    assert di["valid"] and di["enc_width"] == 640 and di["enc_height"] == 288
    assert di["frame_rate"] == 50 and di["slice_rdy_check_enable"] is True

    line = ("odji_ioctl v=1 ts_ns=1 pid=2 tid=3 fd=4 path=/dev/null "
            "req=0x40086104 arg=0x1000 ret=-1 pre=" + init.hex() +
            " post=" + init.hex() + " inner_pre=- inner_post=-")
    recs = decode_lines([line])
    assert len(recs) == 1 and recs[0]["ioctl_name"] == "SET_INIT_PAR"
    json.dumps(recs)  # decoded output must be JSON-serializable
    assert recs[0]["decoded"]["enc_init_par"]["enc_width"] == 640

    alloc = bytearray(32)
    struct.pack_into("<QQIIiI", alloc, 0, 1116000, 4096, 0xff04, 0, 5, 0)
    da = decode_ion_alloc(bytes(alloc))
    assert da["valid"] and da["len"] == 1116000 and da["heap_id_mask"] == 0xff04 and da["handle"] == 5
    print("n3_codec_log selftest: ALL PASS")
    return 0


def main(argv: Sequence[str] | None = None) -> int:
    ap = argparse.ArgumentParser(description=__doc__)
    sub = ap.add_subparsers(dest="cmd", required=True)
    sub.add_parser("selftest")
    p = sub.add_parser("decode")
    p.add_argument("log", type=Path)
    p.add_argument("--json", action="store_true", help="emit JSON records (default: one per line)")
    args = ap.parse_args(argv)
    if args.cmd == "selftest":
        return _selftest()
    with args.log.open(errors="replace") as f:
        recs = decode_lines(f)
    if args.json:
        print(json.dumps(recs, indent=2, sort_keys=True))
    else:
        for rec in recs:
            print(json.dumps(rec, sort_keys=True))
    return 0


if __name__ == "__main__":
    raise SystemExit(main())
