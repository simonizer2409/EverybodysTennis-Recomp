"""Everything of Jun's for the runtime in one go (called by the setup): jun_setup.py PS2.iso|chd PSP.iso EBOOT.elf OUTDIR

Models and costumes (jun_build.py), voices (jun_voice.py) and menu pictures (jun_pics.py) into OUTDIR, the program's
ps2 folder. The output holds game data from the user's own discs: keep it out of the repository and releases."""
import os, sys

sys.path.insert(0, os.path.dirname(os.path.abspath(__file__)))
import jun_build, jun_pics, jun_voice
from ps2iso import ISO, Raw


def check(ps2):
    """Exit code 3: not the European PS2 disc (the setup can only check an .iso itself)."""
    i = ISO(Raw(ps2))
    cnf = next((r for r in i.listdir(i.root) if r['name'].upper() == 'SYSTEM.CNF'), None)
    if not cnf or b'SCES_545.35' not in i.read_file(cnf):
        print('not SCES-54535'); sys.exit(3)


def main(ps2, psp, eboot, outdir):
    check(ps2)
    os.makedirs(os.path.join(outdir, 'voice'), exist_ok=True)
    jun_build.main(ps2, eboot, outdir)
    sys.argv = ['jun_voice.py', ps2, psp, os.path.join(outdir, 'voice')]
    jun_voice.main()
    jun_pics.main(psp, outdir)


if __name__ == '__main__':
    main(*sys.argv[1:5])
