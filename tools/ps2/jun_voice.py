"""Jun's PS2 voice for the PSP game, in place of Amorette's (character 5):
jun_voice.py PS2.iso PSP.iso OUTDIR [LANG]   (LANG: the PS2 archive's last letter, 0-4 or B; default 0)

Writes OUTDIR/sas.bin. sas.c plays a sound of Jun's when the game starts one of Amorette's while Jun is shown or
chosen (ps2char_sas), with the game's own pitch for it. sas.bin: 'JSAS', count, then per sound 64 bytes of
Amorette's from its second block, Jun's rate, size and PS-ADPCM.

PS2: /SND/VOICE/PC/PC02VCE<n>.XB<LANG> each hold an SShd/SSbd bank (.hd + .bd): sets a, b (singles), c, d
(the same sounds as a, b), dvv a (doubles). The .hd's tone table is at u32 0x24, 16 bytes a tone: the tone's
sound starts at u16 * 8 in the .bd, the u16 standing right after the tone's row. 32 tones, PS-ADPCM.
PSP: game/400_pc/face_voice/sgv_pc05{a,b}{,_rev}.xb each hold one SGXD (.sgd): RGND (key 0x20 + i -> wave i),
SEQD, WAVE (33 entries of 0x38 bytes: codec, rate, samples, size, start, end), NAME (the events:
pc_voice_smash_0 ... pc_voice_chance), data at the header's offset. Wave i is for event i (the order of the PS2
tones is the same; the PSP's last one, pc_voice_chance, has no PS2 tone: Jun's first shout).
Menus: PSP selection_pc05_0/1 (chrsel_010_param.xb: choosing her) and confirmation_pc05_0/1 (lastconfirm_10.xb,
EU and US: the overview) get her PS2 match start calls (tones 17, 18): the PS2 has no select call (its menu
banks ITG02_N/_C hold a loser's lines).
The game plays its voices, marked 44100, at about 24000 Hz; RATE is hers relative to that (sas.c: rate / 24000).
The output is made from the user's discs and is not to be published."""
import os, struct, sys
sys.path.insert(0, os.path.dirname(os.path.abspath(__file__)))
from ps2iso import Raw
from iso import ISO
from xbx import unpack

RATE = 19200  # by ear in the game (F6/F7): 80 % of the game's own voices
OVERVIEW = 2228 / 1857  # the game plays Amorette's overview calls at pitch 0x741, her others at 0x8B4: Jun's alike
# PSP event -> PS2 tone, chosen by meaning. What the events are (Amorette's lines, by ear): receive surprised
# grunts, swing grunts, body "ouch", start "here I go", match "time to say farewell", rep_get "that went well",
# point_get "I did it" / "nice one", point_lost pouting, rep_lost "bye bye" (the other side missed),
# gut "how was that?" (pleased), set_get "that was entertaining", set_lost "why? enough!" / "not again",
# chance "now's my chance".
# Jun's set a: 0-16 shouts and grunts (11 surprised), 17 are you ready, 18 here it goes, 19 time to finish it,
# 20 great, 21 right, 22 yeah, 23 ya, 24 enough, 25 what, 26 aw, 27 I was careless, 28 all right what's next,
# 29 please this is nothing, 30 I lost, 31 how could this happen.
# Set b: as a up to 19, 20 go, 21 gotcha, 22 yeah, 23 oh, 24 whoah, 25 enough, 26 I was careless,
# 27 a short grunt, 28 all right, 29 I'm playing for keeps, 30 aw no!, 31 unacceptable.
SHOTS = list(range(17))
MAP = {'a': SHOTS + [17, 18, 19, 20, 21, 22, 27, 26, 23, 22, 20, 28, 29, 24, 31, 18],
       'b': SHOTS + [17, 18, 19, 21, 21, 22, 23, 30, 24, 22, 21, 28, 29, 25, 31, 20]}
# Doubles (PSP dgv_pc05{a,b}{,_rev}: 26 events) <- PS2 dvv_vc02a (archive 4, 19 tones, 'd') or her singles
# lines ('s', from set a or b). Jun's doubles lines: 0 yah, 1 hah, 2 huh, 3, 4 grunts, 5 ah, 6 no (high),
# 7 ay, 8 huah, 9 grunt, 10 heads up, 11 yours, 12 get it, 13 great, 14 go, 15 woah, 16 ah, 17 gotcha,
# 18 ah, rats!. The PSP's doubles-only calls (Amorette, by ear): a 'careful now', 'get it', 'show me your skills',
# 'what happened?', a grunt; b 'I've got this', 'help', 'hello sir', 'are you ok?', a grunt.
# The game plays Amorette's doubles recordings at pitch 0x5CE, her singles ones at 0x8B4 (log): Jun's are scaled
# by DOUBLES so hers sound alike in both.
DOUBLES = 2228 / 1486 * 1.12  # by ear: x1.48 in all was too high, x1.2 too dark
DMAP = [('d', 1), ('d', 8), ('d', 2), ('d', 4), ('d', 9), ('d', 3), ('d', 5), ('d', 15), ('d', 7), ('d', 0),
        ('d', 16),                                          # body
        ('s', 17), ('s', 18), ('s', 19),                    # start, match point
        ('d', 17), ('d', 13), ('d', 18),                    # point won (gotcha, great), lost (rats!)
        ('s', 22), ('s', 28), ('s', 31), ('s', 18),         # pleased, set won, set lost, chance
        ('d', 10), ('d', 12), ('s', 17), ('a', 25), ('d', 3)]  # heads up, get it, are you ready, what, grunt
DMAP_B = {16: ('d', 6), 21: ('b', 21), 22: ('d', 11)}  # set b: no, gotcha, yours
# The scenes after a match (PSP hnr_pc05{,_rev}, 020_prize_pc05.xb). Waves by the NAME table's ids, not its (sorted) order:
# winA_0, winA_1, winB_0, winB_1, loseA_0, loseA_1 (one of them 'why must I lose'), good, bad.
# Jun: please this is nothing, all right, great, right | I lost, how could this happen | yeah, aw no!
PRIZE = [('a', 29), ('b', 28), ('a', 20), ('a', 21), ('a', 30), ('a', 31), ('a', 22), ('b', 30)]
SETS = [('a', 0, 'a'), ('b', 1, 'b'), ('a_rev', 2, 'c'), ('b_rev', 3, 'd')]  # PSP name, PS2 archive, PS2 set


def ps2_tones(hd, bd):
    t = struct.unpack_from('<I', hd, 0x24)[0]
    offs = []
    k = 1
    while t + 16 * k + 2 <= len(hd):
        offs.append(struct.unpack_from('<H', hd, t + 16 * k)[0] * 8)
        k += 1
    ends = sorted(set(offs)) + [len(bd)]
    return [bd[o:ends[ends.index(o) + 1]] for o in offs]


def sgd_waves(d):
    do = struct.unpack_from('<I', d, 8)[0]
    o = 0x10
    while struct.unpack_from('<4s', d, o)[0] != b'WAVE': o += 8 + struct.unpack_from('<I', d, o + 4)[0]
    n = struct.unpack_from('<I', d, o + 12)[0]
    return [d[do + e[12]:do + e[13]] for e in (struct.unpack_from('<14I', d, o + 16 + i * 0x38) for i in range(n))]


def main():
    ps2, psp, outdir = sys.argv[1], sys.argv[2], sys.argv[3]
    lang = sys.argv[4] if len(sys.argv) > 4 else '0'
    i2, ip = ISO(Raw(ps2)), ISO(Raw(psp))
    os.makedirs(outdir, exist_ok=True)

    def ps2_bank(path, end):
        fs = dict(unpack(i2.read_file(i2.find(path)), verbose=False))
        return ps2_tones(next(v for k, v in fs.items() if k.lower().endswith(end + '.hd')),
                         next(v for k, v in fs.items() if k.lower().endswith(end + '.bd')))

    def psp_sgd(path, end):
        fs = dict(unpack(ip.read_file(ip.find(path)), verbose=False))
        return next(v for k, v in fs.items() if k.lower().endswith(end))

    pairs, single = [], {}
    for pspname, arch, setl in SETS:
        tones = ps2_bank('/SND/VOICE/PC/PC02VCE%d.XB%s' % (arch, lang), '_vc02' + setl)
        single[setl] = tones
        if pspname == 'a': start = tones[17:19]
        fn = 'sgv_pc05%s.xb' % pspname
        amo = sgd_waves(psp_sgd('/PSP_GAME/USRDIR/xbdata/game/400_pc/face_voice/' + fn, '.sgd'))
        for i, w in enumerate(amo):
            m = MAP.get(setl in 'ac' and 'a' or 'b', list(range(32)) + [0])
            pairs.append((w, tones[m[i]], RATE))
    dbl = ps2_bank('/SND/VOICE/PC/PC02VCE4.XB%s' % lang, 'dvv_vc02a')
    for s in ('a', 'b', 'a_rev', 'b_rev'):
        amo = sgd_waves(psp_sgd('/PSP_GAME/USRDIR/xbdata/game/400_pc/face_voice/dgv_pc05%s.xb' % s, '.sgd'))
        for i, w in enumerate(amo):
            src, n = DMAP_B.get(i, DMAP[i]) if s[0] == 'b' else DMAP[i]
            pairs.append((w, dbl[n] if src == 'd' else single[s[0] if src == 's' else src][n], round(RATE * DOUBLES)))
    for k in range(2):
        pairs.append((sgd_waves(psp_sgd('/PSP_GAME/USRDIR/xbdata/menu/chrsel_010_param.xb', 'mv_selection.sgd'))[10 + k], start[k], RATE))
        for reg in ('eu', 'us'):
            pairs.append((sgd_waves(psp_sgd('/PSP_GAME/USRDIR/xbdata/menu/lastconfirm_10.xb', 'mv_confirmation_%s.sgd' % reg))[10 + k], start[k], round(RATE * OVERVIEW)))
    for s in ('hnr_pc05.sgd', 'hnr_pc05_rev.sgd'):
        for w, (src, n) in zip(sgd_waves(psp_sgd('/PSP_GAME/USRDIR/xbdata/game/700_prize/020_prize_pc05.xb', s)), PRIZE):
            pairs.append((w, single[src][n], RATE))
    # the locker's call after a change of clothes; the opponent select's
    pairs.append((sgd_waves(psp_sgd('/PSP_GAME/USRDIR/xbdata/menu/chrsel_040_voice.xb', 'mv_closet_pc05.sgd'))[0], single['a'][22], RATE))
    for k in range(2):
        pairs.append((sgd_waves(psp_sgd('/PSP_GAME/USRDIR/xbdata/menu/exhibitiondisp03.xb', 'vs_chara_selection.sgd'))[10 + k], start[k], RATE))
    seen, out = set(), b''
    for amo, jun, rate in pairs:
        sig = amo[16:80]
        if sig in seen: continue
        seen.add(sig)
        out += sig + struct.pack('<II', rate, len(jun)) + jun
    open(os.path.join(outdir, 'sas.bin'), 'wb').write(b'JSAS' + struct.pack('<I', len(seen)) + out)
    print('sas.bin: %d sounds, %d KiB' % (len(seen), len(out) // 1024))


if __name__ == '__main__':
    main()
