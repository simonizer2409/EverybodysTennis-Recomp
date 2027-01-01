// The remastered look, part 1 (included by render.c): normals for the scenery and the list of what throws shadows.
//
// The game sends its places without normals, their light is painted into the colours of the corners. So the normal
// of a triangle comes from its corners in the world, and corners at the same place share one where the surface
// bends only a little.

#define RM_HASH 16384
static struct { float p[3]; float n[3]; uint32_t stamp; } *rm_h;
static uint32_t rm_stamp;
static float rm_view_m[12], rm_proj_m[16], rm_vp_m[6];  // eye, lens and screen of this picture
static int rm_cam_set;
// The lighter look: fewer samples and corners where it hardly shows. Always on phones, on the PC a setting for weaker
// graphics cards; there it changes between two pictures (rm_prepare).
#ifndef __ANDROID__
static int rm_lite_on = -1;
#endif
static int rm_lite(void) {
#ifdef __ANDROID__
    return 1;
#else
    if (rm_lite_on < 0) rm_lite_on = g_cfg.remaster_light;
    return rm_lite_on;
#endif
}
static int rm_vh[MAXV];  // place of a corner in rm_h

static int rm_hash_find(const float *p) {
    int32_t q[3];
    for (int k = 0; k < 3; k++) q[k] = (int32_t)floorf(p[k] * 500.f + 0.5f);
    uint32_t h = ((uint32_t)q[0] * 73856093u ^ (uint32_t)q[1] * 19349663u ^ (uint32_t)q[2] * 83492791u) & (RM_HASH - 1);
    for (int i = 0; i < 64; i++, h = (h + 1) & (RM_HASH - 1)) {
        if (rm_h[h].stamp != rm_stamp) {
            rm_h[h].stamp = rm_stamp;
            memcpy(rm_h[h].p, p, 12);
            memset(rm_h[h].n, 0, 12);
            return (int)h;
        }
        if (fabsf(rm_h[h].p[0] - p[0]) + fabsf(rm_h[h].p[1] - p[1]) + fabsf(rm_h[h].p[2] - p[2]) < 0.003f) return (int)h;
    }
    return (int)h;
}
static int rm_tri_idx(int type, int i, int *t) {  // corners of triangle i, all turned the same way
    if (type == 3) { t[0] = i * 3; t[1] = i * 3 + 1; t[2] = i * 3 + 2; return 0; }
    if (type == 5) { t[0] = 0; t[1] = i + 1; t[2] = i + 2; return 0; }
    t[0] = i; t[1] = i + 1 + (i & 1); t[2] = i + 2 - (i & 1);
    return i & 1;
}
static float rm_face(const int *t, float *n) {
    const float *a = g_vtx[t[0]].wp, *b = g_vtx[t[1]].wp, *c = g_vtx[t[2]].wp;
    float e[3], f[3];
    for (int k = 0; k < 3; k++) { e[k] = b[k] - a[k]; f[k] = c[k] - a[k]; }
    n[0] = e[1] * f[2] - e[2] * f[1]; n[1] = e[2] * f[0] - e[0] * f[2]; n[2] = e[0] * f[1] - e[1] * f[0];
    return sqrtf(n[0] * n[0] + n[1] * n[1] + n[2] * n[2]);
}
// The game leaves out what the camera does not see, but the shadow of a palm beside the picture still falls into it.
// Things that stand still are therefore kept and throw their shadow while they are not drawn.
typedef struct { uint64_t key; int first, count, group, seen, moved; uint32_t last; float at[3], mid[3], r; int off; const struct VTex *tex; uint64_t texkey; int linear, wrap_u, wrap_v; } RmKeep;
#define RM_KEEPS 2048
static RmKeep *rm_keep;
static CastV *rm_keepv;
static int rm_nkeep, rm_nkeepv;
static uint32_t rm_serial = 1;  // counts the queues
static void rm_keep_prim(int first, int count, int group, uint32_t where) {
    if (!rm_keep) { rm_keep = calloc(RM_KEEPS, sizeof(RmKeep)); rm_keepv = malloc(sizeof(CastV) * MAX_CAST); }
    const float *w = g_ge.world;
    uint64_t key = where * 0x9E3779B97F4A7C15ull ^ (uint64_t)(uint32_t)count * 0xC2B2AE3D27D4EB4Full ^ (uint64_t)(g_ds.tex.addr & 0x1FFFFFFF) << 20;
    for (int k = 0; k < 3; k++) key = (key ^ (uint64_t)(int64_t)floorf(w[9 + k] + 0.37f)) * 0x100000001B3ull;
    if (!key) key = 1;
    uint32_t h = (uint32_t)(key >> 32) & (RM_KEEPS - 1);
    RmKeep *e = NULL;
    for (int i = 0; i < 32; i++, h = (h + 1) & (RM_KEEPS - 1)) if (!rm_keep[h].key || rm_keep[h].key == key) { e = &rm_keep[h]; break; }
    if (!e) return;
    const CastV *v = g_cast + first;
    if (!e->key) {
        if (rm_nkeepv + count > MAX_CAST) return;
        e->key = key; e->first = rm_nkeepv; e->count = count;
        memcpy(e->at, v->w, 12);
        float lo[3], hi[3], r = 0;
        memcpy(lo, v->w, 12); memcpy(hi, v->w, 12);
        for (int i = 1; i < count; i++) for (int k = 0; k < 3; k++) { lo[k] = fminf(lo[k], v[i].w[k]); hi[k] = fmaxf(hi[k], v[i].w[k]); }
        for (int k = 0; k < 3; k++) { e->mid[k] = (lo[k] + hi[k]) * 0.5f; r += (hi[k] - lo[k]) * (hi[k] - lo[k]) * 0.25f; }
        e->r = sqrtf(r) + 1.2f;  // and wind
        rm_nkeepv += count;
        rm_nkeep++;
    }
    if (fabsf(e->at[0] - v->w[0]) + fabsf(e->at[1] - v->w[1]) + fabsf(e->at[2] - v->w[2]) > 0.6f) e->moved = 1;  // more than wind
    if (e->last != rm_serial) e->seen++;
    e->last = rm_serial;
    e->group = group;
    e->wrap_u = g_ds.wrap_u; e->wrap_v = g_ds.wrap_v;
    // the copy is needed when it is not drawn any more: now and then is enough
    if (!e->moved && (e->seen < 6 || !((e->seen + h) & 7))) memcpy(rm_keepv + e->first, v, sizeof(CastV) * (size_t)count);
}
static void rm_forget(void) {
    if (rm_nkeep) memset(rm_keep, 0, sizeof(RmKeep) * RM_KEEPS);
    rm_nkeep = rm_nkeepv = 0;
}
static CastG *rm_cast_group(int corners) {  // the list for the state g_ds; NULL: throws no shadow
    const DS *d = &g_ds;
    if (!d->P.ztest || !d->P.zwrite || g_ncast + corners > MAX_CAST) return NULL;
    if (!g_cast) { g_cast = malloc(sizeof(CastV) * MAX_CAST); g_castg = malloc(sizeof(CastG) * MAX_CASTG); }
    if (!g_ncastg || memcmp(&g_castg[g_ncastg - 1].st, d, sizeof(DS))) {
        if (g_ncastg == MAX_CASTG) return NULL;
        g_castg[g_ncastg].st = *d;
        g_castg[g_ncastg].first = g_ncast;
        g_castg[g_ncastg++].count = 0;
    }
    return &g_castg[g_ncastg - 1];
}
static void rm_cast(int type, int ntri, int still, uint32_t where) {
    if (!rm_cast_group(ntri * 3)) return;
    int first = g_ncast;
    for (int i = 0; i < ntri; i++) {
        int t[3];
        rm_tri_idx(type, i, t);
        int out = 0;  // the sky is a dome around everything
        for (int k = 0; k < 3; k++) {
            const float *w = g_vtx[t[k]].wp;
            if (fabsf(w[0]) > 90.f || fabsf(w[2]) > 90.f) out |= 1;
            if (fabsf(w[0]) > 450.f || fabsf(w[1]) > 60.f || fabsf(w[2]) > 450.f) out |= 2;
        }
        if (out & 2 || (out && !g_ds.P.tex)) continue;
        for (int k = 0; k < 3; k++) {
            const Vtx *v = &g_vtx[t[k]];
            CastV *o = &g_cast[g_ncast++];
            memcpy(o->w, v->wp, 12);
            o->uv[0] = v->u; o->uv[1] = v->v;
            o->col = rm_colour(v) & (out ? 0xFFFFFFu : ~0u);
        }
    }
    g_castg[g_ncastg - 1].count = g_ncast - g_castg[g_ncastg - 1].first;
    if (still && g_ncast > first) rm_keep_prim(first, g_ncast - first, g_ncastg - 1, where);
}
#include "remaster_rock.inc"
static int cl_on;  // net and flags of remaster_cloth.inc were drawn in the picture before: the game's own net is left out
// is this triangle list the band of the game's net or its buckle? places in the world
static int cl_is_net(int count) {
    if (count > 600) return 0;
    float lo[3] = { 1e9f, 1e9f, 1e9f }, hi[3] = { -1e9f, -1e9f, -1e9f };
    for (int i = 0; i < count; i++) for (int k = 0; k < 3; k++) { float w = g_vtx[i].wp[k]; if (w < lo[k]) lo[k] = w; if (w > hi[k]) hi[k] = w; }
    if (lo[2] < -0.03f || hi[2] > 0.03f || hi[1] > 0 || lo[1] < -1.06f) return 0;
    if (lo[0] < -4.9f && hi[0] > 4.9f) return lo[0] > -5 && hi[0] < 5 && lo[1] < -1.0f;           // the band
    return lo[0] > -0.06f && hi[0] < 0.06f && hi[0] - lo[0] > 0.09f && lo[1] > -0.30f && hi[1] < -0.18f && hi[1] - lo[1] > 0.08f;  // the buckle
}

#include "remaster_round.inc"

// draws the primitive in place of do_prim; 0: nothing for the new look
static int rm_geo(int type, int count, const VtxFmt *f, int flat) {
    if (type < 3 || type > 5) return 0;
    int ntri = type == 3 ? count / 3 : count - 2;
    if (ntri <= 0) return 0;
    g_rm_nrm = f->nrm != 0;
    // black, see-through areas are the painted shadows of the PSP: real ones take their place
    int black = g_ds.P.blend && g_vtx[0].lit > 0.5f, clear = 0;
    for (int i = 0; i < count && black; i++) {
        if (g_vtx[i].base[0] + g_vtx[i].base[1] + g_vtx[i].base[2] > 0.02f) black = 0;
        if (g_vtx[i].a < 0.95f) clear = 1;
    }
    if (black && clear) return 1;
    if (cl_on && cl_is_net(count)) return 1;
    if (!rm_cam_set && g_ds.P.ztest && g_ds.P.zwrite && g_vtx[0].lit > 0.5f) {
        rm_cam_set = 1;
        memcpy(rm_view_m, g_ge.view, sizeof(rm_view_m));
        memcpy(rm_proj_m, g_ge.proj, sizeof(rm_proj_m));
        rm_vp_m[0] = f24(R(GE_VIEWPORTXSCALE)); rm_vp_m[1] = f24(R(GE_VIEWPORTXCENTER)) - (R(GE_OFFSETX) & 0xFFFF) / 16.f;
        rm_vp_m[2] = f24(R(GE_VIEWPORTYSCALE)); rm_vp_m[3] = f24(R(GE_VIEWPORTYCENTER)) - (R(GE_OFFSETY) & 0xFFFF) / 16.f;
        rm_vp_m[4] = f24(R(GE_VIEWPORTZSCALE)); rm_vp_m[5] = f24(R(GE_VIEWPORTZCENTER));
    }
    uint32_t where = R(GE_VADDR) ^ (f->idx ? R(GE_IADDR) * 31u : 0);
    if (!f->wt && !flat) rc_listen(type, ntri);
    if (rb_add(type, ntri, f, flat, where)) return 1;
    if (rb_n) rb_flush();
    rm_cast(type, ntri, !f->wt, where);
    if (g_rm_nrm) return 0;
    if (!rm_h) rm_h = calloc(RM_HASH, sizeof(*rm_h));
    // the eye in the world: a normal without a known side looks at it
    const float *V = g_ge.view;
    float eye[3];
    for (int k = 0; k < 3; k++) eye[k] = -(V[9] * V[k * 3] + V[10] * V[k * 3 + 1] + V[11] * V[k * 3 + 2]);
    int smooth = count < RM_HASH / 2;
    if (smooth) {
        if (!++rm_stamp) { memset(rm_h, 0, sizeof(*rm_h) * RM_HASH); rm_stamp = 1; }
        for (int i = 0; i < count; i++) rm_vh[i] = rm_hash_find(g_vtx[i].wp);
        for (int i = 0; i < ntri; i++) {
            int t[3];
            float n[3];
            rm_tri_idx(type, i, t);
            if (rm_face(t, n) <= 0) continue;
            for (int k = 0; k < 3; k++) for (int q = 0; q < 3; q++) rm_h[rm_vh[t[k]]].n[q] += n[q];
        }
    }
    for (int i = 0; i < ntri; i++) {
        int t[3], odd = rm_tri_idx(type, i, t);
        Vtx v[3] = { g_vtx[t[0]], g_vtx[t[odd ? 2 : 1]], g_vtx[t[odd ? 1 : 2]] };  // the game's order, for its culling
        if (cull_tri(&v[0], &v[1], &v[2], 0, odd)) continue;
        float n[3], l = rm_face(t, n);
        if (l <= 0) { n[1] = -1; l = 1; }
        for (int k = 0; k < 3; k++) n[k] /= l;
        float side = 0;
        for (int k = 0; k < 3; k++) side += n[k] * (eye[k] - v[0].wp[k]);
        side = side < 0 ? -1.f : 1.f;
        for (int c = 0; c < 3; c++) {
            const float *m = n;
            float s[3];
            if (smooth) {
                memcpy(s, rm_h[rm_vh[t[c == 0 ? 0 : odd ? 3 - c : c]]].n, 12);
                float sl = sqrtf(s[0] * s[0] + s[1] * s[1] + s[2] * s[2]);
                if (sl > 0) {
                    for (int k = 0; k < 3; k++) s[k] /= sl;
                    if (s[0] * n[0] + s[1] * n[1] + s[2] * n[2] > 0.7f) m = s;
                }
            }
            for (int k = 0; k < 3; k++) v[c].wn[k] = m[k] * side;
        }
        draw_tri_clip(&v[0], &v[1], &v[2], 0, flat, &g_vtx[type == 3 ? i * 3 + 2 : i + 2]);
    }
    return 1;
}
