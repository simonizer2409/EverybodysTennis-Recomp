// Translates a compute shader (DXBC, shader model 5) into SPIR-V for Vulkan. Only what the shaders of the frame
// generation use (framegen.inc): straight code with if/else, 2D textures, typed outputs, one shared memory block.
// Registers are kept as four 32 bit words; every instruction reads them as the kind of number it needs.
// Bindings: textures t# = 0.., outputs u# = 12.., samplers s# = 20..; the constant buffer is push constants.

typedef struct { uint32_t *w; size_t n, cap; } SpvBuf;
static void spv_w(SpvBuf *b, uint32_t v) {
    if (b->n == b->cap) { b->cap = b->cap ? b->cap * 2 : 1024; b->w = realloc(b->w, b->cap * 4); }
    b->w[b->n++] = v;
}
static void spv_op(SpvBuf *b, int op, int n, ...) {
    va_list a;
    spv_w(b, (uint32_t)(n + 1) << 16 | (uint32_t)op);
    va_start(a, n);
    for (int i = 0; i < n; i++) spv_w(b, va_arg(a, uint32_t));
    va_end(a);
}

#define DX_MAXC 8192
typedef struct {
    const uint32_t *t, *end;
    SpvBuf deco, glob, vars, code;          // decorations; types, constants, globals; locals; instructions
    uint32_t id, ext;
    uint32_t t_void, t_bool, t_b4, t_u, t_i, t_f, t_u2, t_i2, t_u3, t_f2, t_f3, t_f4, t_u4;
    uint32_t t_img, t_smp, t_si, t_pf_u4, t_pw_u, t_pp_f4, t_pi_u3, t_f3n;
    uint32_t temp[128], tex[16], smp[4], uav[8], uavt[8], tgsm, tgsm_words, tgsm_stride, pc, in_tid, in_ltid, in_gid;
    int ntemp, group[3];
    const uint8_t *uavfmt;
    struct { uint32_t type, v; } ck[DX_MAXC];
    uint32_t cid[DX_MAXC];
    int nc;
    struct { uint32_t a[4], type, id; } cc[DX_MAXC];
    int ncc;
    uint32_t if_merge[16], if_else[16];
    int nif, bad;
} Dx;

static uint32_t dx_id(Dx *d) { return d->id++; }
static uint32_t dx_const(Dx *d, uint32_t type, uint32_t v) {
    for (int i = 0; i < d->nc; i++) if (d->ck[i].type == type && d->ck[i].v == v) return d->cid[i];
    if (d->nc == DX_MAXC) { d->bad = 1; return d->cid[0]; }
    uint32_t id = dx_id(d);
    spv_op(&d->glob, 43, 3, type, id, v);
    d->ck[d->nc].type = type; d->ck[d->nc].v = v; d->cid[d->nc++] = id;
    return id;
}
static uint32_t dx_const4(Dx *d, uint32_t type, uint32_t scalar, const uint32_t *v) {
    uint32_t e[4];
    for (int i = 0; i < 4; i++) e[i] = dx_const(d, scalar, v[i]);
    for (int i = 0; i < d->ncc; i++) if (d->cc[i].type == type && !memcmp(d->cc[i].a, e, 16)) return d->cc[i].id;
    if (d->ncc == DX_MAXC) { d->bad = 1; return d->cc[0].id; }
    uint32_t id = dx_id(d);
    spv_op(&d->glob, 44, 6, type, id, e[0], e[1], e[2], e[3]);
    memcpy(d->cc[d->ncc].a, e, 16); d->cc[d->ncc].type = type; d->cc[d->ncc++].id = id;
    return id;
}
static uint32_t dx_splat(Dx *d, uint32_t type, uint32_t scalar, uint32_t v) { uint32_t a[4] = { v, v, v, v }; return dx_const4(d, type, scalar, a); }
static uint32_t dx_1(Dx *d, int op, uint32_t type, uint32_t a) { uint32_t r = dx_id(d); spv_op(&d->code, op, 3, type, r, a); return r; }
static uint32_t dx_2(Dx *d, int op, uint32_t type, uint32_t a, uint32_t b) { uint32_t r = dx_id(d); spv_op(&d->code, op, 4, type, r, a, b); return r; }
static uint32_t dx_x1(Dx *d, int f, uint32_t type, uint32_t a) { uint32_t r = dx_id(d); spv_op(&d->code, 12, 5, type, r, d->ext, (uint32_t)f, a); return r; }
static uint32_t dx_x2(Dx *d, int f, uint32_t type, uint32_t a, uint32_t b) { uint32_t r = dx_id(d); spv_op(&d->code, 12, 6, type, r, d->ext, (uint32_t)f, a, b); return r; }
static uint32_t dx_x3(Dx *d, int f, uint32_t type, uint32_t a, uint32_t b, uint32_t c) { uint32_t r = dx_id(d); spv_op(&d->code, 12, 7, type, r, d->ext, (uint32_t)f, a, b, c); return r; }
static uint32_t dx_load(Dx *d, uint32_t type, uint32_t p) { return dx_1(d, 61, type, p); }
static uint32_t dx_shuf4(Dx *d, uint32_t type, uint32_t a, uint32_t b, const int *s) {
    uint32_t r = dx_id(d);
    spv_op(&d->code, 79, 8, type, r, a, b, (uint32_t)s[0], (uint32_t)s[1], (uint32_t)s[2], (uint32_t)s[3]);
    return r;
}
static uint32_t dx_part(Dx *d, uint32_t type, uint32_t v, int i) { uint32_t r = dx_id(d); spv_op(&d->code, 81, 4, type, r, v, (uint32_t)i); return r; }
static uint32_t dx_lo2(Dx *d, uint32_t type, uint32_t v) { uint32_t r = dx_id(d); spv_op(&d->code, 79, 6, type, r, v, v, 0u, 1u); return r; }
static uint32_t dx_four(Dx *d, uint32_t type, uint32_t a, uint32_t b, uint32_t c, uint32_t e) { uint32_t r = dx_id(d); spv_op(&d->code, 80, 6, type, r, a, b, c, e); return r; }
static uint32_t dx_bits(Dx *d, uint32_t type, uint32_t v) { return dx_1(d, 124, type, v); }

typedef struct { int type, mask, swz[4], neg, abs, ncomp; uint32_t idx[3], imm[4]; } DxOp;
static uint32_t dx_tok(Dx *d) { if (d->t >= d->end) { d->bad = 1; return 0; } return *d->t++; }
static void dx_operand(Dx *d, DxOp *o) {
    memset(o, 0, sizeof(*o));
    uint32_t t = dx_tok(d);
    o->type = t >> 12 & 255;
    o->ncomp = (t & 3) == 2 ? 4 : (t & 3);
    int mode = t >> 2 & 3;
    o->mask = 15;
    for (int i = 0; i < 4; i++) o->swz[i] = i;
    if (o->ncomp == 4) {
        if (mode == 0) o->mask = t >> 4 & 15;
        else if (mode == 1) for (int i = 0; i < 4; i++) o->swz[i] = t >> (4 + 2 * i) & 3;
        else for (int i = 0; i < 4; i++) o->swz[i] = t >> 4 & 3;
    }
    for (uint32_t e = t; e >> 31;) {
        e = dx_tok(d);
        if ((e & 63) == 1) { int m = e >> 6 & 255; o->neg = m & 1; o->abs = m >> 1 & 1; }
    }
    if (o->type == 4) {
        for (int i = 0; i < (o->ncomp == 4 ? 4 : 1); i++) o->imm[i] = dx_tok(d);
        if (o->ncomp != 4) o->imm[1] = o->imm[2] = o->imm[3] = o->imm[0];
        return;
    }
    int nd = t >> 20 & 3;
    for (int i = 0; i < nd && i < 3; i++) {
        if (t >> (22 + 3 * i) & 7) { d->bad = 1; return; }
        o->idx[i] = dx_tok(d);
    }
}
// the four words of a source
static uint32_t dx_src(Dx *d, const DxOp *o) {
    uint32_t v;
    switch (o->type) {
    case 0: if (o->idx[0] >= 128) { d->bad = 1; return 0; } v = dx_load(d, d->t_u4, d->temp[o->idx[0]]); break;
    case 4: return dx_const4(d, d->t_u4, d->t_u, o->imm);
    case 8: {
        if (o->idx[1] > 2) { d->bad = 1; return 0; }
        uint32_t p = dx_id(d);
        spv_op(&d->code, 65, 5, d->t_pp_f4, p, d->pc, dx_const(d, d->t_i, 0), dx_const(d, d->t_i, o->idx[1]));
        v = dx_bits(d, d->t_u4, dx_load(d, d->t_f4, p));
        break;
    }
    case 32: case 33: case 34: {
        uint32_t x = dx_load(d, d->t_u3, o->type == 32 ? d->in_tid : o->type == 33 ? d->in_gid : d->in_ltid);
        uint32_t r = dx_id(d);
        spv_op(&d->code, 80, 4, d->t_u4, r, x, dx_const(d, d->t_u, 0));
        v = r;
        break;
    }
    default: d->bad = 1; return 0;
    }
    return dx_shuf4(d, d->t_u4, v, v, o->swz);
}
static uint32_t dx_srcf(Dx *d, const DxOp *o) {
    uint32_t v = dx_bits(d, d->t_f4, dx_src(d, o));
    if (o->abs) v = dx_x1(d, 4, d->t_f4, v);
    if (o->neg) v = dx_1(d, 127, d->t_f4, v);
    return v;
}
static uint32_t dx_srci(Dx *d, const DxOp *o) {
    uint32_t v = dx_src(d, o);
    return o->neg ? dx_1(d, 126, d->t_u4, v) : v;
}
static void dx_store(Dx *d, const DxOp *o, uint32_t v) {  // v: four words
    if (o->type == 13) return;
    if (o->type != 0 || o->idx[0] >= 128) { d->bad = 1; return; }
    uint32_t p = d->temp[o->idx[0]];
    if (o->mask != 15) {
        int s[4];
        for (int i = 0; i < 4; i++) s[i] = o->mask >> i & 1 ? 4 + i : i;
        v = dx_shuf4(d, d->t_u4, dx_load(d, d->t_u4, p), v, s);
    }
    spv_op(&d->code, 62, 2, p, v);
}
static void dx_storef(Dx *d, const DxOp *o, uint32_t v, int sat) {
    if (sat) v = dx_x3(d, 43, d->t_f4, v, dx_splat(d, d->t_f4, d->t_f, 0), dx_splat(d, d->t_f4, d->t_f, 0x3F800000));
    dx_store(d, o, dx_bits(d, d->t_u4, v));
}
static void dx_storeb(Dx *d, const DxOp *o, uint32_t b) {  // true: all bits
    uint32_t r = dx_id(d);
    spv_op(&d->code, 169, 5, d->t_u4, r, b, dx_splat(d, d->t_u4, d->t_u, ~0u), dx_splat(d, d->t_u4, d->t_u, 0));
    dx_store(d, o, r);
}
static uint32_t dx_ptr(Dx *d, int storage, uint32_t type) { uint32_t r = dx_id(d); spv_op(&d->glob, 32, 3, r, (uint32_t)storage, type); return r; }
static uint32_t dx_gvar(Dx *d, uint32_t ptype, int storage) { uint32_t r = dx_id(d); spv_op(&d->glob, 59, 3, ptype, r, (uint32_t)storage); return r; }
static void dx_binding(Dx *d, uint32_t v, int b) { spv_op(&d->deco, 71, 3, v, 34u, 0u); spv_op(&d->deco, 71, 3, v, 33u, (uint32_t)b); }
static uint32_t dx_tgsm_at(Dx *d, uint32_t idx, uint32_t ofs, int c) {
    uint32_t w = dx_2(d, 128, d->t_u, dx_2(d, 132, d->t_u, idx, dx_const(d, d->t_u, d->tgsm_stride / 4)), dx_2(d, 194, d->t_u, ofs, dx_const(d, d->t_u, 2)));
    if (c) w = dx_2(d, 128, d->t_u, w, dx_const(d, d->t_u, (uint32_t)c));
    uint32_t p = dx_id(d);
    spv_op(&d->code, 65, 4, d->t_pw_u, p, d->tgsm, w);
    return p;
}

static void dx_types(Dx *d) {
    SpvBuf *g = &d->glob;
    d->t_void = dx_id(d); spv_op(g, 19, 1, d->t_void);
    d->t_bool = dx_id(d); spv_op(g, 20, 1, d->t_bool);
    d->t_u = dx_id(d); spv_op(g, 21, 3, d->t_u, 32u, 0u);
    d->t_i = dx_id(d); spv_op(g, 21, 3, d->t_i, 32u, 1u);
    d->t_f = dx_id(d); spv_op(g, 22, 2, d->t_f, 32u);
#define VEC(n, t, c) d->n = dx_id(d); spv_op(g, 23, 3, d->n, d->t, (uint32_t)c)
    VEC(t_b4, t_bool, 4); VEC(t_u2, t_u, 2); VEC(t_i2, t_i, 2); VEC(t_u3, t_u, 3); VEC(t_u4, t_u, 4);
    VEC(t_f2, t_f, 2); VEC(t_f3, t_f, 3); VEC(t_f4, t_f, 4);
#undef VEC
    d->t_img = dx_id(d); spv_op(g, 25, 8, d->t_img, d->t_f, 1u, 0u, 0u, 0u, 1u, 0u);
    d->t_smp = dx_id(d); spv_op(g, 26, 1, d->t_smp);
    d->t_si = dx_id(d); spv_op(g, 27, 2, d->t_si, d->t_img);
    d->t_pf_u4 = dx_ptr(d, 7, d->t_u4);
    // push constants: three vec4
    uint32_t arr = dx_id(d), st = dx_id(d);
    uint32_t three = dx_const(d, d->t_u, 3);
    spv_op(g, 28, 3, arr, d->t_f4, three);
    spv_op(g, 30, 2, st, arr);
    spv_op(&d->deco, 71, 3, arr, 6u, 16u);
    spv_op(&d->deco, 71, 2, st, 2u);
    spv_op(&d->deco, 72, 4, st, 0u, 35u, 0u);
    d->pc = dx_gvar(d, dx_ptr(d, 9, st), 9);
    d->t_pp_f4 = dx_ptr(d, 9, d->t_f4);
    d->t_pi_u3 = dx_ptr(d, 1, d->t_u3);
    d->in_tid = dx_gvar(d, d->t_pi_u3, 1); spv_op(&d->deco, 71, 3, d->in_tid, 11u, 28u);
    d->in_ltid = dx_gvar(d, d->t_pi_u3, 1); spv_op(&d->deco, 71, 3, d->in_ltid, 11u, 27u);
    d->in_gid = dx_gvar(d, d->t_pi_u3, 1); spv_op(&d->deco, 71, 3, d->in_gid, 11u, 26u);
}

// returns SPIR-V (malloc) or NULL; uavfmt: SPIR-V image format per output
static uint32_t *dxbc_to_spirv(const uint8_t *data, size_t size, const uint8_t *uavfmt, size_t *out_bytes) {
    const uint32_t *code = NULL;
    uint32_t words = 0, nchunk, off, len;
    if (size < 36 || memcmp(data, "DXBC", 4)) return NULL;
    memcpy(&nchunk, data + 28, 4);
    for (uint32_t i = 0; i < nchunk && 32 + 4 * (size_t)i + 4 <= size; i++) {
        memcpy(&off, data + 32 + 4 * i, 4);
        if ((size_t)off + 8 > size) return NULL;
        memcpy(&len, data + off + 4, 4);
        if ((memcmp(data + off, "SHEX", 4) && memcmp(data + off, "SHDR", 4))) continue;
        if ((size_t)off + 8 + len > size || len < 8) return NULL;
        code = (const uint32_t *)(const void *)(data + off + 8);
        words = len / 4;
    }
    if (!code || (code[0] >> 16) != 5 || code[1] > words) return NULL;
    Dx *d = calloc(1, sizeof(*d));
    if (!d) return NULL;
    d->id = 1;
    d->ext = dx_id(d);
    d->uavfmt = uavfmt;
    dx_types(d);
    uint32_t t_fn = dx_id(d), fn = dx_id(d);
    spv_op(&d->glob, 33, 2, t_fn, d->t_void);
    d->t = code + 2;
    d->end = code + code[1];
    int done = 0;
    while (d->t < d->end && !d->bad && !done) {
        const uint32_t *start = d->t;
        uint32_t op = dx_tok(d);
        int o = op & 0x7FF, n = op >> 24 & 127, sat = op >> 13 & 1, du = 0, dv = 0;
        if (o == 53) { if (d->t >= d->end) break; n = (int)*d->t; d->t = start + n; continue; }
        if (n == 0 || start + n > d->end) { d->bad = 1; break; }
        for (uint32_t e = op; e >> 31;) {
            e = dx_tok(d);
            if ((e & 63) == 1) { du = (int)(e << 19) >> 28; dv = (int)(e << 15) >> 28; }
        }
        DxOp a, b, c, e, f;
        switch (o) {
        case 106: case 95: case 89: break;                        // flags, inputs, constant buffer
        case 104: {                                               // temporary registers
            d->ntemp = (int)dx_tok(d);
            if (d->ntemp > 128) { d->bad = 1; break; }
            for (int i = 0; i < d->ntemp; i++) { d->temp[i] = dx_id(d); spv_op(&d->vars, 59, 3, d->t_pf_u4, d->temp[i], 7u); }
            break;
        }
        case 155: for (int i = 0; i < 3; i++) d->group[i] = (int)dx_tok(d); break;
        case 88:                                                  // texture
            dx_operand(d, &a);
            if ((op >> 11 & 31) != 3 || a.idx[0] >= 12) { d->bad = 1; break; }
            d->tex[a.idx[0]] = dx_gvar(d, dx_ptr(d, 0, d->t_img), 0);
            dx_binding(d, d->tex[a.idx[0]], (int)a.idx[0]);
            break;
        case 90:
            dx_operand(d, &a);
            if (a.idx[0] >= 2) { d->bad = 1; break; }
            d->smp[a.idx[0]] = dx_gvar(d, dx_ptr(d, 0, d->t_smp), 0);
            dx_binding(d, d->smp[a.idx[0]], 20 + (int)a.idx[0]);
            break;
        case 156: {                                               // output picture
            dx_operand(d, &a);
            if ((op >> 11 & 31) != 3 || a.idx[0] >= 8) { d->bad = 1; break; }
            int u = (int)a.idx[0];
            uint32_t t = dx_id(d);
            // the same image type must not be declared twice
            for (int i = 0; i < 8; i++) if (d->uavt[i] && uavfmt[i] == uavfmt[u]) t = d->uavt[i];
            if (t == d->id - 1) spv_op(&d->glob, 25, 8, t, d->t_f, 1u, 0u, 0u, 0u, 2u, (uint32_t)uavfmt[u]);
            d->uavt[u] = t;
            d->uav[u] = dx_gvar(d, dx_ptr(d, 0, t), 0);
            dx_binding(d, d->uav[u], 12 + u);
            spv_op(&d->deco, 71, 2, d->uav[u], 25u);
            break;
        }
        case 160: {                                               // shared memory of a group
            dx_operand(d, &a);
            uint32_t stride = dx_tok(d), count = dx_tok(d);
            if (d->tgsm || stride > 4096 || count > 4096) { d->bad = 1; break; }
            uint32_t arr = dx_id(d), sz = dx_const(d, d->t_u, stride / 4 * count);
            spv_op(&d->glob, 28, 3, arr, d->t_u, sz);
            d->tgsm_stride = stride;
            d->t_pw_u = dx_ptr(d, 4, d->t_u);
            d->tgsm = dx_gvar(d, dx_ptr(d, 4, arr), 4);
            break;
        }
        case 54: dx_operand(d, &a); dx_operand(d, &b);            // mov
            if (b.neg || b.abs || sat) dx_storef(d, &a, dx_srcf(d, &b), sat); else dx_store(d, &a, dx_src(d, &b));
            break;
        case 0: case 14: case 56: case 51: case 52: {             // add div mul min max
            dx_operand(d, &a); dx_operand(d, &b); dx_operand(d, &c);
            uint32_t x = dx_srcf(d, &b), y = dx_srcf(d, &c);
            dx_storef(d, &a, o == 0 ? dx_2(d, 129, d->t_f4, x, y) : o == 14 ? dx_2(d, 136, d->t_f4, x, y) : o == 56 ? dx_2(d, 133, d->t_f4, x, y) :
                      dx_x2(d, o == 51 ? 37 : 40, d->t_f4, x, y), sat);
            break;
        }
        case 50: {                                                // mad
            dx_operand(d, &a); dx_operand(d, &b); dx_operand(d, &c); dx_operand(d, &e);
            uint32_t x = dx_srcf(d, &b), y = dx_srcf(d, &c), z = dx_srcf(d, &e);
            dx_storef(d, &a, dx_2(d, 129, d->t_f4, dx_2(d, 133, d->t_f4, x, y), z), sat);
            break;
        }
        case 16: case 17: {                                       // dp3 dp4
            dx_operand(d, &a); dx_operand(d, &b); dx_operand(d, &c);
            uint32_t x = dx_srcf(d, &b), y = dx_srcf(d, &c), r;
            if (o == 16) {
                uint32_t x3 = dx_id(d), y3 = dx_id(d);
                spv_op(&d->code, 79, 7, d->t_f3, x3, x, x, 0u, 1u, 2u);
                spv_op(&d->code, 79, 7, d->t_f3, y3, y, y, 0u, 1u, 2u);
                x = x3; y = y3;
            }
            r = dx_2(d, 148, d->t_f, x, y);
            dx_storef(d, &a, dx_four(d, d->t_f4, r, r, r, r), sat);
            break;
        }
        case 25: case 47: dx_operand(d, &a); dx_operand(d, &b); dx_storef(d, &a, dx_x1(d, o == 25 ? 29 : 30, d->t_f4, dx_srcf(d, &b)), sat); break;
        case 43: dx_operand(d, &a); dx_operand(d, &b); dx_storef(d, &a, dx_1(d, 111, d->t_f4, dx_srci(d, &b)), sat); break;
        case 86: dx_operand(d, &a); dx_operand(d, &b); dx_storef(d, &a, dx_1(d, 112, d->t_f4, dx_srci(d, &b)), sat); break;
        case 30: case 1: case 41: case 85: {                      // iadd and ishl ushr
            dx_operand(d, &a); dx_operand(d, &b); dx_operand(d, &c);
            uint32_t x = dx_srci(d, &b), y = dx_srci(d, &c);
            if (o == 41 || o == 85) y = dx_2(d, 199, d->t_u4, y, dx_splat(d, d->t_u4, d->t_u, 31));
            dx_store(d, &a, dx_2(d, o == 30 ? 128 : o == 1 ? 199 : o == 41 ? 196 : 194, d->t_u4, x, y));
            break;
        }
        case 35: {                                                // imad
            dx_operand(d, &a); dx_operand(d, &b); dx_operand(d, &c); dx_operand(d, &e);
            uint32_t x = dx_srci(d, &b), y = dx_srci(d, &c), z = dx_srci(d, &e);
            dx_store(d, &a, dx_2(d, 128, d->t_u4, dx_2(d, 132, d->t_u4, x, y), z));
            break;
        }
        case 38: {                                                // imul (only the low half)
            dx_operand(d, &a); dx_operand(d, &b); dx_operand(d, &c); dx_operand(d, &e);
            if (a.type != 13) { d->bad = 1; break; }
            uint32_t x = dx_srci(d, &c), y = dx_srci(d, &e);
            dx_store(d, &b, dx_2(d, 132, d->t_u4, x, y));
            break;
        }
        case 78: {                                                // udiv (quotient, rest)
            dx_operand(d, &a); dx_operand(d, &b); dx_operand(d, &c); dx_operand(d, &e);
            uint32_t x = dx_srci(d, &c), y = dx_srci(d, &e);
            uint32_t q = a.type != 13 ? dx_2(d, 134, d->t_u4, x, y) : 0, r = b.type != 13 ? dx_2(d, 137, d->t_u4, x, y) : 0;
            if (q) dx_store(d, &a, q);
            if (r) dx_store(d, &b, r);
            break;
        }
        case 32: case 39: case 29: {                              // ieq ine ge
            dx_operand(d, &a); dx_operand(d, &b); dx_operand(d, &c);
            uint32_t x = o == 29 ? dx_srcf(d, &b) : dx_srci(d, &b), y = o == 29 ? dx_srcf(d, &c) : dx_srci(d, &c);
            dx_storeb(d, &a, dx_2(d, o == 32 ? 170 : o == 39 ? 171 : 190, d->t_b4, x, y));
            break;
        }
        case 55: {                                                // movc
            dx_operand(d, &a); dx_operand(d, &b); dx_operand(d, &c); dx_operand(d, &e);
            uint32_t k = dx_2(d, 171, d->t_b4, dx_src(d, &b), dx_splat(d, d->t_u4, d->t_u, 0));
            uint32_t x = dx_srcf(d, &c), y = dx_srcf(d, &e), r = dx_id(d);
            spv_op(&d->code, 169, 5, d->t_f4, r, k, x, y);
            dx_storef(d, &a, r, sat);
            break;
        }
        case 31: {                                                // if
            dx_operand(d, &a);
            if (d->nif == 16) { d->bad = 1; break; }
            uint32_t k = dx_2(d, op >> 18 & 1 ? 171 : 170, d->t_bool, dx_part(d, d->t_u, dx_src(d, &a), 0), dx_const(d, d->t_u, 0));
            uint32_t then = dx_id(d);
            d->if_else[d->nif] = dx_id(d); d->if_merge[d->nif] = dx_id(d);
            spv_op(&d->code, 247, 2, d->if_merge[d->nif], 0u);
            spv_op(&d->code, 250, 3, k, then, d->if_else[d->nif]);
            spv_op(&d->code, 248, 1, then);
            d->nif++;
            break;
        }
        case 18:                                                  // else
            if (!d->nif || !d->if_else[d->nif - 1]) { d->bad = 1; break; }
            spv_op(&d->code, 249, 1, d->if_merge[d->nif - 1]);
            spv_op(&d->code, 248, 1, d->if_else[d->nif - 1]);
            d->if_else[d->nif - 1] = 0;
            break;
        case 21:                                                  // endif
            if (!d->nif) { d->bad = 1; break; }
            d->nif--;
            spv_op(&d->code, 249, 1, d->if_merge[d->nif]);
            if (d->if_else[d->nif]) { spv_op(&d->code, 248, 1, d->if_else[d->nif]); spv_op(&d->code, 249, 1, d->if_merge[d->nif]); }
            spv_op(&d->code, 248, 1, d->if_merge[d->nif]);
            break;
        case 61: {                                                // resinfo
            dx_operand(d, &a); dx_operand(d, &b); dx_operand(d, &c);
            if (c.type != 7 || c.idx[0] >= 12 || !d->tex[c.idx[0]]) { d->bad = 1; break; }
            uint32_t lod = dx_part(d, d->t_u, dx_srci(d, &b), 0);
            uint32_t sz = dx_2(d, 103, d->t_u2, dx_load(d, d->t_img, d->tex[c.idx[0]]), lod), r;
            uint32_t w = dx_part(d, d->t_u, sz, 0), h = dx_part(d, d->t_u, sz, 1), zero = dx_const(d, d->t_u, 0), one = dx_const(d, d->t_u, 1);
            r = dx_four(d, d->t_u4, w, h, zero, one);
            r = dx_shuf4(d, d->t_u4, r, r, c.swz);
            if ((op >> 11 & 3) == 2) dx_store(d, &a, r);
            else if ((op >> 11 & 3) == 0) dx_storef(d, &a, dx_1(d, 112, d->t_f4, r), 0);
            else d->bad = 1;
            break;
        }
        case 72: {                                                // sample_l
            dx_operand(d, &a); dx_operand(d, &b); dx_operand(d, &c); dx_operand(d, &e); dx_operand(d, &f);
            if (c.type != 7 || c.idx[0] >= 12 || !d->tex[c.idx[0]] || e.type != 6 || e.idx[0] >= 2 || !d->smp[e.idx[0]]) { d->bad = 1; break; }
            uint32_t uv = dx_lo2(d, d->t_f2, dx_srcf(d, &b)), lod = dx_part(d, d->t_f, dx_srcf(d, &f), 0);
            uint32_t im = dx_load(d, d->t_img, d->tex[c.idx[0]]), sm = dx_load(d, d->t_smp, d->smp[e.idx[0]]);
            uint32_t si = dx_2(d, 86, d->t_si, im, sm), r = dx_id(d);
            if (du || dv) {
                uint32_t ex = dx_const(d, d->t_i, (uint32_t)du), ey = dx_const(d, d->t_i, (uint32_t)dv), k = 0;
                for (int i = 0; i < d->ncc; i++) if (d->cc[i].type == d->t_i2 && d->cc[i].a[0] == ex && d->cc[i].a[1] == ey) k = d->cc[i].id;
                if (!k) {
                    k = dx_id(d);
                    spv_op(&d->glob, 44, 4, d->t_i2, k, ex, ey);
                    if (d->ncc == DX_MAXC) { d->bad = 1; break; }
                    d->cc[d->ncc].a[0] = ex; d->cc[d->ncc].a[1] = ey; d->cc[d->ncc].type = d->t_i2; d->cc[d->ncc++].id = k;
                }
                spv_op(&d->code, 88, 7, d->t_f4, r, si, uv, 2u | 8u, lod, k);
            } else spv_op(&d->code, 88, 6, d->t_f4, r, si, uv, 2u, lod);
            dx_storef(d, &a, dx_shuf4(d, d->t_f4, r, r, c.swz), sat);
            break;
        }
        case 164: {                                               // store to a picture
            dx_operand(d, &a); dx_operand(d, &b); dx_operand(d, &c);
            if (a.type != 30 || a.idx[0] >= 8 || !d->uav[a.idx[0]]) { d->bad = 1; break; }
            uint32_t at = dx_lo2(d, d->t_u2, dx_srci(d, &b)), v = dx_srcf(d, &c), im = dx_load(d, d->uavt[a.idx[0]], d->uav[a.idx[0]]);
            spv_op(&d->code, 99, 3, im, at, v);
            break;
        }
        case 167: {                                               // read shared memory
            dx_operand(d, &a); dx_operand(d, &b); dx_operand(d, &c); dx_operand(d, &e);
            if (e.type != 31 || !d->tgsm) { d->bad = 1; break; }
            uint32_t idx = dx_part(d, d->t_u, dx_srci(d, &b), 0), ofs = dx_part(d, d->t_u, dx_srci(d, &c), 0), v[4], zero = dx_const(d, d->t_u, 0);
            for (int i = 0; i < 4; i++) v[i] = a.mask >> i & 1 ? dx_load(d, d->t_u, dx_tgsm_at(d, idx, ofs, e.swz[i])) : zero;
            dx_store(d, &a, dx_four(d, d->t_u4, v[0], v[1], v[2], v[3]));
            break;
        }
        case 168: {                                               // write shared memory
            dx_operand(d, &a); dx_operand(d, &b); dx_operand(d, &c); dx_operand(d, &e);
            if (a.type != 31 || !d->tgsm) { d->bad = 1; break; }
            uint32_t idx = dx_part(d, d->t_u, dx_srci(d, &b), 0), ofs = dx_part(d, d->t_u, dx_srci(d, &c), 0), v = e.neg || e.abs ? dx_bits(d, d->t_u4, dx_srcf(d, &e)) : dx_src(d, &e);
            for (int i = 0; i < 4; i++) if (a.mask >> i & 1) spv_op(&d->code, 62, 2, dx_tgsm_at(d, idx, ofs, i), dx_part(d, d->t_u, v, i));
            break;
        }
        case 190: spv_op(&d->code, 224, 3, dx_const(d, d->t_u, 2), dx_const(d, d->t_u, 2), dx_const(d, d->t_u, 0x108)); break;
        case 62: if (d->nif) d->bad = 1; done = 1; break;
        default: d->bad = 1; break;
        }
        d->t = start + n;
    }
    uint32_t *res = NULL;
    if (!d->bad && done && d->group[0]) {
        SpvBuf s = { 0 };
        uint32_t iface[3] = { d->in_tid, d->in_ltid, d->in_gid };
        spv_w(&s, 0x07230203); spv_w(&s, 0x00010000); spv_w(&s, 0); spv_w(&s, d->id); spv_w(&s, 0);
        spv_op(&s, 17, 1, 1u);
        spv_op(&s, 17, 1, 50u);
        spv_op(&s, 11, 5, d->ext, 0x4C534C47u, 0x6474732Eu, 0x3035342Eu, 0u);  // "GLSL.std.450"
        spv_op(&s, 14, 2, 0u, 1u);
        spv_op(&s, 15, 7, 5u, fn, 0x6E69616Du, 0u, iface[0], iface[1], iface[2]);
        spv_op(&s, 16, 5, fn, 17u, (uint32_t)d->group[0], (uint32_t)d->group[1], (uint32_t)d->group[2]);
        SpvBuf *parts[2] = { &d->deco, &d->glob };
        for (int p = 0; p < 2; p++) for (size_t i = 0; i < parts[p]->n; i++) spv_w(&s, parts[p]->w[i]);
        spv_op(&s, 54, 4, d->t_void, fn, 0u, t_fn);
        spv_op(&s, 248, 1, d->id);
        s.w[3] = d->id + 1;
        for (size_t i = 0; i < d->vars.n; i++) spv_w(&s, d->vars.w[i]);
        for (size_t i = 0; i < d->code.n; i++) spv_w(&s, d->code.w[i]);
        spv_op(&s, 253, 0);
        spv_op(&s, 56, 0);
        res = s.w;
        *out_bytes = s.n * 4;
    }
    free(d->deco.w); free(d->glob.w); free(d->vars.w); free(d->code.w);
    free(d);
    return res;
}
