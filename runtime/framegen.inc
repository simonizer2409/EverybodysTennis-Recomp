// Generated pictures between two game pictures (30 -> 60 per second), included by render_gpu.inc.
// Uses the compute shaders in the user's own copy of Lossless.dll (Lossless Scaling, sold on Steam). The file is
// only read as data: none of its code runs, and nothing from it is part of this project. Optional, off by default.
// Steps per game picture: brightness pyramid (255), features (267-270), then motion search from coarse to
// fine (275-279 differences over time, 257/259-262 motion, 257/263-266 and 258/271-274 refinement), picture (256).

#include <stdio.h>
#include <stdlib.h>
typedef struct { ID3D11Texture2D *t; ID3D11ShaderResourceView *s; ID3D11UnorderedAccessView *u; ID3D11RenderTargetView *r; int w, h; } FgIm;
typedef struct { int off[2]; uint32_t first, first_s, color, hdr; float inv, ts, ui[4]; } FgCB;

int g_fg_flip, g_fg_pending;     // a new game picture arrived / the real picture has yet to be shown
static int g_fg_state;           // 0 not tried, 1 ready, -1 failed
static HMODULE g_fg_dll;
static ID3D11ComputeShader *g_fg_cs[280];
static ID3D11Buffer *g_fg_cb;
static ID3D11SamplerState *g_fg_smp[2];
static FgIm fg_in[3], fg_out, fg_black, fg_mip[7], fg_a1[7][2], fg_a2[7][2], fg_a3[7][4], fg_A[7][3][4], fg_b1[2], fg_b2[2], fg_B[6];
static FgIm fg_t1[7][4], fg_t2[7][4], fg_G[7], fg_D1[3], fg_D2[3];
static ID3D11Texture2D *g_fg_stage;
static int g_fg_w, g_fg_h, g_fg_fc, g_fg_newfc, g_fg_wait, g_fg_have, g_fg_show_gen;
static float g_fg_inv, g_fg_ts = 0.5f;
int g_fg_active, g_fg_shown;     // pictures are being generated; pictures shown so far
double g_fg_hz = 60;
static int g_fg_n, g_fg_next;    // pictures per game picture; the next one to show (n = the game's own)
static double g_fg_t0, g_fg_period = 33.37, g_fg_last_flip;  // ms
static int g_fg_gen, g_fg_cuts;  // statistics

static void fg_free(FgIm *i) { REL(i->s); REL(i->u); REL(i->r); REL(i->t); memset(i, 0, sizeof(*i)); }
static int fg_mk(FgIm *i, int w, int h, DXGI_FORMAT f) {
    fg_free(i);
    if (w < 1) w = 1;
    if (h < 1) h = 1;
    D3D11_TEXTURE2D_DESC t = { 0 };
    t.Width = (UINT)w; t.Height = (UINT)h; t.MipLevels = t.ArraySize = 1; t.Format = f; t.SampleDesc.Count = 1;
    t.Usage = D3D11_USAGE_DEFAULT; t.BindFlags = D3D11_BIND_SHADER_RESOURCE | D3D11_BIND_UNORDERED_ACCESS;
    if (f == DXGI_FORMAT_R16G16B16A16_UNORM) t.BindFlags |= D3D11_BIND_RENDER_TARGET;
    if (FAILED(ID3D11Device_CreateTexture2D(gd, &t, NULL, &i->t)) ||
        FAILED(ID3D11Device_CreateShaderResourceView(gd, (ID3D11Resource *)i->t, NULL, &i->s)) ||
        FAILED(ID3D11Device_CreateUnorderedAccessView(gd, (ID3D11Resource *)i->t, NULL, &i->u))) return 0;
    if (f == DXGI_FORMAT_R16G16B16A16_UNORM && FAILED(ID3D11Device_CreateRenderTargetView(gd, (ID3D11Resource *)i->t, NULL, &i->r))) return 0;
    float z[4] = { 0, 0, 0, 0 };
    ID3D11DeviceContext_ClearUnorderedAccessViewFloat(gx, i->u, z);
    i->w = w; i->h = h;
    return 1;
}

// the DLL: chosen in the menu, next to the program, or in the usual Steam folder
int fg_dll_path(char *out, int n) {
    if (g_cfg.fg_dll[0] && GetFileAttributesA(g_cfg.fg_dll) != INVALID_FILE_ATTRIBUTES) { snprintf(out, n, "%s", g_cfg.fg_dll); return 1; }
    snprintf(out, n, "%s\\Lossless.dll", io_root());
    if (GetFileAttributesA(out) != INVALID_FILE_ATTRIBUTES) return 1;
    snprintf(out, n, "C:\\Program Files (x86)\\Steam\\steamapps\\common\\Lossless Scaling\\Lossless.dll");
    return GetFileAttributesA(out) != INVALID_FILE_ATTRIBUTES;
}
int fg_failed(void) { return g_fg_state < 0; }
static void fg_drop_shaders(void) { for (int i = 0; i < 280; i++) REL(g_fg_cs[i]); if (g_fg_dll) FreeLibrary(g_fg_dll); g_fg_dll = NULL; }
void fg_retry(void) { fg_drop_shaders(); g_fg_state = 0; }

static int fg_load(void) {
    if (g_fg_state) return g_fg_state > 0;
    char path[MAX_PATH];
    g_fg_state = -1;
    if (ID3D11Device_GetFeatureLevel(gd) < D3D_FEATURE_LEVEL_11_0) { log_msg("framegen: needs Direct3D feature level 11"); return 0; }
    if (!fg_dll_path(path, sizeof(path))) { log_msg("framegen: Lossless.dll not found"); return 0; }
    g_fg_dll = LoadLibraryExA(path, NULL, LOAD_LIBRARY_AS_DATAFILE | LOAD_LIBRARY_AS_IMAGE_RESOURCE);
    for (int id = 255; g_fg_dll && id <= 279; id++) {
        HRSRC r = FindResourceA(g_fg_dll, MAKEINTRESOURCEA(id), (LPCSTR)RT_RCDATA);
        HGLOBAL g = r ? LoadResource(g_fg_dll, r) : NULL;
        if (!g || FAILED(ID3D11Device_CreateComputeShader(gd, LockResource(g), SizeofResource(g_fg_dll, r), NULL, &g_fg_cs[id]))) {
            log_msg("framegen: this version of Lossless.dll does not fit (part %d)", id);
            fg_drop_shaders();
            return 0;
        }
    }
    if (!g_fg_dll) { log_msg("framegen: Lossless.dll cannot be read"); return 0; }
    D3D11_BUFFER_DESC bd = { 0 };
    bd.ByteWidth = sizeof(FgCB); bd.BindFlags = D3D11_BIND_CONSTANT_BUFFER;
    if (!g_fg_cb) ID3D11Device_CreateBuffer(gd, &bd, NULL, &g_fg_cb);
    for (int i = 0; i < 2 && !g_fg_smp[i]; i++) {
        D3D11_SAMPLER_DESC s = { 0 };
        s.Filter = D3D11_FILTER_MIN_MAG_MIP_LINEAR;
        s.AddressU = s.AddressV = s.AddressW = i ? D3D11_TEXTURE_ADDRESS_CLAMP : D3D11_TEXTURE_ADDRESS_BORDER;
        s.ComparisonFunc = D3D11_COMPARISON_NEVER; s.MaxAnisotropy = 1; s.MaxLOD = D3D11_FLOAT32_MAX;
        ID3D11Device_CreateSamplerState(gd, &s, &g_fg_smp[i]);
    }
    log_msg("framegen: ready (%s)", path);
    g_fg_state = 1;
    return 1;
}

static int fg_size(int W, int H) {
    if (g_fg_w == W && g_fg_h == H) return 1;
    const DXGI_FORMAT R8 = DXGI_FORMAT_R8_UNORM, C8 = DXGI_FORMAT_R8G8B8A8_UNORM, F16 = DXGI_FORMAT_R16G16B16A16_FLOAT;
    float fl = W > 960 ? 960.f / W : 1.f;  // the motion search works on at most 960 pixels width
    const DXGI_FORMAT P = g_hdr_chain ? DXGI_FORMAT_R16G16B16A16_UNORM : C8;  // HDR: light above white squeezed into 0..1 (ps_enc)
    int ok = fg_mk(&fg_in[0], W, H, P) && fg_mk(&fg_in[1], W, H, P) && fg_mk(&fg_in[2], W, H, P) && fg_mk(&fg_out, W, H, P) && fg_mk(&fg_black, 1, 1, C8);
    for (int i = 0; i < 7 && ok; i++) {
        ok = fg_mk(&fg_mip[i], (int)(W * fl) >> i, (int)(H * fl) >> i, R8);
        int hw = (fg_mip[i].w + 1) / 2, hh = (fg_mip[i].h + 1) / 2, qw = (hw + 1) / 2, qh = (hh + 1) / 2;
        for (int k = 0; k < 2 && ok; k++) ok = fg_mk(&fg_a1[i][k], hw, hh, C8) && fg_mk(&fg_a2[i][k], hw, hh, C8);
        for (int k = 0; k < 4 && ok; k++) {
            ok = fg_mk(&fg_a3[i][k], qw, qh, C8) && fg_mk(&fg_t1[i][k], qw, qh, C8) && fg_mk(&fg_t2[i][k], qw, qh, C8);
            for (int f = 0; f < 3 && ok; f++) ok = fg_mk(&fg_A[i][f][k], qw, qh, C8);
        }
        ok = ok && fg_mk(&fg_G[i], qw, qh, F16);
        if (i < 3) ok = ok && fg_mk(&fg_D1[i], qw, qh, F16) && fg_mk(&fg_D2[i], qw, qh, F16);
    }
    int qw = fg_A[0][0][0].w, qh = fg_A[0][0][0].h;
    for (int k = 0; k < 2 && ok; k++) ok = fg_mk(&fg_b1[k], qw, qh, C8) && fg_mk(&fg_b2[k], qw, qh, C8);
    for (int k = 0; k < 6 && ok; k++) ok = fg_mk(&fg_B[k], qw >> k, qh >> k, R8);
    REL(g_fg_stage);
    D3D11_TEXTURE2D_DESC q = { 0 };
    q.Width = (UINT)fg_mip[5].w; q.Height = (UINT)fg_mip[5].h; q.MipLevels = q.ArraySize = 1; q.Format = R8; q.SampleDesc.Count = 1;
    q.Usage = D3D11_USAGE_STAGING; q.CPUAccessFlags = D3D11_CPU_ACCESS_READ;
    ok = ok && SUCCEEDED(ID3D11Device_CreateTexture2D(gd, &q, NULL, &g_fg_stage));
    g_fg_w = W; g_fg_h = H; g_fg_inv = 1.f / fl; g_fg_have = 0; g_fg_wait = 0; g_fg_next = 2; g_fg_n = 1;
    if (!ok) { log_msg("framegen: not enough video memory"); g_fg_state = -1; }
    return ok;
}

static void fg_run(int id, FgIm **l, int ni, int no, int tg, int first, int first_s) {
    ID3D11ShaderResourceView *s[16] = { 0 };
    ID3D11UnorderedAccessView *u[8] = { 0 };
    for (int i = 0; i < ni; i++) s[i] = l[i]->s;
    for (int i = 0; i < no; i++) u[i] = l[ni + i]->u;
    FgCB c = { { 0, 0 }, (uint32_t)first, (uint32_t)first_s, 0, 0, g_fg_inv, g_fg_ts, { 0.5f, 0, 0, 0 } };
    ID3D11DeviceContext_UpdateSubresource(gx, (ID3D11Resource *)g_fg_cb, 0, NULL, &c, 0, 0);
    ID3D11DeviceContext_CSSetShader(gx, g_fg_cs[id], NULL, 0);
    ID3D11DeviceContext_CSSetUnorderedAccessViews(gx, 0, 8, u, NULL);
    ID3D11DeviceContext_CSSetShaderResources(gx, 0, 16, s);
    ID3D11DeviceContext_Dispatch(gx, (UINT)((l[ni]->w + tg - 1) / tg), (UINT)((l[ni]->h + tg - 1) / tg), 1);
    memset(s, 0, sizeof(s));
    memset(u, 0, sizeof(u));
    ID3D11DeviceContext_CSSetUnorderedAccessViews(gx, 0, 8, u, NULL);
    ID3D11DeviceContext_CSSetShaderResources(gx, 0, 16, s);
}
#define FGR(id, NI, NO, tg, fi, fis, ...) do { FgIm *l_[] = { __VA_ARGS__ }; fg_run(id, l_, NI, NO, tg, fi, fis); } while (0)
#define IM2(a) &(a)[0], &(a)[1]
#define IM4(a) &(a)[0], &(a)[1], &(a)[2], &(a)[3]

// mean brightness change since the last picture (0..255): camera cuts are far above any movement
// wait 0: returns -1 while the graphics card is not done yet
static double fg_change(int wait) {
    static uint8_t prev[4096];
    int w = fg_mip[5].w, h = fg_mip[5].h;
    double d = 0;
    D3D11_MAPPED_SUBRESOURCE ms;
    if (w * h > (int)sizeof(prev)) return 0;
    HRESULT hr = ID3D11DeviceContext_Map(gx, (ID3D11Resource *)g_fg_stage, 0, D3D11_MAP_READ, wait ? 0 : D3D11_MAP_FLAG_DO_NOT_WAIT, &ms);
    if (hr == DXGI_ERROR_WAS_STILL_DRAWING) return -1;
    if (FAILED(hr)) return 0;
    for (int y = 0; y < h; y++)
        for (int x = 0; x < w; x++) {
            uint8_t n = ((const uint8_t *)ms.pData)[(size_t)y * ms.RowPitch + x];
            d += abs(n - prev[y * w + x]);
            prev[y * w + x] = n;
        }
    ID3D11DeviceContext_Unmap(gx, (ID3D11Resource *)g_fg_stage, 0);
    return d / (w * h);
}

static double fg_now(void) {
    static LARGE_INTEGER f;
    LARGE_INTEGER n;
    if (!f.QuadPart) QueryPerformanceFrequency(&f);
    QueryPerformanceCounter(&n);
    return n.QuadPart * 1000.0 / f.QuadPart;
}
// how many pictures to show per game picture: the chosen factor, within the limit and (with vsync) what the screen can show
static int fg_count(void) {
    static const int lim[4] = { 60, 120, 240, 100000 };
    int n = 1 << g_cfg.framegen, m = lim[g_cfg.fg_limit & 3] / 30;
    if (g_cfg.vsync && (g_fg_hz + 2) / 30 < m) m = (int)((g_fg_hz + 2) / 30);
    if (n > m) n = m;
    return n < 1 ? 1 : n;
}
static int fg_time(void) { return g_fg_next <= g_fg_n && fg_now() >= g_fg_t0 + (g_fg_next - 1) * g_fg_period / g_fg_n; }
int fg_due(void) {
    static double asked;
    if (!g_fg_active) return 0;
    if (g_fg_wait && fg_now() - asked > 0.3) { asked = fg_now(); return 1; }
    return fg_time();
}

// takes a new game picture: copies it and starts the preparation, without waiting for the graphics card. The
// pictures of the previous pair stay usable meanwhile (three inputs, three sets of features).
static int fg_submit(ID3D11ShaderResourceView *src, int n) {
    if (!fg_load() || !fg_size(480 * n, 272 * n)) return 0;
    int fc = g_fg_newfc = g_fg_fc + 1, cur = fc % 3, f = fc % 3;
    ID3D11Resource *res = NULL;
    ID3D11ShaderResourceView *none = NULL;
    ID3D11DeviceContext_PSSetShaderResources(gx, 0, 1, &none);
    ID3D11DeviceContext_OMSetRenderTargets(gx, 0, NULL, NULL);
    if (g_hdr_chain) {
        quad_draw(fg_in[cur].r, 480 * n, 272 * n, g_ps_enc, src, 0, g_bs_opaque, -1, 1, 1, -1, 0, 0, 1, 1, 1, 0);
        ID3D11DeviceContext_PSSetShaderResources(gx, 0, 1, &none);
        ID3D11DeviceContext_OMSetRenderTargets(gx, 0, NULL, NULL);
    } else {
        ID3D11ShaderResourceView_GetResource(src, &res);
        D3D11_BOX box = { 0, 0, 0, (UINT)(480 * n), (UINT)(272 * n), 1 };
        ID3D11DeviceContext_CopySubresourceRegion(gx, (ID3D11Resource *)fg_in[cur].t, 0, 0, 0, 0, res, 0, &box);
        REL(res);
    }
    ID3D11DeviceContext_CSSetConstantBuffers(gx, 0, 1, &g_fg_cb);
    ID3D11DeviceContext_CSSetSamplers(gx, 0, 2, g_fg_smp);
    FGR(255, 1, 7, 32, 0, 0, &fg_in[cur], &fg_mip[0], &fg_mip[1], &fg_mip[2], &fg_mip[3], &fg_mip[4], &fg_mip[5], &fg_mip[6]);
    ID3D11DeviceContext_CopyResource(gx, (ID3D11Resource *)g_fg_stage, (ID3D11Resource *)fg_mip[5].t);
    for (int i = 6; i >= 0; i--) {
        FGR(267, 1, 2, 8, 0, 0, &fg_mip[i], IM2(fg_a1[i]));
        FGR(268, 2, 2, 8, 0, 0, IM2(fg_a1[i]), IM2(fg_a2[i]));
        FGR(269, 2, 4, 8, 0, 0, IM2(fg_a2[i]), IM4(fg_a3[i]));
        FGR(270, 4, 4, 8, 0, 0, IM4(fg_a3[i]), IM4(fg_A[i][f]));
    }
    ID3D11DeviceContext_Flush(gx);
    g_fg_wait = 1;
    return 1;
}

// the prepared picture becomes the current one as soon as the graphics card is done
static void fg_promote(int wait) {
    if (!g_fg_wait) return;
    double ch = fg_change(wait);
    if (ch < 0) return;
    g_fg_wait = 0;
    g_fg_fc = g_fg_newfc;
    g_fg_t0 = fg_now();
    g_fg_next = 1;
    g_fg_n = fg_count();
    if (ch > 18.0) { g_fg_have = 1; g_fg_cuts++; }  // camera cut: start again with this picture
    else g_fg_have++;
    if (g_fg_have < 3) { g_fg_n = 1; return; }      // only the game's own picture
    int fc = g_fg_fc, f = fc % 3, p1 = (fc + 2) % 3, p2 = (fc + 1) % 3;
    ID3D11ShaderResourceView *none = NULL;
    ID3D11DeviceContext_PSSetShaderResources(gx, 0, 1, &none);
    ID3D11DeviceContext_CSSetConstantBuffers(gx, 0, 1, &g_fg_cb);
    ID3D11DeviceContext_CSSetSamplers(gx, 0, 2, g_fg_smp);
    FGR(275, 12, 2, 8, 0, 0, IM4(fg_A[0][p2]), IM4(fg_A[0][p1]), IM4(fg_A[0][f]), IM2(fg_b1));
    FGR(276, 2, 2, 8, 0, 0, IM2(fg_b1), IM2(fg_b2));
    FGR(277, 2, 2, 8, 0, 0, IM2(fg_b2), IM2(fg_b1));
    FGR(278, 2, 2, 8, 0, 0, IM2(fg_b1), IM2(fg_b2));
    FGR(279, 2, 6, 32, 0, 0, IM2(fg_b2), &fg_B[0], &fg_B[1], &fg_B[2], &fg_B[3], &fg_B[4], &fg_B[5]);
}

// fg_out = the picture at time ts (0..1) between the last two game pictures
static void fg_generate(float ts) {
    int fc = g_fg_fc, cur = fc % 3, f = fc % 3, p1 = (fc + 2) % 3;
    ID3D11ShaderResourceView *none = NULL;
    ID3D11DeviceContext_PSSetShaderResources(gx, 0, 1, &none);
    ID3D11DeviceContext_CSSetConstantBuffers(gx, 0, 1, &g_fg_cb);
    ID3D11DeviceContext_CSSetSamplers(gx, 0, 2, g_fg_smp);
    g_fg_ts = ts;
    for (int i = 0; i < 7; i++) {
        int lv = 6 - i;
        FgIm *p = fg_A[lv][p1], *c = fg_A[lv][f], *t1 = fg_t1[lv], *t2 = fg_t2[lv], *G = &fg_G[lv];
        FgIm *prev = i ? &fg_G[lv + 1] : &fg_black, *bt = &fg_B[lv < 5 ? lv : 5];
        FGR(257, 9, 3, 8, !i, 0, IM4(p), IM4(c), prev, &t1[0], &t1[1], &t1[2]);
        FGR(259, 3, 4, 8, 0, 0, &t1[0], &t1[1], &t1[2], IM4(t2));
        FGR(260, 4, 4, 8, 0, 0, IM4(t2), IM4(t1));
        FGR(261, 4, 4, 8, 0, 0, IM4(t1), IM4(t2));
        FGR(262, 6, 1, 8, !i, 0, IM4(t2), prev, bt, G);
        if (lv > 2) continue;
        FgIm *o1 = lv < 2 ? prev : &fg_black, *o2 = lv < 2 ? &fg_D1[lv + 1] : &fg_black, *o3 = lv < 2 ? &fg_D2[lv + 1] : &fg_black;
        int fs = lv == 2;
        FGR(257, 9, 3, 8, 0, fs, IM4(p), IM4(c), o1, &t1[0], &t1[1], &t1[2]);
        FGR(263, 3, 4, 8, 0, 0, &t1[0], &t1[1], &t1[2], IM4(t2));
        FGR(264, 4, 4, 8, 0, 0, IM4(t2), IM4(t1));
        FGR(265, 4, 4, 8, 0, 0, IM4(t1), IM4(t2));
        FGR(266, 6, 1, 8, 0, fs, IM4(t2), o1, &fg_B[lv], &fg_D1[lv]);
        FGR(258, 10, 2, 8, 0, fs, IM4(p), IM4(c), o1, o2, IM2(t2));
        FGR(271, 2, 2, 8, 0, 0, IM2(t2), IM2(t1));
        FGR(272, 2, 2, 8, 0, 0, IM2(t1), IM2(t2));
        FGR(273, 2, 2, 8, 0, 0, IM2(t2), IM2(t1));
        FGR(274, 3, 1, 8, 0, fs, IM2(t1), o3, &fg_D2[lv]);
    }
    FGR(256, 5, 1, 16, 0, 0, &fg_in[p1], &fg_in[cur], &fg_G[0], &fg_D1[0], &fg_D2[0], &fg_out);
    g_fg_gen++;
}
