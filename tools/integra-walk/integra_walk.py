#!/usr/bin/env python3
"""integra_walk - DJI Goggles Integra (ZV901) upgrade-walk tool
FileTrans -> upgrade-service walk over raw DUML on USB interface 4.

Self-contained tool for the upgrade-walk method (see README.md).

Usage:
  python integra_walk.py preflight          # passive RX census, no traffic
  python integra_walk.py walk               # full proven chain
  python integra_walk.py walk --cfg FILE    # use this signed cfg instead of
                                            # pulling the stock one via adb

Dependencies: pyusb; a libusb-win32 (libusb0) binding on the goggles'
interface 4; adb on PATH (only `walk` needs it, to fetch the stock cfg).

Protocol essentials (all verified live):
  DUML frame: 55 | len_lo len_hi(0x04 flag) | crc8 | src dst seq_lo seq_hi
              ack cmd_set cmd_id | payload | crc16_lo crc16_hi
  crc8: poly 0x8C reflected, init 0x77 | crc16: poly 0x8408 reflected, init 0x3692
  cmd_set 0x00, cmd_id 0x2A, dst 0xBC = FileTrans:
          op1 announce [01][size LE32][nlen][name][00][01][01]
          op4 data [04][idx LE32][chunk]; op3 md5 [03][16B]
  cmd_set 0x00, dst 0xBC: 0x83 enter [action]; 0x84 negotiate; 0x85 finish
  Status pushes: src 0xBC cid 0x42 [stage][seq][cnt]...
  NEVER send 0x83 payload [04] to "check status" - on 01.11 it ENTERS the
  action-4 lane (payload byte = action selector).
"""
import argparse
import hashlib
import json
import os
import struct
import subprocess
import sys
import time
import zlib

import usb.core
import usb.util

VID = 0x2CA3
PIDS = (0x0020, 0x0021)          # stock / adb-composition PIDs
IFACE = 4
EP_OUT, EP_IN = 0x04, 0x85
SRC = 0x2A                       # PC bulk peer
WHISPY = "whispy"                # log-file tag (every run carries it)
HERE = os.path.dirname(os.path.abspath(__file__))
LOGDIR = os.path.join(HERE, "logs")


# ----------------------------------------------------------- CRC tables
def _mk_table(poly, width):
    t = []
    for i in range(256):
        c = i
        for _ in range(8):
            c = (c >> 1) ^ poly if c & 1 else c >> 1
        t.append(c & ((1 << width) - 1))
    return t


_T8 = _mk_table(0x8C, 8)
_T16 = _mk_table(0x8408, 16)


def crc8(data, init=0x77):
    c = init
    for b in data:
        c = _T8[(c ^ b) & 0xFF]
    return c


def crc16(data, init=0x3692):
    c = init
    for b in data:
        c = _T16[(c ^ b) & 0xFF] ^ (c >> 8)
    return c & 0xFFFF


# ----------------------------------------------------------- framing
def build_frame(src, dst, cs, ci, payload=b"", seq=1, ack=0x40):
    body = bytes([src, dst, seq & 0xFF, (seq >> 8) & 0xFF,
                  ack, cs, ci]) + payload
    n = len(body) + 6
    hdr = bytes([0x55, n & 0xFF, ((n >> 8) & 0x03) | 0x04])
    f = hdr + bytes([crc8(hdr)]) + body
    c = crc16(f)
    return f + bytes([c & 0xFF, (c >> 8) & 0xFF])


def parse_frame(fr):
    if len(fr) < 12 or fr[0] != 0x55:
        return None
    whole = (fr[1] | (fr[2] << 8)) & 0x3FF
    if whole < 12 or len(fr) < whole:
        return None
    body = fr[4:whole - 2]
    if len(body) < 7:
        return None
    want = crc16(fr[:whole - 2])
    got = fr[whole - 2] | (fr[whole - 1] << 8)
    return {"src": body[0], "dst": body[1],
            "seq": body[2] | (body[3] << 8), "ack": body[4],
            "set": body[5], "cid": body[6], "payload": body[7:],
            "crc_ok": got == want, "whole": whole}


def make_zip(entries):
    """Stored (uncompressed) ZIP; entries = [(name_bytes, data_bytes)]."""
    out = bytearray()
    central = bytearray()
    for name, data in entries:
        crc = zlib.crc32(data) & 0xFFFFFFFF
        off = len(out)
        out += struct.pack("<IHHHHHIIIHH", 0x04034B50, 20, 0, 0, 0, 0,
                           crc, len(data), len(data), len(name), 0)
        out += name + data
        central += struct.pack("<IHHHHHHIIIHHHHHII", 0x02014B50, 20, 20,
                               0, 0, 0, 0, crc, len(data), len(data),
                               len(name), 0, 0, 0, 0, off, 0) + name
    cd = len(out)
    out += central
    out += struct.pack("<IHHHHIIH", 0x06054B50, 0, 0, len(entries),
                       len(entries), len(central), cd, 0)
    return bytes(out)


# ----------------------------------------------------------- infra
def log(msg):
    print("[%s] %s" % (time.strftime("%H:%M:%S"), msg), flush=True)


class JLog(object):
    def __init__(self, tag):
        os.makedirs(LOGDIR, exist_ok=True)
        self.path = os.path.join(
            LOGDIR, "%s_%s.jsonl" % (tag, time.strftime("%Y%m%dT%H%M%SZ")))
        self.fh = open(self.path, "a")

    def w(self, rec):
        rec["t"] = time.strftime("%H:%M:%S")
        self.fh.write(json.dumps(rec, default=str) + "\n")
        self.fh.flush()


class Drop(Exception):
    pass


def usb_backend():
    # libusb1 (WinUSB/libusbK) returns errno 13 on this host's binding;
    # libusb-win32 (libusb0.sys) is the working stack. See README.
    import usb.backend.libusb0 as lb0
    return lb0.get_backend()


def _find_goggles():
    # pyusb's idProduct filter is unreliable on the libusb0 backend with
    # this composite device; filter manually instead.
    dev = usb.core.find(idVendor=VID, backend=usb_backend())
    if dev is not None and dev.idProduct in PIDS:
        return dev
    return None


def alive():
    try:
        return _find_goggles() is not None
    except Exception:
        return False


class Link(object):
    def __init__(self):
        self.dev = None
        self.buf = b""
        self.seq = 0x7F00
        self.jlog = JLog(WHISPY)

    def open(self):
        dev = _find_goggles()
        if dev is None:
            raise SystemExit("goggles not found (VID %04x) - plug in"
                             % VID)
        self.dev = dev
        try:
            dev.set_configuration()
        except usb.core.USBError:
            pass
        usb.util.claim_interface(dev, IFACE)
        log("opened %04x:%04x IF%d EP %#04x/%#04x"
            % (dev.idVendor, dev.idProduct, IFACE, EP_OUT, EP_IN))

    def send(self, dst, cid, payload=b"", src=SRC, ack=0x40, cs=0x00):
        self.seq = (self.seq + 1) & 0xFFFF
        fr = build_frame(src, dst, cs, cid, payload, seq=self.seq, ack=ack)
        self.jlog.w({"phase": "tx", "dst": "%02x" % dst,
                     "set": "%02x" % cs, "cid": "%02x" % cid,
                     "len": len(payload)})
        self.dev.write(EP_OUT, fr, timeout=3000)
        return fr

    def pump(self, seconds):
        evs = []
        end = time.time() + seconds
        while time.time() < end:
            if not alive():
                raise Drop("device left the bus")
            try:
                chunk = bytes(self.dev.read(EP_IN, 1024, timeout=100))
            except Exception:
                continue
            self.buf += chunk
            while True:
                i = self.buf.find(b"\x55")
                if i < 0:
                    self.buf = b""
                    break
                if i:
                    self.buf = self.buf[i:]
                if len(self.buf) < 12:
                    break
                whole = (self.buf[1] | (self.buf[2] << 8)) & 0x3FF
                if whole < 12 or len(self.buf) < whole:
                    self.buf = self.buf[1:]
                    continue
                fr = self.buf[:whole]
                if crc8(fr[0:3]) != fr[3]:
                    self.buf = self.buf[whole:]
                    continue          # header CRC8 failure: drop frame
                p = parse_frame(fr)
                if p is None or not p["crc_ok"]:
                    self.buf = self.buf[1:]
                    continue          # payload CRC16 failure: resync past it
                self.buf = self.buf[whole:]
                evs.append(p)
                self.jlog.w({"phase": "rx", "src": "%02x" % p["src"],
                             "dst": "%02x" % p["dst"],
                             "set": "%02x" % p["set"],
                             "cid": "%02x" % p["cid"],
                             "ack": "%02x" % p["ack"],
                             "pay": bytes(p["payload"])[:48].hex()})
        return evs


def push_file(link, name, data):
    """FileTrans push to /blackbox/upgrade/<name> (charset: no '/', no '..')."""
    n = len(data)
    log("push %-42s %d bytes" % (name.decode(), n))
    link.send(0xBC, 0x2A,
              bytes([0x01]) + n.to_bytes(4, "little") +
              bytes([len(name)]) + name + bytes([0x00, 0x01, 0x01]))
    evs = link.pump(2.5)
    grant = next((bytes(p["payload"]).hex() for p in evs
                  if p["src"] == 0xBC and p["cid"] == 0x2A), "NONE")
    if not grant.startswith("00"):
        raise Drop("no push grant for %s (%s)" % (name, grant))
    PKT = 980
    for idx in range((n + PKT - 1) // PKT):
        link.send(0xBC, 0x2A,
                  bytes([0x04]) + idx.to_bytes(4, "little") +
                  data[idx * PKT:(idx + 1) * PKT])
        link.pump(0.05)
    time.sleep(0.6)
    link.send(0xBC, 0x2A, bytes([0x03]) + hashlib.md5(data).digest())
    evs = link.pump(2.5)
    ck = next(((bytes(p["payload"]).hex(), "%02x" % p["payload"][0]) for p in evs
               if p["src"] == 0xBC and p["cid"] == 0x2A
               and p["payload"]), ("?", "?"))
    log("  checksum: %s" % ck[1])
    if ck[1] != "00":
        raise Drop("push failed for %s: checksum reply %s (payload %s)"
                   % (name, ck[1], ck[0]))
    return ck[1]


def oracle(link, path):
    """0x5D op8 file-existence oracle (src 0x0A)."""
    pb = path.encode()
    link.send(0x5D, 0x2A, bytes([0x08, len(pb)]) + pb +
              bytes.fromhex("090104"), src=0x0A)
    evs = link.pump(2.0)
    ans = next((bytes(p["payload"])[:2].hex() for p in evs
                if p["src"] == 0x5D), None)
    return {"d6": "EXISTS", "df": "missing", "e3": "DIR"}.get(
        (ans or "?")[:2], ans or "silent")


def get_stock_cfg(offline=False):
    """Stock signed cfg: from a user-provided file, else via adb.

    No DJI binary is redistributed with this tool. The goggle (2805)
    module in DJI's downloadable packages is encrypted, so the cfg is
    NOT extractable from there without the device keys. Sources:
    (a) root-ADB pull of /blackbox/upgrade/part_b/zv901.cfg.sig, or
    (b) reconstruct it from a USB capture of the device's own OTA push.
    Put your own zv901.cfg.sig (IM*H container) at files/zv901.cfg.sig
    or pass --cfg. It must match your firmware version's config md5.
    """
    bundled = os.path.join(HERE, "files", "zv901.cfg.sig")
    if offline or not _adb_ok():
        if not os.path.exists(bundled):
            sys.exit("no cfg: extract zv901.cfg.sig from your firmware "
                     "package into files/ or pass --cfg (see README)")
        b = open(bundled, "rb").read()
        log("local stock cfg (%d B, md5 %s)" %
            (len(b), hashlib.md5(b).hexdigest()))
        log("NOTE: verifies only on fw versions whose config md5 matches")
        return b
    out = os.path.join(LOGDIR, "stock_zv901.cfg.sig")
    for src in ("/blackbox/upgrade/part_b/zv901.cfg.sig",
                "/blackbox/upgrade/part_a/zv901.cfg.sig",
                "/data/upgrade/zv901/zv901.cfg.sig"):
        r = subprocess.run(["adb", "pull", src, out],
                           capture_output=True, text=True)
        if r.returncode == 0 and os.path.exists(out):
            b = open(out, "rb").read()
            if b[:4] != b"IM*H" or len(b) != 3200:
                log("adb-pulled %s is not a 3200 B IM*H cfg - skipping"
                    % src)
                continue
            log("stock cfg from %s (%d B, md5 %s)"
                % (src, len(b), hashlib.md5(b).hexdigest()))
            return b
    log("adb fetch failed - falling back to the local cfg file")
    return get_stock_cfg(offline=True)


def _adb_ok():
    try:
        r = subprocess.run(["adb", "get-state"], capture_output=True,
                           text=True, timeout=10)
        return r.returncode == 0 and "device" in r.stdout
    except Exception:
        return False


# ----------------------------------------------------------- commands
def cmd_preflight(args):
    link = Link()
    link.open()
    log("passive RX 30 s (expect ambient 0x0E/0x43 + 0xBC/0x81, no 0x42 storm)")
    hist = {}
    for p in link.pump(30):
        k = "%02x->%02x %02x/%02x" % (p["src"], p["dst"],
                                      p["set"], p["cid"])
        hist[k] = hist.get(k, 0) + 1
    storm = any(k.endswith("42") and v > 5 for k, v in hist.items())
    log("hist: %s" % hist)
    log("ghost-upgrade storm: %s" % ("YES - reboot first" if storm
                                     else "no (clean)"))
    r = subprocess.run(["adb", "shell", "getprop dji.prop.upgrade_status"],
                       capture_output=True, text=True)
    log("device upgrade_status: %s" % r.stdout.strip())
    print("PREFLIGHT DONE")


def cfg_version(cfg):
    """Firmware version the cfg targets: read from the IM*H CNFG XML region.

    Layout (RUN-verified): 224 B header + 384 B RSA-3072 signature, XML
    starts at offset 608 and is plaintext. Returns e.g. '01.11.0000'.
    """
    import re
    m = re.search(rb'firmware formal="([0-9.]+)"', cfg[608:])
    return m.group(1).decode() if m else None


def device_cfg_md5():
    """MD5 of the device's own stock cfg via adb (build-specific witness)."""
    out = os.path.join(LOGDIR, "device_zv901.cfg.sig")
    for src in ("/blackbox/upgrade/part_a/zv901.cfg.sig",
                "/blackbox/upgrade/part_b/zv901.cfg.sig"):
        r = subprocess.run(["adb", "pull", src, out],
                           capture_output=True, text=True, timeout=30)
        if r.returncode == 0 and os.path.exists(out):
            b = open(out, "rb").read()
            if b[:4] == b"IM*H":
                return hashlib.md5(b).hexdigest()
    return None


def cmd_walk(args):
    cfg = open(args.cfg, "rb").read() if args.cfg else get_stock_cfg()
    if cfg[:4] != b"IM*H":
        sys.exit("ABORT: cfg is not an IM*H container (signed)")
    if len(cfg) != 3200:
        log("WARNING: cfg is %d B, stock zv901.cfg.sig is 3200 B" % len(cfg))
    ver = cfg_version(cfg)
    log("cfg targets firmware version: %s" % (ver or "unreadable - verify "
                                              "manually before continuing"))
    dev_md5 = device_cfg_md5() if _adb_ok() else None
    if dev_md5 and dev_md5 != hashlib.md5(cfg).hexdigest():
        sys.exit("ABORT: cfg md5 %s != device's own stock cfg md5 %s - "
                 "wrong build (verify-failure path deletes /data files)"
                 % (hashlib.md5(cfg).hexdigest(), dev_md5))
    if not args.yes:
        log("WALK will write to /blackbox/upgrade/, drive the stock "
            "upgrade service, and a verification failure triggers the "
            "/data janitor (deletes /data/enable_uvc - root ADB gone "
            "at next boot on rooted units). No flash/partition writes.")
        try:
            if input("proceed? [y/N] ").strip().lower() != "y":
                sys.exit("aborted by user")
        except EOFError:
            sys.exit("aborted (no tty; pass --yes to proceed)")
    zipb = make_zip([(b"zv901.cfg.sig", cfg),
                     (b"pad.bin", bytes(1024))])
    zip_md5 = hashlib.md5(zipb).digest()
    link = Link()
    link.open()
    out = {}
    try:
        # 1. enter the external upgrade lane (action 4 = standard)
        link.send(0xBC, 0x83, b"\x04")
        evs = link.pump(3.0)
        ea = next((bytes(p["payload"]).hex() for p in evs
                   if p["src"] == 0xBC and p["cid"] == 0x83), "-")
        log("enter[04]: %s" % ea)
        out["enter"] = ea
        if ea != "00070001":
            raise SystemExit("ABORT: enter refused (ghost session? "
                             "reboot the goggles)")
        # 2. transfer bursts
        push_file(link, b"dji_system.bin", zipb)
        push_file(link, b"zz.sig", b"seed\n")
        push_file(link, b"zv901.cfg.sig", cfg)     # survives the mv wipe
        # 3. negotiate (13 B: tag, size LE32, store LE32, cap 0x0008, 0, type 2)
        neg = (bytes([0x00]) + len(zipb).to_bytes(4, "little") +
               bytes(4) + bytes([0x08, 0x00]) + bytes([0x00]) +
               bytes([0x02]))
        link.send(0xBC, 0x84, neg)
        r84 = next((bytes(p["payload"]).hex() for p in link.pump(15)
                    if p["cid"] == 0x84 and p["ack"] == 192), None)
        log("negotiate 1: %s" % r84)
        out["neg1"] = r84
        if not r84 or not r84.startswith("00"):
            raise SystemExit("ABORT: negotiate refused")
        push_file(link, b"dji_system.bin", zipb)   # burst B
        link.send(0xBC, 0x84, neg)                 # byte-identical replay gate
        r84b = next((bytes(p["payload"]).hex() for p in link.pump(6)
                     if p["cid"] == 0x84 and p["ack"] == 192), None)
        log("negotiate replay: %s" % r84b)
        out["neg2"] = r84b
        if not (r84b or "").startswith("00"):
            raise SystemExit("ABORT: status drifted between negotiates")
        # 4. single finish: [md5][01][peer path]
        link.send(0xBC, 0x85, zip_md5 + bytes([0x01]) +
                  b"blackbox/upgrade/dji_system.bin\x00")
        r85 = None
        t0 = time.time()
        while time.time() < t0 + 25 and not r85:
            for p in link.pump(0.4):
                if p["src"] == 0xBC and p["cid"] == 0x85 and p["ack"] == 192:
                    r85 = bytes(p["payload"]).hex()
        log("finish: %s" % r85)
        out["r85"] = r85
        # 5. census - T2 present within a few ticks == walk succeeded
        census = {}
        for tick in range(15):
            o_t2 = oracle(link, "/data/upgrade/unsignimgs/temp_0000.xml")
            o_zz = oracle(link, "/blackbox/upgrade/zz.sig")
            if "EXISTS" in o_t2:
                census["cfg_unsigned_out"] = "tick%d" % tick
                break
            if "missing" in o_zz:
                census.setdefault("zz_moved", "tick%d" % tick)
        out["census"] = census
        log("census: %s" % census)
        if "cfg_unsigned_out" in census:
            log("WALK SUCCEEDED (config verified, unsigned and parsed)")
        else:
            log("walk did not reach parse - inspect logs/ and the on-device "
                "/blackbox/system/upgrade.log; if it was a verify failure, "
                "re-touch /data/enable_uvc (the failure janitor deletes it)")
    finally:
        try:
            usb.util.dispose_resources(link.dev)
        except Exception:
            pass
    print("WALK DONE", out)


def main():
    ap = argparse.ArgumentParser(description=__doc__.splitlines()[1])
    ap.add_argument("command", choices=["preflight", "walk"])
    ap.add_argument("--cfg", help="signed IM*H zv901.cfg.sig to push")
    ap.add_argument("--yes", action="store_true",
                    help="skip the walk confirmation prompt")
    args = ap.parse_args()
    {"preflight": cmd_preflight, "walk": cmd_walk}[args.command](args)


if __name__ == "__main__":
    main()
