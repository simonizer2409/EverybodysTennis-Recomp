#!/usr/bin/env python3
"""Puts files into an APK and signs it (APK Signature Scheme v2, RSA 2048 / SHA-256). Standard library only.

  apk.py <base.apk> <out.apk> <key file> <path in apk>=<file or folder> ...

The key file is made on the first run and has to stay the same for updates.
"""
import hashlib
import os
import struct
import sys
import zlib

# ---------------------------------------------------------------- RSA and the certificate


def rnd(bits):
    return int.from_bytes(os.urandom((bits + 7) // 8), "big") >> (-bits % 8)


SMALL = [p for p in range(3, 2000, 2) if all(p % q for q in range(3, int(p ** 0.5) + 1, 2))]


def is_prime(n):
    if any(n % p == 0 for p in SMALL):
        return n in SMALL
    d, s = n - 1, 0
    while d % 2 == 0:
        d //= 2
        s += 1
    for _ in range(24):
        x = pow(2 + rnd(n.bit_length()) % (n - 3), d, n)
        if x in (1, n - 1):
            continue
        for _ in range(s - 1):
            x = x * x % n
            if x == n - 1:
                break
        else:
            return False
    return True


def prime(bits):
    while True:
        n = rnd(bits) | (3 << (bits - 2)) | 1
        if n % 65537 != 1 and is_prime(n):
            return n


def load_key(path):
    if os.path.exists(path):
        n, d = (int(x, 16) for x in open(path).read().split())
        return n, d
    p, q = prime(1024), prime(1024)
    n, d = p * q, pow(65537, -1, (p - 1) * (q - 1))
    os.makedirs(os.path.dirname(os.path.abspath(path)), exist_ok=True)
    with open(path, "w") as f:
        f.write(f"{n:x}\n{d:x}\n")
    return n, d


def der(tag, body):
    n = len(body)
    ln = bytes([n]) if n < 128 else (lambda b: bytes([0x80 | len(b)]) + b)(n.to_bytes((n.bit_length() + 7) // 8, "big"))
    return bytes([tag]) + ln + body


def der_int(v):
    return der(2, v.to_bytes(v.bit_length() // 8 + 1, "big"))


def seq(*parts):
    return der(0x30, b"".join(parts))


SHA256_RSA = seq(der(6, bytes.fromhex("2a864886f70d01010b")), der(5, b""))


def rsa_sign(key, data):
    n, d = key
    t = seq(seq(der(6, bytes.fromhex("608648016503040201")), der(5, b"")), der(4, hashlib.sha256(data).digest()))
    em = b"\x00\x01" + b"\xff" * (256 - 3 - len(t)) + b"\x00" + t
    return pow(int.from_bytes(em, "big"), d, n).to_bytes(256, "big")


def public_key(key):
    rsa = seq(der(6, bytes.fromhex("2a864886f70d010101")), der(5, b""))
    return seq(rsa, der(3, b"\x00" + seq(der_int(key[0]), der_int(65537))))


def certificate(key):
    name = seq(der(0x31, seq(der(6, bytes.fromhex("550403")), der(0x0C, b"Everybody's Tennis Recomp (own build)"))))
    tbs = seq(der_int(int.from_bytes(hashlib.sha256(public_key(key)).digest()[:8], "big")), SHA256_RSA, name,
              seq(der(0x17, b"240101000000Z"), der(0x17, b"491231235959Z")), name, public_key(key))
    return seq(tbs, SHA256_RSA, der(3, b"\x00" + rsa_sign(key, tbs)))


# ---------------------------------------------------------------- zip


def parse(data):
    e = data.rfind(b"PK\x05\x06")
    if e < 0:
        raise SystemExit("not an APK")
    count, size, off = struct.unpack_from("<HII", data, e + 10)
    end = off
    if data[off - 16:off] == b"APK Sig Block 42":  # drop the old signature
        end = off - struct.unpack_from("<Q", data, off - 24)[0] - 8
    return data[:end], data[off:off + size], count


def add_files(contents, cd, count, files):
    body, cdir = bytearray(contents), bytearray(cd)
    for name, path in files:
        raw = open(path, "rb").read()
        z = zlib.compressobj(9, zlib.DEFLATED, -15)
        comp = z.compress(raw) + z.flush()
        nm = name.encode()
        meta = struct.pack("<HHHHHIIIHH", 20, 0, 8, 0, 0x5821, zlib.crc32(raw), len(comp), len(raw), len(nm), 0)
        cdir += b"PK\x01\x02" + struct.pack("<H", 20) + meta + struct.pack("<HHHII", 0, 0, 0, 0, len(body)) + nm
        body += b"PK\x03\x04" + meta + nm + comp
        count += 1
    return bytes(body), bytes(cdir), count


# ---------------------------------------------------------------- signature block


def pre(b):
    return struct.pack("<I", len(b)) + b


def sign(contents, cd, count, key):
    def eocd(off):
        return b"PK\x05\x06" + struct.pack("<HHHHIIH", 0, 0, count, count, len(cd), off, 0)

    digests = []
    for part in (contents, cd, eocd(len(contents))):
        for i in range(0, len(part), 1 << 20):
            c = part[i:i + (1 << 20)]
            digests.append(hashlib.sha256(b"\xa5" + struct.pack("<I", len(c)) + c).digest())
    top = hashlib.sha256(b"\x5a" + struct.pack("<I", len(digests)) + b"".join(digests)).digest()
    alg = struct.pack("<I", 0x0103)
    signed = pre(pre(alg + pre(top))) + pre(pre(certificate(key))) + pre(b"")
    signer = pre(signed) + pre(pre(alg + pre(rsa_sign(key, signed)))) + pre(public_key(key))
    value = pre(pre(signer))
    pair = struct.pack("<QI", len(value) + 4, 0x7109871A) + value
    size = struct.pack("<Q", len(pair) + 24)
    block = size + pair + size + b"APK Sig Block 42"
    return contents + block + cd + eocd(len(contents) + len(block))


def expand(name, path):
    """A folder: all its files (without costume.txt, a choice made on the PC)."""
    if not os.path.isdir(path):
        return [(name, path)]
    out = []
    for d, _, files in sorted(os.walk(path)):
        rel = os.path.relpath(d, path).replace(os.sep, "/")
        out += [(name + ("" if rel == "." else "/" + rel) + "/" + f, os.path.join(d, f)) for f in sorted(files) if f != "costume.txt"]
    return out


def main(argv):
    base, out, keyfile = argv[:3]
    files = [f for a in argv[3:] for f in expand(*a.split("=", 1))]
    contents, cd, count = add_files(*parse(open(base, "rb").read()), files)
    data = sign(contents, cd, count, load_key(keyfile))
    with open(out, "wb") as f:
        f.write(data)
    print(f"{out}: {len(data) / 1048576:.1f} MB, {count} files")


main(sys.argv[1:])
