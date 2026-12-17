"""Offline codec/harness for Goggles 2 (ZV900) head-tracking DUSS events.

All layouts here come from the static reverse engineering of the pulled ZV900
AP binaries (build 10.00.81.84) and the live unit:

* ``dji_sys`` dynamic command table (``sys_eagle_event_start``):
  cmd_set 0x15, id 0x02 -> ``sys_event_cb_gls_imu_status``.
  Payload is ``<int16 yaw, int16 pitch, uint8 mode>`` (5 bytes).  Only mode
  1 and 2 are accepted; any other value is logged and dropped.
* ``sys_imu_ctrl_sched_task`` forwards accepted samples as DUSS 0x04/0x0A
  (``uav_gimbal_set_control_gimbal_angle``) to dst_host 0x0400 (gimbal:0).
* ``libapp_util.so`` (``HeadTrackManager::sendHeadTrackConditionToM7``)
  sends DUSS 0x15/0x08, 2-byte payload ``{condition_type, value}`` to
  dst_host 0x1902 (imu:2), attrib 0x0040.  condition_type 2 is the
  head-track on/off condition used by ``updateHeadTrackStatus``.

This module is dependency-free (stdlib only), so it can be used in unit
tests and fixture generation without a device.
"""

from __future__ import annotations

import argparse
import json
import struct
import sys
from dataclasses import dataclass

# DUSS on-device event header (20 bytes), as used by libduml_frwk.
DUSS_HEADER = struct.Struct("<IHHHHHHI")
DUSS_HEADER_SIZE = DUSS_HEADER.size  # 0x14

# G2 DUSS message ids / destinations.
MSG_GLASS_IMU_STATUS = 0x00150002  # cmd_set 0x15, id 0x02 (MCU -> system:1)
MSG_HEAD_TRACK_CONDITION = 0x00150008  # cmd_set 0x15, id 0x08 (app -> imu:2)
MSG_GIMBAL_CONTROL_ANGLE = 0x0004000A  # cmd_set 0x04, id 0x0A (system -> gimbal:0)

HOST_SYSTEM = 0x1C01  # system_service/system (DUML pack-id 0x3c)
HOST_IMU_MCU = 0x1902  # imu:2 (MCU over ICC ap0-mcu0)
HOST_GIMBAL = 0x0400  # gimbal:0

ATTR_NEED_ACK = 0x0040
ATTR_SEQ = 0x1000

CONDITION_MOTOR_UP = 1
CONDITION_HEAD_TRACK = 2
CONDITION_UAV_SUPPORT = 3

GIMBAL_ANGLE_PAYLOAD_LEN = 0x0C


class DecodeError(ValueError):
    """Raised when a DUSS event or payload cannot be decoded."""


@dataclass(frozen=True)
class DussEvent:
    """A DUSS event message (20-byte header + payload)."""

    msg_id: int
    dst_machine: int = 0
    dst_host: int = 0
    attrib: int = 0
    pad0: int = 0
    seq: int = 0
    pad1: int = 0
    payload: bytes = b""

    def to_bytes(self) -> bytes:
        if len(self.payload) > 0xFFFF:
            raise ValueError("payload too large for DUSS event")
        return DUSS_HEADER.pack(
            self.msg_id,
            self.dst_machine,
            self.dst_host,
            self.attrib,
            self.pad0,
            self.seq,
            self.pad1,
            len(self.payload),
        ) + self.payload

    @classmethod
    def from_bytes(cls, data: bytes) -> "DussEvent":
        if len(data) < DUSS_HEADER_SIZE:
            raise DecodeError("short DUSS header")
        (
            msg_id,
            dst_machine,
            dst_host,
            attrib,
            pad0,
            seq,
            pad1,
            length,
        ) = DUSS_HEADER.unpack_from(data, 0)
        if len(data) != DUSS_HEADER_SIZE + length:
            raise DecodeError(
                f"DUSS length mismatch: header len={length}, frame data={len(data) - DUSS_HEADER_SIZE}"
            )
        return cls(
            msg_id=msg_id,
            dst_machine=dst_machine,
            dst_host=dst_host,
            attrib=attrib,
            pad0=pad0,
            seq=seq,
            pad1=pad1,
            payload=bytes(data[DUSS_HEADER_SIZE:]),
        )


@dataclass(frozen=True)
class GlassImuStatus:
    """Payload of DUSS 0x15/0x02 (glass IMU status from the MCU)."""

    yaw: int
    pitch: int
    mode: int

    PAYLOAD = struct.Struct("<hhB")

    def to_bytes(self) -> bytes:
        if not -0x8000 <= self.yaw <= 0x7FFF:
            raise ValueError("yaw out of signed 16-bit range")
        if not -0x8000 <= self.pitch <= 0x7FFF:
            raise ValueError("pitch out of signed 16-bit range")
        if not 0 <= self.mode <= 0xFF:
            raise ValueError("mode out of uint8 range")
        return self.PAYLOAD.pack(self.yaw, self.pitch, self.mode)

    @classmethod
    def from_bytes(cls, payload: bytes) -> "GlassImuStatus":
        if len(payload) < cls.PAYLOAD.size:
            raise DecodeError("short 0x15/0x02 payload")
        yaw, pitch, mode = cls.PAYLOAD.unpack_from(payload, 0)
        return cls(yaw=yaw, pitch=pitch, mode=mode)

    @property
    def mode_valid(self) -> bool:
        # sys_event_cb_gls_imu_status only queues mode 1 and 2.
        return self.mode in (1, 2)


@dataclass(frozen=True)
class HeadTrackCondition:
    """Payload of DUSS 0x15/0x08 (app -> imu:2)."""

    condition_type: int
    value: int

    def to_bytes(self) -> bytes:
        return bytes((self.condition_type & 0xFF, self.value & 0xFF))

    @classmethod
    def from_bytes(cls, payload: bytes) -> "HeadTrackCondition":
        if len(payload) < 2:
            raise DecodeError("short 0x15/0x08 payload")
        return cls(condition_type=payload[0], value=payload[1])


def build_glass_imu_status_event(
    yaw: int,
    pitch: int,
    mode: int,
    *,
    attrib: int = 0,
    seq: int = 0,
) -> DussEvent:
    """Build a synthetic MCU -> system:1 0x15/0x02 event for offline tests."""
    return DussEvent(
        msg_id=MSG_GLASS_IMU_STATUS,
        dst_host=HOST_SYSTEM,
        attrib=attrib,
        seq=seq,
        payload=GlassImuStatus(yaw, pitch, mode).to_bytes(),
    )


def build_head_track_condition(
    enabled: bool,
    *,
    condition_type: int = CONDITION_HEAD_TRACK,
    seq: int = 0,
    need_ack: bool = True,
) -> DussEvent:
    """Build the G2 0x15/0x08 head-track condition event sent to imu:2."""
    attrib = ATTR_NEED_ACK if need_ack else 0
    return DussEvent(
        msg_id=MSG_HEAD_TRACK_CONDITION,
        dst_host=HOST_IMU_MCU,
        attrib=attrib | (ATTR_SEQ if seq else 0),
        seq=seq,
        payload=HeadTrackCondition(condition_type, 1 if enabled else 0).to_bytes(),
    )


def build_gimbal_angle_event(pitch: int, mode: int) -> DussEvent:
    """Build the G2 0x04/0x0A event emitted by sys_imu_ctrl_sched_task.

    The static code always sends yaw=0 and a 12-byte payload.  Confirmed
    fields: payload[4:6] = int16 pitch, payload[6:8] = 0x0014,
    payload[8] = 0x92 for accepted modes (else 0x02), payload[9] = 2,
    payload[10:12] = 0x0006, payload[0:4] = 0.
    """
    payload = bytearray(GIMBAL_ANGLE_PAYLOAD_LEN)
    struct.pack_into("<h", payload, 4, pitch)
    struct.pack_into("<H", payload, 6, 0x0014)
    payload[8] = 0x92 if mode in (1, 2) else 0x02
    payload[9] = 2
    struct.pack_into("<H", payload, 10, 0x0006)
    return DussEvent(
        msg_id=MSG_GIMBAL_CONTROL_ANGLE,
        dst_host=HOST_GIMBAL,
        attrib=0,
        payload=bytes(payload),
    )


def forward_glass_imu_status(event: DussEvent) -> DussEvent | None:
    """Mirror dji_sys: 0x15/0x02 -> gimbal-angle 0x04/0x0A.

    Returns None when the event is not 0x15/0x02 or has an invalid mode,
    matching the invalid-packet path in sys_imu_ctrl_sched_task.
    """
    if event.msg_id != MSG_GLASS_IMU_STATUS:
        return None
    try:
        status = GlassImuStatus.from_bytes(event.payload)
    except DecodeError:
        return None
    if not status.mode_valid:
        return None
    return build_gimbal_angle_event(status.pitch, status.mode)


def describe_event(event: DussEvent) -> dict:
    """Return a JSON-friendly decoded description for CLI/logs."""
    out = {
        "msg_id": f"0x{event.msg_id:08x}",
        "cmd_set": f"0x{event.msg_id >> 16:02x}",
        "cmd_id": f"0x{event.msg_id & 0xFFFF:04x}",
        "dst_machine": event.dst_machine,
        "dst_host": f"0x{event.dst_host:04x}",
        "attrib": f"0x{event.attrib:04x}",
        "seq": event.seq,
        "len": len(event.payload),
        "payload_hex": event.payload.hex(),
    }
    if event.msg_id == MSG_GLASS_IMU_STATUS:
        try:
            s = GlassImuStatus.from_bytes(event.payload)
            out["glass_imu_status"] = {
                "yaw": s.yaw,
                "pitch": s.pitch,
                "mode": s.mode,
                "mode_valid": s.mode_valid,
            }
        except DecodeError as exc:
            out["error"] = str(exc)
    elif event.msg_id == MSG_HEAD_TRACK_CONDITION:
        try:
            c = HeadTrackCondition.from_bytes(event.payload)
            out["head_track_condition"] = {
                "condition_type": c.condition_type,
                "value": c.value,
            }
        except DecodeError as exc:
            out["error"] = str(exc)
    elif event.msg_id == MSG_GIMBAL_CONTROL_ANGLE and len(event.payload) >= 6:
        out["gimbal_angle_payload"] = {
            "pitch": struct.unpack_from("<h", event.payload, 4)[0],
            "tail_hex": event.payload[6:].hex(),
        }
    return out


def _main(argv: list[str] | None = None) -> int:
    parser = argparse.ArgumentParser(description=__doc__)
    sub = parser.add_subparsers(dest="cmd", required=True)

    p_imu = sub.add_parser("encode-imu", help="encode a 0x15/0x02 glass IMU event")
    p_imu.add_argument("--yaw", type=int, required=True)
    p_imu.add_argument("--pitch", type=int, required=True)
    p_imu.add_argument("--mode", type=int, default=1)

    p_cond = sub.add_parser("encode-condition", help="encode a 0x15/0x08 head-track condition")
    p_cond.add_argument("--on", action="store_true", help="enable head tracking (value=1)")
    p_cond.add_argument("--off", action="store_true", help="disable head tracking (value=0)")
    p_cond.add_argument("--type", type=int, default=CONDITION_HEAD_TRACK)
    p_cond.add_argument("--seq", type=int, default=0)

    p_dec = sub.add_parser("decode", help="decode a hex DUSS event")
    p_dec.add_argument("hex", help="hex bytes of a complete DUSS event (header + payload)")

    p_fwd = sub.add_parser("forward", help="decode 0x15/0x02 and print the 0x04/0x0A forwarding")
    p_fwd.add_argument("hex")

    args = parser.parse_args(argv)
    if args.cmd == "encode-imu":
        ev = build_glass_imu_status_event(args.yaw, args.pitch, args.mode)
        print(ev.to_bytes().hex())
    elif args.cmd == "encode-condition":
        if args.on == args.off:
            parser.error("choose exactly one of --on / --off")
        ev = build_head_track_condition(args.on, condition_type=args.type, seq=args.seq)
        print(ev.to_bytes().hex())
    elif args.cmd == "decode":
        ev = DussEvent.from_bytes(bytes.fromhex(args.hex))
        print(json.dumps(describe_event(ev), indent=2))
    elif args.cmd == "forward":
        ev = DussEvent.from_bytes(bytes.fromhex(args.hex))
        out = forward_glass_imu_status(ev)
        print(json.dumps(describe_event(out) if out else {"forwarded": None}, indent=2))
    return 0


if __name__ == "__main__":
    raise SystemExit(_main(sys.argv[1:]))
