"""PSP motion -> PS2 ANI2 of a PS2 character (Weg 2: PS2 model, skeleton and animations in the PSP game).

The PSP game asks for a motion pair per player and frame (f_088C23A8, see --trace-motion):
A_* = upper body, B_* = lower body, no prefix = whole body. Its motions are shared by all
characters (pc099) and live in xbdata/game/400_pc/face/common_motion_0..3.xb (.i3m files).
Placeholders in the names: %s = s/d (one/two-handed) for shots, m/f (male/female) for ball and
npc999 reactions, %02d = character for the re_pc reactions.

A PS2 character has only whole-body animations (about 50, data/<pcNN>ANI.XB). So both layers are
mapped on their own and split by bone: legs (Bip01, Pelvis, Thigh, Calf, Foot, Toe) from the B
layer, the rest from the A layer. Whole-body PSP motions drive all bones.

Each rule: PSP template (without A_/B_, pc099 and the _00/_01 suffix, %s removed) -> (PS2 name, mode, sure)
mode: 'loop', 'once', 'hold' (stop on the last frame), 'part:a-b' (only that part, as fractions)
sure: True if name and look match, False for a guess that needs a look in the game.
"""
import re

# PS2 name without the pcNN_ part, e.g. 'mo_ad00' -> mo_pc02_ad00
RULES = [
    # standing, waiting
    (r'mo_aw_01$', 'mo_ad01', 'loop', True),
    (r'mo_aw$', 'mo_ad00', 'loop', True),
    (r'mo_aw_(mt|int\d?)$', 'mo_ad00', 'loop', False),
    (r'mo_aw_end(_01)?$', 'mo_ad00', 'once', False),
    # moving
    (r'mo_st_([frlb])$', r'mo_run_\1', 'loop', False),     # short steps: run cycle, slower
    (r'mo_run_([frlb])$', r'mo_run_\1', 'loop', True),
    (r'mo_dush2?$', 'mo_dush_f', 'loop', True),
    (r'mo_dush_end2?$', 'mo_dush_f', 'once', False),
    (r'mo_serve_([rl])$', r'mo_serve_\1', 'loop', True),     # walk to the serve position
    # take-back (racket back while waiting for the ball)
    (r'mo_([fb])_tb(aw)?(_st)?(_end)?(_01)?$', r'mo_tb_\1_ad00', 'loop', True),
    (r'mo_([fb])_mt$', r'mo_tb_\1_ad00', 'loop', False),
    (r'mo_s_tb$', 'sh_s_n', 'part:0-0.3', False),
    (r'sh_s_aw$', 'sh_s_n', 'part:0-0.3', False),
    (r'mo_([fb])_vh_st$', r'sh_\1_v', 'part:0-0.3', False),
    # receive / lunge
    (r'mo_rcv_st_[frlb]$', 'mo_receive_f', 'once', False),
    (r'sh_rcv_up_[frlb]$', 'mo_receive_f', 'once', False),
    # fall and get up
    (r'mo_ko_si(up)?$', 'sh_f_k01', 'part:0.5-1', False),
    (r'mo_tu$', 'mo_ad00', 'loop', False),
    # ground strokes
    (r'sh_([fb])_t(_w_s|2)?$', r'sh_\1_t', 'once', True),
    (r'sh_([fb])_f$', r'sh_\1_t_c', 'once', False),           # flat: the PS2 chance shot
    (r'sh_([fb])_(s|s_s|sl|sl2|s2)$', r'sh_\1_s', 'once', True),
    (r'sh_([fb])_d$', r'sh_\1_s', 'once', False),             # drop: slice
    (r'sh_([fb])_l$', r'sh_\1_l', 'once', True),
    (r'sh_([fb])_air$', r'sh_\1_k01', 'once', False),         # jump / dive
    (r'sh_([fb])_miss$', r'sh_\1_w', 'once', False),
    # volleys, smash
    (r'sh_([fb])_vl$', r'sh_\1_v_l', 'once', True),
    (r'sh_([fb])_(v|v_s|vhn|vh)$', r'sh_\1_v', 'once', True),
    (r'sh_s_n$', 'sh_s_n', 'once', True),
    (r'sh_s_miss$', 'sh_s_n', 'once', False),
    # serve
    # waiting with the ball: in the PS2 game (PCSX2) she stands upright, ball at the hip, racket hanging;
    # the first frame of the side step is that stance. The bounce is the start of up00 (the toss).
    (r'sh_serve_aw0[0-3]$', 'mo_serve_r', 'part:0-0', False),
    # PS2 serve (rendered): up00 = wind-up and toss, arm up from about 0.75 of it and held;
    # serve_t starts from that arm-up pose and hits; up01/serve_u are the other serve pair
    (r'sh_serve_toss$', 'sh_serve_up00', 'part:0-0.78', False),
    (r'sh_serve_ca$', 'mo_ad00', 'once', False),
    (r'sh_serve_t$', 'sh_serve_t', 'once', True),
    (r'sh_serve_f$', 'sh_serve_u', 'once', False),
    (r'sh_serve_miss$', 'sh_serve_t', 'once', False),
    (r'mo_ball(_b|_hs|_hs_b)?(_loop|_dum)?$', 're_ball', 'loop', False),
    # reactions (pc%02d = the character's own, npc999 = generic)
    # the PSP repeats the _loop motion (time from 0 each round): hold the PS2 reaction's last pose
    (r're_(gu|di)(_set)?\d*_loop$', r're_\1\2', 'part:1-1', True),
    (r're_(gu|di)(_set)?\d*$', r're_\1\2', 'once', True),
    # walk back after a point (PSP: upper body re_co, legs run_f, about 1.6 s, 2-4 m along its heading).
    # PS2: re_gu_set / re_di_set (1.6 / 1.7 s) are a few steps forward on the spot; the runtime takes
    # them for the whole body (ps2char.c, walk_turn). The co number does NOT say who won the point (a lost
    # point gave co04 in the game, 2026-12-13); the hybrid pose draws the PSP walk instead, these two are
    # only the fallback (PS2CHAR_PS2ANIM=1). Winner and loser are told by the reactions: gu won, di lost.
    (r're_co0[1-5]$', 're_gu_set', 'once', False),
    (r're_co(0[6-9]|10)$', 're_di_set', 'once', False),
    (r're_pre00$', 'mo_ad00', 'loop', False),
    (r're_st0[0-2]_[12]$', 'mo_ad00', 'loop', False),
    (r're_si0[0-2](_\d)?(_\d+)?$', 'mo_ad00', 'loop', False),  # sitting on the bench: no PS2 motion
]


def key(psp):
    """'A_sh_pc099_f_t_%s_00' -> 'sh_f_t', 're_pc%02d_gu01_loop' -> 're_gu01_loop'"""
    n = re.sub(r'^[AB]_', '', psp)
    n = re.sub(r'_n?pc(099|999|%02d|\d\d)', '', n)
    n = n.replace('_%s', '').replace('%s', '')
    n = re.sub(r'_dum$', '', n)
    n = re.sub(r'_(00|01)$', lambda m: '_01' if m.group(1) == '01' and n.startswith('mo_aw') else '', n)
    return n


def resolve(psp, pc='pc02', tired=False):
    """-> (PS2 animation name, mode, sure) or None"""
    k = key(psp)
    for pat, rep, mode, sure in RULES:
        if re.match(pat, k):
            name = re.sub(pat, rep, k)
            if tired and name.startswith(('mo_run_', 'mo_dush_')): name += '_ti'
            return name.replace('_', '_%s_' % pc, 1), mode, sure
    return None


def layer(psp):
    """0 upper body, 1 lower body, -1 whole body"""
    return 0 if psp.startswith('A_') else 1 if psp.startswith('B_') else -1


LEG_BONES = ('Bip01', 'Bip01Pelvis', 'Thigh', 'Calf', 'Foot', 'Toe')


def from_lower(bone):
    """True if a bone takes its pose from the lower body (B) motion"""
    return bone in LEG_BONES[:2] or any(p in bone for p in LEG_BONES[2:])


if __name__ == '__main__':
    import sys, os
    names = [l.split()[-1] for l in open(sys.argv[1])] if len(sys.argv) > 1 else []
    have = set(os.path.splitext(f)[0] for f in os.listdir(sys.argv[2])) if len(sys.argv) > 2 else None
    for n in names:
        r = resolve(n)
        bad = r and have is not None and r[0] not in have
        print('%-32s %-6s -> %s%s' % (n, 'AB-'[layer(n)] if layer(n) >= 0 else '-', r if r else 'NONE', '  MISSING' if bad else ''))
