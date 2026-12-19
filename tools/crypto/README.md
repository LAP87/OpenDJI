# crypto — offline PKCS#12 MAC password recovery (HIP/GPU)

`p12gpu.cpp` brute-forces the password of a PKCS#12 file by checking the
RFC 7292 MAC (HMAC-SHA1 over the authsafe octet-string content, key from the
PKCS#12 KDF with ID=3) on an AMD GPU via HIP. Written for the DJI N3
`device.p12` (MAC sha1, iteration 1 — see
[findings/root-and-security/n3-live-oracles-2026-12-19.md](../../findings/root-and-security/n3-live-oracles-2026-12-19.md)
§7), where the TA parses the p12 in the secure world and the password does not
exist in the normal world; recovering it offline would additionally unlock the
3DES-encrypted private-key bag.

Only use on files you own. Validated end-to-end against openssl-generated
known-password files (`-legacy -iter 2048 -nomaciter`) and cross-checked
against the CPU reference implementation behavior on non-matching spaces.

## Files

- `p12prep.py` — parses a .p12 (DER) and emits a compact binary config
  (salt, digest, iteration count, MAC input bytes) for the cracker.
- `p12gpu.cpp` — HIP host + kernel. Candidate generation runs on the GPU
  (index → charset digits), SHA-1/KDF/HMAC in device code, MAC input staged in
  shared memory per work-group.

## Build & run (tested on CachyOS, ROCm 10.2, RX 9070 XT / gfx1201)

```sh
python3 p12prep.py device.p12 device.cfg
hipcc --offload-arch=gfx1201 -O2 p12gpu.cpp -o p12gpu   # via /opt/rocm/bin/hipcc
LD_LIBRARY_PATH=/opt/rocm/lib ./p12gpu device.cfg 'ABC...?!' 1 6
# args: <cfg> <charset> <minlen> <maxlen> [max_candidates_per_len]
```

Measured ~29 M candidates/s on an RX 9070 XT (vs ~57 k/s for the single-thread
CPU reference) — roughly 500x. A 27G-candidate keyspace completes in ~16 min.
Prints `MATCH: <password>` and exits 0 on success; exit 2 = space exhausted.

Note: an earlier optimization pass broke the SHA-1 length encoding (32-bit
shift UB); the length field is computed in 64-bit. If you modify the kernel,
re-validate against a known-password file before trusting negative results.
