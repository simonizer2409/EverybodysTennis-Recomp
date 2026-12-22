"""Export a PS2 character (model + animations) into one file the recomp runtime draws (runtime/ps2char.c).
jun_export.py MODEL_BASE ANIM_DIR OUT.ps2c EBOOT.elf [RACKET_BASE [AVATARS.tm2 [COSTUME]]]   (all costumes: jun_build.py)
  e.g. jun_export.py jun_c00/pc02_t00_c00 jun_ani bin/ps2/jun.ps2c game/EBOOT.elf jun_c00/racket_02 CharacterSelect2_01.tm2
  (EBOOT: the PSP program, for the motion names; RACKET_BASE: racket model, hung on the Racket node;
   AVATARS: the PS2 character select's face sheet, tools/ps2/tm2.py; COSTUME 0/1: its rows 0/1 or 2/3)

The output holds game data from the user's own PS2 disc: keep it out of the repository and releases.

Layout (little endian, see ps2char.c):
  'PS2C' u32 version, nbones, nverts, nentries, ntris, ntex, nmat, nanim
  bones   : name[24] i32 parent i32 attach i32 animated f32 bind_t[3] f32 m[16]
            (animated: m = bind pose local to the parent; else m = offset to the attach bone, or world if attach -1)
  mats    : i32 tex i32 cutout f32 colour[3]
  textures: u32 w h, w*h RGBA (cutout textures: alpha 0 or 255)
  verts   : u32 first_entry u32 nentries f32 u v
  entries : u32 bone f32 p[3] f32 w f32 n[3]       (bone-local, pre-weighted: world = sum p*R + w*T)
  tris    : u32 a b c mat
  anims   : name[32] f32 duration u32 ntracks, per track: u32 bone u32 nrot (t x y z w)* u32 npos (t x y z)*
            (seconds; quaternions already conjugated, local = quat_mat(q, t), world = local * parent world)
  map     : u32 n, per PSP motion name: name[40] i32 anim i32 mode (0 loop 1 once 2 hold) f32 part_a part_b
  'MRPH'  : u32 n, per face expression: name[16] u32 count, (u32 entry f32 dx dy dz)* (added to the entry's p)
  'MORA'  : u32 nanim, per animation: u32 ntracks, per track: name[16] u32 nkeys (f32 seconds, f32 weight)*
  'ICON'  : u32 w h, w*h RGBA (the avatar for the character select; 0x0 if none)
PS2 axes are kept (y down, metres); the runtime converts."""
import math, os, struct, sys

sys.path.insert(0, os.path.dirname(os.path.abspath(__file__)))
import mdl2obj, ani2
from ps2rig import mul, inv

IDENT = [1.0, 0, 0, 0, 0, 1.0, 0, 0, 0, 0, 1.0, 0, 0, 0, 0, 1.0]


def main(base, animdir, out, eboot, racket_base=None, icon_tm2=None, costume=0):
    d = open(base + '.MDL', 'rb').read(); mtl = open(base + '.MTL', 'rb').read(); mti = open(base + '.MTI', 'rb').read()
    nodes, subs = mdl2obj.parse(d)
    names = [n for n, _ in nodes]
    W = {n: w for n, w in nodes}
    texs = mdl2obj.textures(mtl, mti); mats = mdl2obj.materials(mtl)
    cutout = {m[1] for m in mats if m[3]}
    # in-game animations (.ANI2) and the character select's pose (pcNN_pose.ANI from /MENU/PC/PCNN.XB)
    anifiles = sorted(f for f in os.listdir(animdir) if (f.upper().endswith('.ANI2') or f.lower().endswith('_pose.ani'))
                      and 'dummy' not in f.lower())
    ref = 'mo_' if not any('_ad00' in f for f in anifiles) else [f for f in anifiles if '_ad00' in f][0]
    tr, _ = ani2.parse(open(os.path.join(animdir, ref), 'rb').read())
    tnames = [t[0] for t in tr]
    # parent: by the biped's names; for others the earlier track whose bind distance matches f (some characters'
    # animations were made for another size, so the distances alone mix up fingers, calves and feet)
    parent = {}
    for name, flags, f, ch in tr:
        c = sorted((abs(math.dist(W[name][12:15], W[o][12:15]) - f), o) for o in tnames[:tnames.index(name)] if o in W)
        parent[name] = c[0][1] if c else None
        b = biped_parent(name)
        if b in W and b in tnames[:tnames.index(name)]: parent[name] = b
    # bones: animated ones in track order (parents first), then the rest attached rigidly
    loose = loose_parts(d, subs, mats, names, W, [n for n in tnames if n in W])
    order = [n for n in tnames if n in W] + [n for n in names if n not in tnames]
    idx = {n: i for i, n in enumerate(order)}
    bones = []
    for n in order:
        if n in parent:
            p = parent[n]
            bindL = mul(W[n], inv(W[p])) if p else list(W[n])
            bones.append((n, idx[p] if p else -1, -1, 1, bindL[12:15], bindL))
        else:
            att = 'Bip01RHand' if n == 'Racket' else loose.get(n, 'Bip01Head')
            ok = all(abs(x) < 1e30 for x in W[n])
            off = mul(W[n], inv(W[att])) if ok else list(W[n])
            bones.append((n, -1, idx[att] if ok else -1, 0, (0, 0, 0), off))
    # vertices
    verts, entries, tris = [], [], []
    ebase = {}   # batch offset -> index of its first entry (face morphs)
    for s in subs:
        if s['mat'] >= len(mats) or mats[s['mat']][0] in ('iki',): continue
        for b in s['batches']:
            ent = batch_entries(d, b, s['bones'], names, idx)
            ebase[b] = len(entries)
            vs, uvs = mdl2obj.batch(d, b, s['bones'], nodes)   # bind pose: winding check
            base_i = len(verts)
            for k in range(len(vs)):
                e = ent[k]
                verts.append((len(entries), len(e), uvs[k][0], uvs[k][1])); entries.extend(e)
            for i in range(2, len(vs)):
                if vs[i][2]: continue
                a, bb, c = base_i + i - 2, base_i + i - 1, base_i + i
                A, B, C = vs[i - 2][0], vs[i - 1][0], vs[i][0]
                g = ((B[1] - A[1]) * (C[2] - A[2]) - (B[2] - A[2]) * (C[1] - A[1]),
                     (B[2] - A[2]) * (C[0] - A[0]) - (B[0] - A[0]) * (C[2] - A[2]),
                     (B[0] - A[0]) * (C[1] - A[1]) - (B[1] - A[1]) * (C[0] - A[0]))
                ns = [vs[i - 2][1][k] + vs[i - 1][1][k] + vs[i][1][k] for k in range(3)]
                if sum(g[k] * ns[k] for k in range(3)) < 0: a, bb = bb, a
                tris.append((a, bb, c, s['mat']))
    # racket (separate model, rigid on the Racket node; tools/ps2/racket.py)
    if racket_base and 'Racket' in idx:
        import racket
        rd = open(racket_base + '.MDL', 'rb').read()
        rmtl = open(racket_base + '.MTL', 'rb').read(); rmti = open(racket_base + '.MTI', 'rb').read()
        rtex = racket.textures(rmtl, rmti)
        t0, m0 = len(texs), len(mats)
        for i, (w, h, px) in enumerate(rtex):
            texs.append((w, h, px))
            if 0 in px[3::4]: cutout.add(t0 + i)  # the strings: grid with holes
        for mn, tex, col, flags in racket.materials(rmtl):
            mats.append(('racket_' + mn, t0 + tex if tex >= 0 else -1, col, False))
        rb = idx['Racket']
        bl, _, _ = racket.batches(rd)
        for mat, vs, uvs in bl:
            base_i = len(verts)
            for k, (p, n, _) in enumerate(vs):
                verts.append((len(entries), 1, uvs[k][0], uvs[k][1]))
                entries.append((rb, p[0], p[1], p[2], 1.0, n[0], n[1], n[2]))
            for i in range(2, len(vs)):
                if vs[i][2]: continue
                a, bb, c = base_i + i - 2, base_i + i - 1, base_i + i
                tris.append((a, bb, c, m0 + min(mat, len(mats) - m0 - 1)))
        print('racket: %d batches, %d textures' % (len(bl), len(rtex)))
    # animations
    anims = []
    for f in anifiles:
        raw = open(os.path.join(animdir, f), 'rb').read()
        t2, _ = ani2.parse(raw if f.upper().endswith('.ANI2') else ani2.from_ani(raw))
        tracks, dur = [], 0.0
        for name, flags, fdist, ch in t2:
            if name not in idx: continue
            rot = [(t / 4800.0, -q[0], -q[1], -q[2], q[3]) for t, q in zip(ch[0][1], ch[0][2])]
            pos = [(t / 4800.0, v[0], v[1], v[2]) for t, v in zip(ch[1][1], ch[1][2])] if len(ch) > 1 else []
            dur = max([dur] + [r[0] for r in rot] + [p[0] for p in pos])
            tracks.append((idx[name], rot, pos))
        anims.append((os.path.splitext(f)[0], dur, tracks))
    # write
    o = bytearray(b'PS2C') + struct.pack('<8I', 1, len(bones), len(verts), len(entries), len(tris), len(texs), len(mats), len(anims))
    for n, p, att, an, bt, off in bones:
        o += n.encode()[:23].ljust(24, b'\0') + struct.pack('<3i3f16f', p, att, an, *bt, *off)
    for mn, tex, col, cut in mats:
        o += struct.pack('<2i3f', tex, int(tex in cutout), *col)
    for i, (w, h, px) in enumerate(texs):
        px = bytearray(px)
        for k in range(3, len(px), 4): px[k] = (255 if px[k] >= 2 else 0) if i in cutout else 255
        o += struct.pack('<2I', w, h) + px
    for v in verts: o += struct.pack('<2I2f', *v)
    for e in entries: o += struct.pack('<I7f', *e)
    for t in tris: o += struct.pack('<4I', *t)
    for name, dur, tracks in anims:
        o += name.encode()[:31].ljust(32, b'\0') + struct.pack('<fI', dur, len(tracks))
        for b, rot, pos in tracks:
            o += struct.pack('<2I', b, len(rot)) + b''.join(struct.pack('<5f', *r) for r in rot)
            o += struct.pack('<I', len(pos)) + b''.join(struct.pack('<4f', *p) for p in pos)
    # PSP motion name -> animation (tools/ps2/motionmap.py), names as in the game's motion table
    import re, motionmap
    eb = open(eboot, 'rb').read()
    a, b = eb.find(b'A_mo_pc099_aw_00'), eb.find(b'?__InpaneFace')
    pspnames = [m.group().decode() for m in re.finditer(rb'[ -~]{4,}', eb[a:b])] if a > 0 and b > a else []
    aidx = {name: i for i, (name, _, _) in enumerate(anims)}
    pc = re.search(r'_(pc\d\d)_', anims[0][0]).group(1) if anims else 'pc02'
    rows = []
    for n in pspnames:
        r = motionmap.resolve(n, pc)
        if not r: continue
        name, mode, sure = r
        pa, pb = 0.0, 1.0
        if mode.startswith('part:'):
            pa, pb = [float(x) for x in mode[5:].split('-')]
        rows.append((n, aidx.get(name, -1), {'loop': 0, 'once': 1, 'hold': 2}.get(mode, 1), pa, pb))
    o += struct.pack('<I', len(rows))
    for n, ai, mode, pa, pb in rows:
        o += n.encode()[:39].ljust(40, b'\0') + struct.pack('<2i2f', ai, mode, pa, pb)
    print('motion map: %d names, %d without animation' % (len(rows), sum(1 for r in rows if r[1] < 0)))
    # face expressions (tools/ps2/facemorph.py): per name the entries it moves, offsets added to the entry's p
    import facemorph
    fm = facemorph.load(d, subs)
    mnames = facemorph.names(d) if fm else []
    o += b'MRPH' + struct.pack('<I', len(mnames))
    for mn in mnames:
        ents = [(ebase[bo] + vi, dl) for bo, per in fm.items() if bo in ebase for vi, dl in per.get(mn, {}).items()]
        o += mn.encode()[:15].ljust(16, b'\0') + struct.pack('<I', len(ents))
        o += b''.join(struct.pack('<I3f', e, *dl) for e, dl in ents)
    print('face: %d expressions, %d moved entries' % (len(mnames), sum(len(per.get(mn, {})) for per in fm.values() for mn in mnames)))
    # expression tracks per animation (.MOR next to the .ANI2, tools/ps2/mor.py), in animation order
    import mor
    o += b'MORA' + struct.pack('<I', len(anims))
    nmor = 0
    for f in anifiles:
        mf = os.path.join(animdir, os.path.splitext(f)[0] + '.MOR')
        tr = mor.parse(open(mf, 'rb').read()) if os.path.exists(mf) else []
        nmor += bool(tr)
        o += struct.pack('<I', len(tr))
        for mn, keys in tr:
            o += mn.encode()[:15].ljust(16, b'\0') + struct.pack('<I', len(keys)) + b''.join(struct.pack('<2f', *k) for k in keys)
    print('expression tracks: %d of %d animations' % (nmor, len(anims)))
    # avatar for the character select (tools/ps2/tm2.py): 64x64 from the PS2 sheet, at the character's number
    o += b'ICON'
    if icon_tm2 and os.path.exists(icon_tm2):
        import tm2
        num = int(re.search(r'\d+', pc).group())
        w, h, px = tm2.crop(tm2.pictures(open(icon_tm2, 'rb').read())[0], 64 * (num % 8), 64 * (num // 8 + 2 * int(costume)), 64, 64)
        o += struct.pack('<2I', w, h) + px
        print('avatar: %dx%d' % (w, h))
    else:
        o += struct.pack('<2I', 0, 0)
    os.makedirs(os.path.dirname(os.path.abspath(out)), exist_ok=True)
    open(out, 'wb').write(o)
    print('%s: %d bones, %d verts, %d entries, %d tris, %d textures, %d anims, %d KiB' %
          (out, len(bones), len(verts), len(entries), len(tris), len(texs), len(anims), len(o) // 1024))


def loose_parts(d, subs, mats, names, W, anim):
    # nodes without animation are parts of the head (face, hair, hats), except bracelets, chains, shoe bows ...:
    # those hang on the bone nearest to their middle
    ix = {n: i for i, n in enumerate(names)}; box = {}
    for s in subs:
        if s['mat'] >= len(mats) or mats[s['mat']][0] == 'iki': continue
        for b in s['batches']:
            for v in batch_entries(d, b, s['bones'], names, ix):
                for e in v:
                    n = names[e[0]]
                    if n in anim or n == 'Racket' or n.startswith('Bone') or not e[4]: continue
                    m = W[n]
                    q = [sum(e[1 + k] * m[4 * k + c] for k in range(3)) / e[4] + m[12 + c] for c in range(3)]
                    a = box.setdefault(n, (list(q), list(q)))
                    for c in range(3): a[0][c] = min(a[0][c], q[c]); a[1][c] = max(a[1][c], q[c])
    r = {}
    for n, (lo, hi) in box.items():
        c = [(x + y) / 2 for x, y in zip(lo, hi)]
        if math.dist(c, W['Bip01Head'][12:15]) > .35: r[n] = min((a for a in anim if a != 'Bip01'), key=lambda a: math.dist(c, W[a][12:15]))
    if r: print('loose parts: %s' % r)
    return r


BIPED = {'Pelvis': '', 'Spine': 'Pelvis', 'Spine1': 'Spine', 'Spine2': 'Spine1', 'Neck': 'Spine2', 'Head': 'Neck', 'Clavicle': 'Neck',
         'UpperArm': 'Clavicle', 'Forearm': 'UpperArm', 'Hand': 'Forearm', 'Thigh': 'Spine', 'Calf': 'Thigh', 'Foot': 'Calf', 'Toe0': 'Foot'}


def biped_parent(n):
    import re
    m = re.fullmatch(r'Bip01([LR]?)(\D+\d?|Finger\d\d)', n)
    if not m: return None
    side, part = m.groups()
    if part.startswith('Finger'): p = 'Hand' if len(part) == 7 else part[:7] + ('' if part[7] == '1' else str(int(part[7]) - 1))
    elif part in BIPED: p = BIPED[part]
    else: return None
    return 'Bip01' + (side if p not in ('', 'Neck', 'Spine') else '') + p


def batch_entries(d, s, bones, names, idx):
    """per vertex: list of (bone, px, py, pz, w, nx, ny, nz), like mdl2obj.batch but kept unskinned"""
    from vif import walk
    ups = []
    for (o, cmd, imm, num, pl, cyc) in walk(d, s, limit=40):
        if cmd & 0x60 != 0x60: continue
        if ups and cmd == 0x6C and imm & 0x3FF == 0x35: break
        ups.append((cmd, num, pl))
    pos, nrm = ups[1], ups[2]
    P = [struct.unpack_from('<4f', pos[2], 16 * i) for i in range(pos[1])]
    N = [struct.unpack_from('<4h', nrm[2], 8 * i) for i in range(nrm[1])]
    skinned = any(n[3] & 0x2000 for n in N)
    out, cur = [], []
    for p, n in zip(P, N):
        flag = n[3] & 0xFFFF
        slot = (flag & 0x1FFF) >> 3
        node = names[bones[min(slot, len(bones) - 1)] - 1] if bones else names[0]
        cur.append((idx[node], p[0], p[1], p[2], p[3] if skinned else 1.0, n[0] / 16384.0, n[1] / 16384.0, n[2] / 16384.0))
        if not flag & 0x2000:
            out.append(cur); cur = []
    return out


if __name__ == '__main__':
    main(*sys.argv[1:8])
