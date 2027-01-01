// Amorette's wrists. The game ends hand and forearm in the same place, both with a border of four corners, one
// turned by about 45 degrees against the other, so that eight points stick out. The end of the forearm moves onto the
// border of the hand: then both share corners and normals, and get one smooth surface when they are rounded.

static int am_corner(const Vtx **q, int n, const Vtx *p) {  // adds a corner once
    for (int i = 0; i < n && i < 8; i++) if (am_same(q[i]->wp, p->wp)) return n;
    if (n < 8) q[n] = p;
    return n + 1;
}
// hand: the triangles that close the hand (four for each, with a point inside the arm), arm: those of the forearms, n: all collected
static int am_wrists(const int *hand, int nh, const int *arm, int na, int n) {
    int done = 0;
    for (int i = 0; i < nh; i++) {
        const Vtx *q[8], *f[8];
        const float *at = rb_t[hand[i]].v[0].wp, reach = 0.12f * 0.12f;
        int nq = 0, nf = 0, seen[5] = { 0 }, had = rb_t[hand[i]].nrm == -1, t = 0;
        for (int j = 0; j < nh; j++) for (int c = 0; c < 3; c++) if (am_dist2(rb_t[hand[j]].v[c].wp, at) < reach) nq = am_corner(q, nq, &rb_t[hand[j]].v[c]);
        if (had || nq != 5) continue;
        for (int j = 0; j < nh; j++) for (int c = 0; c < 3; c++) for (int k = 0; k < 5; k++) if (am_same(q[k]->wp, rb_t[hand[j]].v[c].wp)) seen[k]++;
        for (int k = 1; k < 5; k++) if (seen[k] > seen[t]) t = k;
        if (seen[t] != 4) continue;  // the point belongs to all four
        float tip[3], mid[3], end[3], up[3], x[3], y[3];
        memcpy(tip, q[t]->wp, 12);
        q[t] = q[4];
        for (int k = 0; k < 3; k++) mid[k] = 0.25f * (q[0]->wp[k] + q[1]->wp[k] + q[2]->wp[k] + q[3]->wp[k]);
        for (int j = 0; j < na; j++) for (int c = 0; c < 3; c++) {  // the end of the arm is the left border of its picture
            const Vtx *v = &rb_t[arm[j]].v[c];
            if (v->u * 256 < 41 && am_dist2(v->wp, mid) < 0.09f * 0.09f) nf = am_corner(f, nf, v);
        }
        if (nf != 4) continue;
        for (int k = 0; k < 3; k++) { end[k] = 0.25f * (f[0]->wp[k] + f[1]->wp[k] + f[2]->wp[k] + f[3]->wp[k]); up[k] = mid[k] - tip[k]; }
        if (am_dist2(mid, end) > 0.04f * 0.04f || unit3(up) <= 0) continue;
        float d = 0;
        for (int k = 0; k < 3; k++) d += (f[0]->wp[k] - end[k]) * up[k];
        for (int k = 0; k < 3; k++) x[k] = f[0]->wp[k] - end[k] - d * up[k];
        if (unit3(x) <= 0) continue;
        am_cross(up, x, y);
        // which corner goes where: always turned the same way, or it would jump between two that are equally far
        Vtx to[4];
        float was[4][3];
        int used = 0;
        for (int j = 0; j < 4; j++) {
            float a[3], best = 9;
            int b = 0;
            for (int k = 0; k < 3; k++) a[k] = f[j]->wp[k] - end[k];
            float g = atan2f(dot3(a, y), dot3(a, x)) + 0.66f;
            for (int c = 0; c < 4; c++) {
                float e[3];
                for (int k = 0; k < 3; k++) e[k] = q[c]->wp[k] - mid[k];
                float h = fabsf(remainderf(atan2f(dot3(e, y), dot3(e, x)) - g, 6.2831853f));
                if (h < best) { best = h; b = c; }
            }
            used |= 1 << b;
            to[j] = *q[b];
            memcpy(was[j], f[j]->wp, 12);
            float s = 0.75f * dot3(to[j].wn, up);  // the hand closes there no longer: its border looks straight outwards
            for (int k = 0; k < 3; k++) to[j].wn[k] -= s * up[k];
            unit3(to[j].wn);
        }
        if (used != 15) continue;
        for (int j = 0; j < nh; j++) { int own = 1; for (int c = 0; c < 3; c++) if (am_dist2(rb_t[hand[j]].v[c].wp, at) >= reach) own = 0; if (own) rb_t[hand[j]].nrm = -1; }
        for (int j = 0; j < na; j++) {
            RbT *a = &rb_t[arm[j]];
            int moved = 0;
            for (int c = 0; c < 3; c++) for (int k = 0; k < 4; k++) if (am_same(a->v[c].wp, was[k])) {
                memcpy(&a->v[c].x, &to[k].x, 16); memcpy(a->v[c].wp, to[k].wp, 12); memcpy(a->v[c].wn, to[k].wn, 12);
                moved++;
                break;
            }
            if (moved == 3) a->nrm = -1;  // the flat end of the arm
        }
        for (int j = 0; j < n; j++) if (rb_t[j].nrm == 1 + AM_SKIN) for (int c = 0; c < 3; c++) for (int k = 0; k < 4; k++)
            if (am_same(rb_t[j].v[c].wp, to[k].wp)) memcpy(rb_t[j].v[c].wn, to[k].wn, 12);
        done++;
    }
    return done;
}
