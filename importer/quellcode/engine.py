"""The importer's worker (called by the program's window, prints one JSON line):
engine.py scan   ISO CACHE            the disc's characters with their avatars
engine.py load   ISO CACHE PC         models (.ps2c, ten costumes) and voices (.wav) of one character, into the cache
engine.py export ISO CACHE JOB.json OUTDIR   the package for the recomp from the choices made in the window

Reads the user's own PS2 disc image with the project's tools (../../tools/ps2). Cache and packages hold game data:
they stay on the user's PC, outside the repository."""
import contextlib, io, json, os, re, shutil, struct, sys, traceback
from concurrent.futures import ProcessPoolExecutor

HERE = os.path.dirname(os.path.abspath(__file__))
ROOT = os.path.dirname(os.path.dirname(HERE))
sys.path += [os.path.join(ROOT, 'tools'), os.path.join(ROOT, 'tools', 'ps2')]   # (append: tools/ps2/dis.py)
from iso import ISO
from ps2iso import Raw
from xbx import unpack

VERSION = 3   # of the cache: raise it when the converters change
NAMES = ['Yelena', 'Yuki', 'Jun', 'Kaito', 'Momoko', 'JJ', 'Carol', 'Rock Bull', 'Miranda', 'Ryu', 'Lola', 'Will', 'Gloria', 'Suzuki']
LANGS = '01234B'
BANKS = [('a', 0, 'Einzel A'), ('b', 1, 'Einzel B'), ('da', 4, 'Doppel A'), ('db', 5, 'Doppel B')]
RATE = {'a': 19200, 'b': 19200, 'da': 21504, 'db': 21504}   # as they sound in the recomp (jun_voice.py)


def files(iso, path):
    return [(k.replace('\\', '/').split('/')[-1], v) for k, v in unpack(iso.read_file(iso.find(path)), verbose=False)]


def write(path, data):
    os.makedirs(os.path.dirname(path), exist_ok=True)
    open(path, 'wb').write(data)


def disc_id(path):
    """the image's name, size and date: another image gets its own cache"""
    import hashlib
    s = os.stat(path)
    return hashlib.md5(('%s|%d|%d|%d' % (os.path.abspath(path).lower(), s.st_size, s.st_mtime, VERSION)).encode()).hexdigest()[:10]


def open_iso(path):
    try:
        i = ISO(Raw(path)); i.find('/PC/PC00C00.XB'); i.find('/PCANI/PC00ANI.XB')
        return i
    except Exception:
        raise SystemExit('Das ist kein Abbild von Everybody\'s Tennis für die PS2 (oder keine einfache ISO-Datei).')


def png(w, h, px):
    import zlib
    ch = lambda t, b: struct.pack('>I', len(b)) + t + b + struct.pack('>I', zlib.crc32(t + b))
    return b'\x89PNG\r\n\x1a\n' + ch(b'IHDR', struct.pack('>2I5B', w, h, 8, 6, 0, 0, 0)) + \
        ch(b'IDAT', zlib.compress(b''.join(b'\0' + px[y * w * 4:(y + 1) * w * 4] for y in range(h)))) + ch(b'IEND', b'')


def scan(isop, cache):
    import tm2
    i = open_iso(isop); did = disc_id(isop); out = os.path.join(cache, did)
    sheet = os.path.join(out, 'avatars.tm2')
    if not os.path.exists(sheet):
        write(sheet, next(v for k, v in files(i, '/MENU/MENU04.XB0') if k.lower() == 'characterselect2_01.tm2'))
    chars = []
    pic = None
    have = {p.upper() for p, r in i.walk() if not r['dir']}
    for pc in range(100):
        if '/PC/PC%02dC00.XB' % pc not in have: break
        for s in (0, 1):
            f = os.path.join(out, 'av%02d_%d.png' % (pc, s))
            if not os.path.exists(f):
                pic = pic or tm2.pictures(open(sheet, 'rb').read())[0]
                write(f, png(*tm2.crop(pic, 64 * (pc % 8), 64 * (pc // 8 + 2 * s), 64, 64)))
        chars.append({'pc': pc, 'name': NAMES[pc] if pc < len(NAMES) else 'Charakter %d' % pc})
    return {'disc': did, 'chars': chars}


def costume(job):
    """one costume -> .ps2c (own process)"""
    isop, base, pc, c = job
    out = os.path.join(base, 'c%02d.ps2c' % c)
    if os.path.exists(out): return None
    try:
        import jun_export
        i = ISO(Raw(isop)); d = os.path.join(base, 'raw', 'c%02d' % c)
        names = []
        for k, v in files(i, '/PC/PC%02dC%02d.XB' % (pc, c)):
            write(os.path.join(d, k), v); names.append(k)
        mdl = [n[:-4] for n in names if n.lower().endswith('.mdl')]
        body = next(n for n in mdl if n.lower().startswith('pc')); rk = [n for n in mdl if n.lower().startswith('racket')]
        with contextlib.redirect_stdout(io.StringIO()):
            jun_export.main(os.path.join(d, body), os.path.join(base, 'raw', 'ani'), out + '.tmp', os.path.join(ROOT, 'game', 'EBOOT.elf'),
                            os.path.join(d, rk[0]) if rk else None, os.path.join(os.path.dirname(base), 'avatars.tm2'), c // 5)
        os.replace(out + '.tmp', out)
        return None
    except Exception:
        return 'Kostüm %d: %s' % (c + 1, traceback.format_exc().strip().split('\n')[-1])


def adpcm(b):
    """PS-ADPCM -> 16 bit"""
    F = ((0, 0), (60, 0), (115, -52), (98, -55), (122, -60))
    out = []; s1 = s2 = 0
    for o in range(0, len(b) - 15, 16):
        sh, fl = b[o] & 15, b[o + 1]
        a, c = F[min(b[o] >> 4, 4)]
        if fl == 7: break
        for x in b[o + 2:o + 16]:
            for n in (x & 15, x >> 4):
                v = ((n - 16 if n > 7 else n) << 12 >> sh) + (s1 * a + s2 * c + 32 >> 6)
                v = max(-32768, min(32767, v)); out.append(v); s2, s1 = s1, v
        if fl & 1: break
    while out and abs(out[-1]) < 40: out.pop()
    return struct.pack('<%dh' % len(out), *out)


def tones(iso, pc, arch, lang):
    from jun_voice import ps2_tones
    fs = files(iso, '/SND/VOICE/PC/PC%02dVCE%d.XB%s' % (pc, arch, lang))
    return ps2_tones(next(v for k, v in fs if k.lower().endswith('.hd')), next(v for k, v in fs if k.lower().endswith('.bd')))


def voices(job):
    """one language's voices -> wav (own process)"""
    isop, base, pc, lang = job
    f = os.path.join(base, 'ton%s.json' % lang)
    if os.path.exists(f): return lang, json.load(open(f)), None
    try:
        i = ISO(Raw(isop)); r = {}
        for bank, arch, _ in BANKS:
            r[bank] = []
            for n, t in enumerate(tones(i, pc, arch, lang)):
                pcm = adpcm(t); rate = RATE[bank]
                write(os.path.join(base, 'ton', lang, '%s%02d.wav' % (bank, n)), b'RIFF' + struct.pack('<I', 36 + len(pcm)) + b'WAVEfmt ' +
                      struct.pack('<IHHIIHH', 16, 1, 1, rate, rate * 2, 2, 16) + b'data' + struct.pack('<I', len(pcm)) + pcm)
                r[bank].append(round(len(pcm) / 2 / rate, 2))
        json.dump(r, open(f, 'w'))
        return lang, r, None
    except Exception:
        return lang, None, 'Stimmen %s: %s' % (lang, traceback.format_exc().strip().split('\n')[-1])


def load(isop, cache, pc):
    i = open_iso(isop); did = disc_id(isop); base = os.path.join(cache, did, 'pc%02d' % pc)
    if not os.path.exists(os.path.join(cache, did, 'avatars.tm2')): scan(isop, cache)
    if not all(os.path.exists(os.path.join(base, 'c%02d.ps2c' % c)) for c in range(10)):
        for k, v in files(i, '/PCANI/PC%02dANI.XB' % pc): write(os.path.join(base, 'raw', 'ani', k), v)
        for k, v in files(i, '/MENU/PC/PC%02d.XB' % pc):
            if k.lower().endswith('_pose.ani'): write(os.path.join(base, 'raw', 'ani', k), v)
    with ProcessPoolExecutor(min(8, os.cpu_count() or 4)) as ex:
        cs = [ex.submit(costume, (isop, base, pc, c)) for c in range(10)]
        vs = [ex.submit(voices, (isop, base, pc, l)) for l in LANGS]
        errs = [c.result() for c in cs]; vo = [v.result() for v in vs]
    return {'path': '%s/pc%02d' % (did, pc), 'costumes': [c for c in range(10) if not errs[c]], 'voices': {l: r for l, r, _ in vo if r},
            'errors': [e for e in errs + [e for _, _, e in vo] if e]}


def export(isop, cache, jobfile, outdir):
    job = json.load(open(jobfile, encoding='utf-8'))
    pc = int(job['pc'])
    r = load(isop, cache, pc)
    if not job['costumes']: raise SystemExit('Es ist kein Kostüm ausgewählt.')
    bad = [c for c in job['costumes'] if c not in r['costumes']]
    if bad: raise SystemExit('Nicht lesbar: ' + ', '.join('Kostüm %d' % (c + 1) for c in bad))
    base = os.path.join(cache, *r['path'].split('/'))
    name = re.sub(r'[^\w \-]', '', job.get('name') or NAMES[pc]).strip() or 'Charakter'
    dst = os.path.join(outdir, 'PS2-%s' % name)
    # an earlier package of this program is replaced, any other folder of that name is left alone
    if os.path.exists(dst) and os.listdir(dst) and not os.path.exists(os.path.join(dst, 'charakter.json')):
        raise SystemExit('Den Ordner „%s“ gibt es schon, und er stammt nicht von diesem Programm.' % dst)
    tmp = dst + '.neu'
    if os.path.exists(tmp): raise SystemExit('Es gibt noch einen unfertigen Export: „%s“. Bitte zuerst entfernen.' % tmp)
    os.makedirs(tmp)
    for c in job['costumes']: shutil.copyfile(os.path.join(base, 'c%02d.ps2c' % c), os.path.join(tmp, 'c%02d.ps2c' % c))
    for s in (0, 1): shutil.copyfile(os.path.join(cache, r['path'].split('/')[0], 'av%02d_%d.png' % (pc, s)), os.path.join(tmp, 'avatar_%d.png' % s))
    # the sounds in use, as on the disc (PS-ADPCM) and to listen to
    i = ISO(Raw(isop)); lang = job['voice']['lang']; use = {}
    for m in job['voice']['map'].values():
        for t in m:
            if t: use.setdefault(t[0], set()).add(int(t[1]))
    arch = {b: a for b, a, _ in BANKS}
    for b, ns in use.items():
        ts = tones(i, pc, arch[b], lang)
        for n in ns:
            write(os.path.join(tmp, 'ton', '%s%02d.adpcm' % (b, n)), ts[n])
            shutil.copyfile(os.path.join(base, 'ton', lang, '%s%02d.wav' % (b, n)), os.path.join(tmp, 'ton', '%s%02d.wav' % (b, n)))
    job['format'] = 1; job['rates'] = RATE; job['ps2name'] = NAMES[pc] if pc < len(NAMES) else ''
    json.dump(job, open(os.path.join(tmp, 'charakter.json'), 'w', encoding='utf-8'), ensure_ascii=False, indent=1)
    if os.path.exists(dst):   # only what this program writes
        for n in os.listdir(dst):
            p = os.path.join(dst, n)
            if n == 'ton':
                for f in os.listdir(p):
                    if re.fullmatch(r'(a|b|da|db)\d\d\.(wav|adpcm)', f): os.remove(os.path.join(p, f))
                if not os.listdir(p): os.rmdir(p)
            elif re.fullmatch(r'c\d\d\.ps2c|avatar_\d\.png|charakter\.json', n): os.remove(p)
    for d, _, fs in os.walk(tmp):
        for f in fs:
            t = os.path.join(dst, os.path.relpath(os.path.join(d, f), tmp)); os.makedirs(os.path.dirname(t), exist_ok=True)
            os.replace(os.path.join(d, f), t)
    shutil.rmtree(tmp)
    n = size = 0
    for d, _, fs in os.walk(dst):
        for f in fs: n += 1; size += os.path.getsize(os.path.join(d, f))
    return {'folder': dst, 'files': n, 'size': size}


if __name__ == '__main__':
    out = os.fdopen(os.dup(1), 'w', encoding='utf-8')
    try:
        a = sys.argv[1:]
        with contextlib.redirect_stdout(io.StringIO()):
            r = scan(*a[1:3]) if a[0] == 'scan' else load(a[1], a[2], int(a[3])) if a[0] == 'load' else export(*a[1:5])
    except SystemExit as e: r = {'error': str(e)}
    except Exception as e: r = {'error': '%s: %s' % (type(e).__name__, e), 'trace': traceback.format_exc()}
    out.write(json.dumps(r)); out.flush()
