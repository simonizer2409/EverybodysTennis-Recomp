"""Pictures of an exported character (.ps2c, jun_export.py) without the game: pose, expression, orthographic view.
Model(path).render(...) -> RGBA bytes. Used for the 2D pictures of the menus (jun_pics.py) and by the importer."""
import math, struct, zlib


def mul(a, b):
    return [a[r] * b[c] + a[r + 1] * b[4 + c] + a[r + 2] * b[8 + c] + a[r + 3] * b[12 + c] for r in (0, 4, 8, 12) for c in range(4)]


def qmat(q, t):
    x, y, z, w = q
    n = math.sqrt(x * x + y * y + z * z + w * w) or 1
    x, y, z, w = x / n, y / n, z / n, w / n
    return [1 - 2 * (y * y + z * z), 2 * (x * y + z * w), 2 * (x * z - y * w), 0,
            2 * (x * y - z * w), 1 - 2 * (x * x + z * z), 2 * (y * z + x * w), 0,
            2 * (x * z + y * w), 2 * (y * z - x * w), 1 - 2 * (x * x + y * y), 0, t[0], t[1], t[2], 1]


def key(k, t):
    if len(k) < 2 or t <= k[0][0]: return 0, 0
    for i in range(1, len(k)):
        if t <= k[i][0]:
            a, b = k[i - 1][0], k[i][0]
            return i - 1, (t - a) / (b - a) if b > a else 0
    return len(k) - 1, 0


def slerp(a, b, t):
    d = sum(x * y for x, y in zip(a, b))
    if d < 0: b = [-x for x in b]; d = -d
    ka, kb = 1 - t, t
    if d < .9995:
        th = math.acos(d); s = math.sin(th); ka, kb = math.sin((1 - t) * th) / s, math.sin(t * th) / s
    return [ka * x + kb * y for x, y in zip(a, b)]


class Model:
    def __init__(self, path):
        d = open(path, 'rb').read()
        assert d[:4] == b'PS2C'
        p = 8

        def u():
            nonlocal p
            v = struct.unpack_from('<I', d, p)[0]; p += 4
            return v

        def arr(f, n):
            nonlocal p
            s = struct.calcsize(f); r = list(struct.iter_unpack(f, d[p:p + s * n])); p += s * n
            return r
        nb, nv, ne, nt, ntex, nmat, nan = [u() for _ in range(7)]
        self.bones = [(b[0].split(b'\0')[0].decode(), b[1], b[2], b[3], b[4:7], list(b[7:])) for b in arr('<24s3i3f16f', nb)]
        self.mats = arr('<2i3f', nmat)
        self.tex = []
        for _ in range(ntex):
            w, h = u(), u()
            self.tex.append((w, h, d[p:p + w * h * 4])); p += w * h * 4
        self.v, self.e, self.t = arr('<2I2f', nv), arr('<I7f', ne), arr('<4I', nt)
        self.anims = {}
        for _ in range(nan):
            nm = d[p:p + 32].split(b'\0')[0].decode(); p += 32
            dur = arr('<f', 1)[0][0]
            tr = {}
            for _ in range(u()):
                b = u(); rot = arr('<5f', u()); tr[b] = (rot, arr('<4f', u()))
            self.anims[nm] = (dur, tr)
        arr('<56s', u())
        self.faces = {}
        if d[p:p + 4] == b'MRPH':
            p += 4
            for _ in range(u()):
                nm = d[p:p + 16].split(b'\0')[0].decode(); p += 16
                self.faces[nm] = arr('<I3f', u())
        self.pose()

    def pose(self, anim=None, t=0):
        tr = self.anims[anim][1] if anim else {}
        W = [None] * len(self.bones)
        for i, (_, par, _, animated, bt, m) in enumerate(self.bones):
            if not animated: continue
            if i in tr and tr[i][0]:
                rot, pos = tr[i]
                k, f = key(rot, t)
                q = slerp(rot[k][1:], rot[k + 1][1:], f) if f > 0 else rot[k][1:]
                o = bt
                if pos:
                    k, f = key(pos, t)
                    n = pos[min(k + 1, len(pos) - 1)]
                    o = [a + (b - a) * f for a, b in zip(pos[k][1:], n[1:])]
                m = qmat(q, o)
            W[i] = mul(m, W[par]) if par >= 0 else m
        for i, (_, _, att, animated, _, m) in enumerate(self.bones):
            if not animated: W[i] = mul(m, W[att]) if att >= 0 else m
        self.W = W

    def bone(self, name):
        return self.W[next(i for i, b in enumerate(self.bones) if b[0] == name)]

    def skin(self, expr=None):
        off = {}
        for nm, x in (expr or {}).items():
            for e, a, b, c in self.faces.get(nm, ()):
                o = off.get(e, (0, 0, 0)); off[e] = (o[0] + x * a, o[1] + x * b, o[2] + x * c)
        P, N = [], []
        for first, n, _, _ in self.v:
            q, r = [0, 0, 0], [0, 0, 0]
            for e in range(first, first + n):
                b, x, y, z, w, nx, ny, nz = self.e[e]
                o = off.get(e)
                if o: x += o[0]; y += o[1]; z += o[2]
                m = self.W[b]
                for c in range(3):
                    q[c] += x * m[c] + y * m[4 + c] + z * m[8 + c] + w * m[12 + c]
                    r[c] += (nx * m[c] + ny * m[4 + c] + nz * m[8 + c]) * w
            l = math.sqrt(sum(x * x for x in r)) or 1
            P.append(q); N.append([x / l for x in r])
        return P, N

    def render(self, size, centre, half, yaw=0, pitch=0, roll=0, expr=None, ss=2, light=(.35, -.55, .75), ambient=.62, front=1):
        """size (w, h) pixels; centre: model point in the middle; half: half the height in metres; angles in degrees"""
        W, H = size[0] * ss, size[1] * ss
        P, N = self.skin(expr)
        cy, sy = math.cos(math.radians(yaw)), math.sin(math.radians(yaw))
        cp, sp = math.cos(math.radians(pitch)), math.sin(math.radians(pitch))
        cr, sr = math.cos(math.radians(roll)), math.sin(math.radians(roll))

        def view(x, y, z):
            x, z = x * front, z * front
            x, z = x * cy + z * sy, -x * sy + z * cy
            y, z = y * cp - z * sp, y * sp + z * cp
            return x * cr - y * sr, x * sr + y * cr, z
        k = H / 2 / half
        S = []
        for q, n, v in zip(P, N, self.v):
            x, y, z = view(*(a - b for a, b in zip(q, centre)))
            nn = view(*n)
            li = max(0, sum(a * b for a, b in zip(nn, light)))
            S.append((x * k + W / 2, y * k + H / 2, z, v[2], v[3], min(1.12, ambient + .55 * li)))
        img, zb = bytearray(4 * W * H), [-1e9] * (W * H)
        for a, b, c, m in self.t:
            A, B, C = S[a], S[b], S[c]
            x0, x1 = max(0, int(min(A[0], B[0], C[0]))), min(W - 1, int(max(A[0], B[0], C[0])) + 1)
            y0, y1 = max(0, int(min(A[1], B[1], C[1]))), min(H - 1, int(max(A[1], B[1], C[1])) + 1)
            if x0 > x1 or y0 > y1: continue
            D = (B[0] - A[0]) * (C[1] - A[1]) - (C[0] - A[0]) * (B[1] - A[1])
            if abs(D) < 1e-9: continue
            tx, cut, r, g, bl = self.mats[m]
            for y in range(y0, y1 + 1):
                Y = y + .5 - A[1]
                for x in range(x0, x1 + 1):
                    X = x + .5 - A[0]
                    l1 = (X * (C[1] - A[1]) - (C[0] - A[0]) * Y) / D
                    l2 = ((B[0] - A[0]) * Y - X * (B[1] - A[1])) / D
                    l0 = 1 - l1 - l2
                    if l0 < 0 or l1 < 0 or l2 < 0: continue
                    z = l0 * A[2] + l1 * B[2] + l2 * C[2]
                    o = y * W + x
                    if z <= zb[o]: continue
                    if tx >= 0:
                        w, h, px = self.tex[tx]
                        u = (l0 * A[3] + l1 * B[3] + l2 * C[3]) * w; v = (l0 * A[4] + l1 * B[4] + l2 * C[4]) * h
                        i = 4 * (int(v) % h * w + int(u) % w)
                        if cut and px[i + 3] < 128: continue
                        col = px[i:i + 3]
                    else: col = (r * 255, g * 255, bl * 255)
                    s = l0 * A[5] + l1 * B[5] + l2 * C[5]
                    zb[o] = z
                    img[4 * o:4 * o + 4] = bytes(min(255, int(q * s)) for q in col) + b'\xff'
        return down(img, W, H, ss)


def down(img, W, H, ss):
    """box filter, colours weighted by alpha"""
    if ss == 1: return bytes(img)
    out = bytearray()
    for y in range(0, H, ss):
        for x in range(0, W, ss):
            r = g = b = a = 0
            for j in range(ss):
                for i in range(4 * ((y + j) * W + x), 4 * ((y + j) * W + x + ss), 4):
                    q = img[i + 3]; r += img[i] * q; g += img[i + 1] * q; b += img[i + 2] * q; a += q
            out += bytes((r // a, g // a, b // a, a // (ss * ss))) if a else b'\0\0\0\0'
    return bytes(out)


def png(path, w, h, px, back=None):
    if back:
        q = bytearray(px)
        for i in range(0, len(q), 4):
            a = q[i + 3]
            for c in range(3): q[i + c] = (q[i + c] * a + back[c] * (255 - a)) // 255
            q[i + 3] = 255
        px = bytes(q)
    ch = lambda t, b: struct.pack('>I', len(b)) + t + b + struct.pack('>I', zlib.crc32(t + b))
    raw = b''.join(b'\0' + px[y * w * 4:(y + 1) * w * 4] for y in range(h))
    open(path, 'wb').write(b'\x89PNG\r\n\x1a\n' + ch(b'IHDR', struct.pack('>2I5B', w, h, 8, 6, 0, 0, 0)) + ch(b'IDAT', zlib.compress(raw)) + ch(b'IEND', b''))


def sheet(pics, w, h, cols):
    rows = (len(pics) + cols - 1) // cols
    out = bytearray(4 * w * h * cols * rows)
    for n, px in enumerate(pics):
        r, c = divmod(n, cols)
        for y in range(h):
            o = 4 * ((r * h + y) * w * cols + c * w); out[o:o + 4 * w] = px[4 * y * w:4 * (y + 1) * w]
    return w * cols, h * rows, bytes(out)