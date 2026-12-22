"""Small 4x4 matrix / quaternion helpers for the PS2 skeleton (row vectors, row-major, like the MDL)."""
import math


def mul(a, b):
    return [sum(a[i * 4 + k] * b[k * 4 + j] for k in range(4)) for i in range(4) for j in range(4)]


def inv(m):
    """inverse of an affine matrix (general 3x3 part)"""
    a, b, c = m[0:3]; d, e, f = m[4:7]; g, h, i = m[8:11]; t = m[12:15]
    det = a * (e * i - f * h) - b * (d * i - f * g) + c * (d * h - e * g)
    r = [(e * i - f * h) / det, (c * h - b * i) / det, (b * f - c * e) / det,
         (f * g - d * i) / det, (a * i - c * g) / det, (c * d - a * f) / det,
         (d * h - e * g) / det, (b * g - a * h) / det, (a * e - b * d) / det]
    ti = [-(t[0] * r[k] + t[1] * r[3 + k] + t[2] * r[6 + k]) for k in range(3)]
    return [r[0], r[1], r[2], 0, r[3], r[4], r[5], 0, r[6], r[7], r[8], 0, ti[0], ti[1], ti[2], 1]


def quat_mat(q, t=(0, 0, 0)):
    """quaternion (x, y, z, w) + translation -> 4x4 for row vectors"""
    x, y, z, w = q
    n = math.sqrt(x * x + y * y + z * z + w * w) or 1
    x, y, z, w = x / n, y / n, z / n, w / n
    return [1 - 2 * (y * y + z * z), 2 * (x * y + z * w), 2 * (x * z - y * w), 0,
            2 * (x * y - z * w), 1 - 2 * (x * x + z * z), 2 * (y * z + x * w), 0,
            2 * (x * z + y * w), 2 * (y * z - x * w), 1 - 2 * (x * x + y * y), 0,
            t[0], t[1], t[2], 1]


def mat_quat(m):
    """rotation part of a row-vector 4x4 -> quaternion (x, y, z, w)"""
    # column-vector matrix R = transpose(m)
    r00, r01, r02 = m[0], m[4], m[8]
    r10, r11, r12 = m[1], m[5], m[9]
    r20, r21, r22 = m[2], m[6], m[10]
    tr = r00 + r11 + r22
    if tr > 0:
        s = math.sqrt(tr + 1) * 2
        return ((r21 - r12) / s, (r02 - r20) / s, (r10 - r01) / s, s / 4)
    if r00 > r11 and r00 > r22:
        s = math.sqrt(1 + r00 - r11 - r22) * 2
        return (s / 4, (r01 + r10) / s, (r02 + r20) / s, (r21 - r12) / s)
    if r11 > r22:
        s = math.sqrt(1 + r11 - r00 - r22) * 2
        return ((r01 + r10) / s, s / 4, (r12 + r21) / s, (r02 - r20) / s)
    s = math.sqrt(1 + r22 - r00 - r11) * 2
    return ((r02 + r20) / s, (r12 + r21) / s, s / 4, (r10 - r01) / s)


def slerp(a, b, t):
    d = sum(x * y for x, y in zip(a, b))
    if d < 0: b, d = [-x for x in b], -d
    if d > 0.9995:
        r = [x + (y - x) * t for x, y in zip(a, b)]
    else:
        th = math.acos(d); s = math.sin(th)
        r = [(math.sin((1 - t) * th) * x + math.sin(t * th) * y) / s for x, y in zip(a, b)]
    n = math.sqrt(sum(x * x for x in r)) or 1
    return [x / n for x in r]
