#!/usr/bin/env python3
"""build_xiao.py -- build the XIAO nRF52840 sniffer (incl. TX) with zig cc.

Uses zig from $ZIG, PATH, or the PyPI `ziglang` module.
Outputs build/sniffer_xiao.{elf,bin,uf2}.
"""
import os, shutil, struct, subprocess, sys

HERE = os.path.dirname(os.path.abspath(__file__))
BUILD = os.path.join(HERE, "build")
APP_BASE = 0x00027000          # nrf52840_bl.ld / Seeed XIAO UF2 bootloader layout
UF2_FAMILY = 0x28860045        # Seeed XIAO nRF52840 (as in CURRENT.UF2)
SRCS = ["hw_nrf52840.c", "startup.c", "sniffer_core.c", "sniffer_main.c",
        "libc_min.c", "crypto_sim.c", "usb_cdc.c"]
ARCH = ["-target", "thumb-freestanding-eabi", "-mcpu=cortex_m4", "-mfloat-abi=soft"]
CFLAGS = ARCH + ["-O2", "-Wall", "-Wextra", "-Wno-unused-parameter",
                 "-DNRF52840_XXAA", "-DBOARD_XIAO_NRF52840",
                 "-ffreestanding", "-fno-common",
                 "-ffunction-sections", "-fdata-sections",
                 "-fno-strict-aliasing", "-std=c11", "-g3", "-I."]
LDFLAGS = ARCH + ["-nostartfiles", "-nostdlib",
                  "-Wl,-T,nrf52840_bl.ld", "-Wl,--gc-sections", "-Wl,-e,Reset_Handler"]


def zig_cmd():
    env = os.environ.get("ZIG")
    if env:
        return [env]
    z = shutil.which("zig")
    if z:
        return [z]
    try:
        import ziglang  # noqa: F401
        return [sys.executable, "-m", "ziglang"]
    except Exception:
        print("ERROR: no zig found ($ZIG, PATH, or `pip install ziglang`)", file=sys.stderr)
        raise SystemExit(2)


def run(cmd):
    p = subprocess.run(cmd, cwd=HERE, capture_output=True, text=True)
    if p.stdout.strip():
        print(p.stdout, end="")
    if p.stderr.strip():
        print(p.stderr, end="", file=sys.stderr)
    if p.returncode != 0:
        raise SystemExit("failed: " + " ".join(cmd))


def elf_to_bin(path):
    data = open(path, "rb").read()
    if data[:4] != b"\x7fELF":
        raise SystemExit("not an ELF file")
    e_phoff = struct.unpack_from("<I", data, 28)[0]
    e_phentsize, e_phnum = struct.unpack_from("<HH", data, 42)
    segs = []
    for i in range(e_phnum):
        off = e_phoff + i * e_phentsize
        p_type, p_offset, p_vaddr, p_paddr, p_filesz, p_memsz, _, _ = \
            struct.unpack_from("<IIIIIIII", data, off)
        # The ELF carries a spurious PT_LOAD at 0x20000 (the ELF header mapping).
        # Only segments in the XIAO application flash area belong in the image.
        if p_type == 1 and p_filesz and APP_BASE <= p_paddr < 0x00100000:
            segs.append((p_paddr, p_offset, p_filesz))
    if not segs:
        raise SystemExit("no loadable segments in ELF")
    base = min(s[0] for s in segs)
    top = max(s[0] + s[2] for s in segs)
    flat = bytearray(top - base)
    for paddr, off, filesz in segs:
        flat[paddr - base:paddr - base + filesz] = data[off:off + filesz]
    return bytes(flat), base


def write_uf2(blob, base, path, chunk=256):
    count = (len(blob) + chunk - 1) // chunk
    out = bytearray()
    for i in range(count):
        real = blob[i * chunk:(i + 1) * chunk]
        data = real + b"\xFF" * (chunk - len(real))
        hdr = struct.pack("<IIIIIIII", 0x0A324655, 0x9E5D5157, 0x00002000,
                          base + i * chunk, chunk, i, count, UF2_FAMILY)
        out += hdr + data + b"\0" * (476 - chunk) + struct.pack("<I", 0x0AB16F30)
    open(path, "wb").write(out)


def main():
    zig = zig_cmd() + ["cc"]
    os.makedirs(BUILD, exist_ok=True)
    objs = []
    for src in SRCS:
        obj = os.path.join(BUILD, "xiao_" + os.path.splitext(src)[0] + ".o")
        print("[cc]", src)
        run(zig + CFLAGS + ["-c", src, "-o", obj])
        objs.append(obj)
    elf = os.path.join(BUILD, "sniffer_xiao.elf")
    print("[ld]")
    run(zig + objs + LDFLAGS + ["-o", elf])
    blob, base = elf_to_bin(elf)
    binp = os.path.join(BUILD, "sniffer_xiao.bin")
    open(binp, "wb").write(blob)
    uf2 = os.path.join(BUILD, "sniffer_xiao.uf2")
    write_uf2(blob, base, uf2)
    for f in (elf, binp, uf2):
        print("  %-40s %d" % (f, os.path.getsize(f)))


if __name__ == "__main__":
    main()
