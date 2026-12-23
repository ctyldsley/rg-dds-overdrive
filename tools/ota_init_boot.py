"""Pull a stock init_boot image out of an official Anbernic update.

The DDS downloads its firmware updates as an Android A/B update zip from a plain web address.
Download that zip in a browser, and this rebuilds init_boot from it and checks the result
against the checksum inside the update.

  python tools/ota_init_boot.py update.zip --old init_boot-V1.5.25.img --out init_boot-V1.6.27.img

Updates so far are incremental: they only contain the changes from the previous version, so you
also need the stock init_boot of the version before (--old). A full update needs no --old.
Use --list to see every partition in the update with its expected checksum.

Needs Python 3.9+ and, for incremental updates, the brotli package (pip install brotli).
"""
import argparse, bz2, collections, hashlib, lzma, struct, sys, zipfile


def varint(b, i):
    r = s = 0
    while True:
        c = b[i]; i += 1; r |= (c & 127) << s; s += 7
        if c < 128: return r, i


def message(b):
    """Decode one protobuf message into {field number: [values]}."""
    out, i = collections.defaultdict(list), 0
    while i < len(b):
        tag, i = varint(b, i)
        kind = tag & 7
        if kind == 0: v, i = varint(b, i)
        elif kind == 2: n, i = varint(b, i); v = b[i:i + n]; i += n
        elif kind == 1: v = b[i:i + 8]; i += 8
        elif kind == 5: v = b[i:i + 4]; i += 4
        else: raise ValueError(f"unexpected wire type {kind}")
        out[tag >> 3].append(v)
    return out


def bspatch(old, patch):
    """Apply a BSDIFF40 or BSDF2 patch."""
    def num(b): v = int.from_bytes(b, "little"); return -(v & ~(1 << 63)) if v >> 63 else v
    if patch[:8] == b"BSDIFF40": kinds = (1, 1, 1)
    elif patch[:5] == b"BSDF2": kinds = tuple(patch[5:8])
    else: sys.exit("Unknown patch format in this update.")
    def unpack(kind, data):
        if kind == 0: return data
        if kind == 1: return bz2.decompress(data)
        try: import brotli
        except ImportError: sys.exit("This update needs the brotli package: pip install brotli")
        return brotli.decompress(data)
    lc, ld, size = (num(patch[o:o + 8]) for o in (8, 16, 24))
    ctrl = unpack(kinds[0], patch[32:32 + lc])
    diff = unpack(kinds[1], patch[32 + lc:32 + lc + ld])
    extra = unpack(kinds[2], patch[32 + lc + ld:])
    new, op, dp, ep = bytearray(), 0, 0, 0
    for i in range(0, len(ctrl), 24):
        add, copy, seek = (num(ctrl[i + k:i + k + 8]) for k in (0, 8, 16))
        src = old[op:op + add].ljust(add, b"\0")
        new += bytes((a + b) & 255 for a, b in zip(src, diff[dp:dp + add]))
        new += extra[ep:ep + copy]
        dp += add; ep += copy; op += add + seek
    if len(new) != size: sys.exit("Patch gave the wrong size.")
    return bytes(new)


def main():
    a = argparse.ArgumentParser(description=__doc__, formatter_class=argparse.RawDescriptionHelpFormatter)
    a.add_argument("update"); a.add_argument("--old"); a.add_argument("--out")
    a.add_argument("--partition", default="init_boot"); a.add_argument("--list", action="store_true")
    a = a.parse_args()

    f = open(a.update, "rb")
    info = zipfile.ZipFile(f).getinfo("payload.bin")
    f.seek(info.header_offset + 26)
    n, x = struct.unpack("<HH", f.read(4))
    base = info.header_offset + 30 + n + x           # payload.bin is stored, not compressed
    f.seek(base)
    magic, version, mlen, slen = struct.unpack(">4sQQI", f.read(24))
    if magic != b"CrAU": sys.exit("This zip has no Android update payload in it.")
    man = message(f.read(mlen))
    data = base + 24 + mlen + slen
    block = man[3][0] if man[3] else 4096
    parts = {message(p)[1][0].decode(): message(p) for p in man[13]}

    def about(raw): m = message(raw[0]); return m[1][0], m[2][0].hex()
    if a.list:
        for name, p in parts.items():
            print(f"{name:14} {about(p[7])[1]}  " + (f"from {about(p[6])[1]}" if p[6] else "full image"))
        return
    if a.partition not in parts: sys.exit(f"{a.partition} is not in this update, so it did not change. Use the image from the version before.")
    if not a.out: sys.exit("Say where to save it with --out")
    p = parts[a.partition]
    size, want = about(p[7])
    old = b""
    if p[6]:
        osize, owant = about(p[6])
        if not a.old: sys.exit(f"This update is incremental. Pass the previous stock image with --old (sha256 {owant}).")
        old = open(a.old, "rb").read()[:osize]
        if hashlib.sha256(old).hexdigest() != owant: sys.exit(f"--old is not the image this update expects (sha256 {owant}).")

    new = bytearray(size)
    for raw in p[8]:
        op = message(raw)
        kind = op[1][0] if op[1] else 0
        def extents(field): return [((message(e)[1] or [0])[0] * block, (message(e)[2] or [0])[0] * block) for e in op[field]]
        blob = b""
        if op[3]:
            f.seek(data + (op[2] or [0])[0]); blob = f.read(op[3][0])
            if op[8] and hashlib.sha256(blob).digest() != op[8][0]: sys.exit("A piece of the update arrived damaged. Try again.")
        src = b"".join(old[s:s + l] for s, l in extents(4))
        dst = extents(6)
        if kind == 0: out = blob
        elif kind == 1: out = bz2.decompress(blob)
        elif kind == 8: out = lzma.decompress(blob)
        elif kind == 4: out = src
        elif kind in (6, 7): out = bytes(sum(l for _, l in dst))
        elif kind in (3, 5, 10): out = bspatch(src, blob)
        else: sys.exit(f"This update uses a step ({kind}) this script does not handle.")
        i = 0
        for s, l in dst: new[s:s + l] = out[i:i + l].ljust(l, b"\0"); i += l
    got = hashlib.sha256(new).hexdigest()
    if got != want: sys.exit(f"The result does not match the update's own checksum ({got} instead of {want}). Not saved.")
    open(a.out, "wb").write(new)
    print(f"Saved {a.out}\nsha256 {got} (matches the update)")


main()
