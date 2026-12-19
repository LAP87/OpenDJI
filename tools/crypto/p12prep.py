#!/usr/bin/env python3
"""Prepare a compact binary config for the HIP PKCS#12 MAC cracker.
Usage: p12prep.py <p12file> <out.cfg>
Layout: 'P12G' | salt_len u8 | salt | digest[20] | iters u32LE | data_len u32LE | data (octet_content)
"""
import sys, struct
sys.path.insert(0, '/tmp/zv900')
from p12crack import parse_pfx

p12, out = sys.argv[1], sys.argv[2]
data = open(p12, 'rb').read()
info = parse_pfx(data)
salt = info['salt']; digest = info['digest']; iters = info['iters']
macdata = info['octet_content']
with open(out, 'wb') as f:
    f.write(b'P12G')
    f.write(bytes([len(salt)])); f.write(salt)
    f.write(digest)
    f.write(struct.pack('<I', iters))
    f.write(struct.pack('<I', len(macdata))); f.write(macdata)
print(f"[*] {p12}: salt={salt.hex()} digest={digest.hex()} iters={iters} macdata={len(macdata)}B -> {out}")
