"""All of Jun's PS2 costumes for the runtime, straight from the user's PS2 disc:
jun_build.py PS2.iso EBOOT.elf OUTDIR [TMPDIR]

Writes OUTDIR/jun_c00.ps2c ... jun_c09.ps2c (jun_export.py, one per costume) and OUTDIR/jun.ps2c (= c00, the default).
The PS2 has two costumes, five colours each: /PC/PC02C00-04.XB the tennis dress, C05-09 the school uniform
(68 bones: two more for the fringe). Shared: the animations (/PCANI/PC02ANI.XB: .ANI2 + .MOR), the select pose
(/MENU/PC/PC02.XB pc02_pose.ANI), the avatar sheet (CharacterSelect2_01.tm2 in /MENU/MENU04.XB0: rows 0/1 the
first costume, 2/3 the second).
The output holds game data from the user's own disc: keep it out of the repository and releases."""
import os, shutil, sys, tempfile

sys.path.insert(0, os.path.dirname(os.path.abspath(__file__)))
from ps2iso import Raw
from iso import ISO
from xbx import unpack
import jun_export


def extract(i, path, outdir, keep=None):
    os.makedirs(outdir, exist_ok=True)
    got = []
    for k, v in unpack(i.read_file(i.find(path)), verbose=False):
        name = k.replace('\\', '/').split('/')[-1]
        if keep and not keep(name): continue
        open(os.path.join(outdir, name), 'wb').write(v)
        got.append(name)
    return got


def main(ps2, eboot, outdir, tmp=None):
    i = ISO(Raw(ps2))
    own = tmp is None
    tmp = tmp or tempfile.mkdtemp(prefix='jun_')
    try:
        ani = os.path.join(tmp, 'ani')
        extract(i, '/PCANI/PC02ANI.XB', ani)
        extract(i, '/MENU/PC/PC02.XB', ani, lambda n: n.lower().endswith('_pose.ani'))
        menu = os.path.join(tmp, 'menu')
        extract(i, '/MENU/MENU04.XB0', menu, lambda n: n.lower() == 'characterselect2_01.tm2')
        icon = os.path.join(menu, 'CharacterSelect2_01.tm2')
        for c in range(10):
            d = os.path.join(tmp, 'c%02d' % c)
            extract(i, '/PC/PC02C%02d.XB' % c, d)
            out = os.path.join(outdir, 'jun_c%02d.ps2c' % c)
            jun_export.main(os.path.join(d, 'pc02_t00_c%02d' % c), ani, out, eboot, os.path.join(d, 'racket_02'),
                            icon if os.path.exists(icon) else None, c // 5)
        shutil.copyfile(os.path.join(outdir, 'jun_c00.ps2c'), os.path.join(outdir, 'jun.ps2c'))
    finally:
        if own: shutil.rmtree(tmp, ignore_errors=True)


if __name__ == '__main__':
    main(*sys.argv[1:5])
