// Direct3D 11 backend for the GE renderer (included at the end of render.c, shares its statics).
//
// Vertex work (decode, transform, lighting, clipping) stays on the CPU in render.c; the queued
// screen-space primitives are drawn by the GPU here. Every PSP colour buffer the game draws into gets
// a GPU render target of 512N x 512N pixels (N = internal resolution), every depth buffer a matching
// depth texture.
//
// VRAM stays the CPU's view. g_mirror holds the VRAM bytes as last synchronised with the GPU:
//   - before the GPU uses a target, rows whose VRAM differs from g_mirror (written by the CPU, e.g.
//     videos or block transfers) are uploaded into the target;
//   - the GPU picture is only written back to VRAM when something on the CPU side needs it (a block
//     transfer from a target, a palette texture read from a target).
// Textures that point into a target are sampled straight from the GPU copy (render-to-texture).

#define COBJMACROS
#include <d3d11.h>
#include <d3dcompiler.h>
#include <dxgi1_6.h>

int g_gpu;                      // 1 when the D3D11 backend draws
static int g_gpu_res = 1, g_gpu_res_req = 1;
static ID3D11Device *gd;
static ID3D11DeviceContext *gx;
static IDXGISwapChain *gsw;
static ID3D11RenderTargetView *g_bb_rtv;
static int g_bb_w, g_bb_h;
static ID3D11VertexShader *g_vs_main, *g_vs_quad;
static ID3D11PixelShader *g_ps_main, *g_ps_quad, *g_ps_down, *g_ps_up, *g_ps_fxaa, *g_ps_bright, *g_ps_blur, *g_ps_up2, *g_ps_enc;
static ID3D11Texture2D *g_fx_tex;
static ID3D11RenderTargetView *g_fx_rtv;
static ID3D11ShaderResourceView *g_fx_srv;
static int g_fx_dim;
static ID3D11InputLayout *g_il_main, *g_il_quad;
static ID3D11Buffer *g_vb, *g_vb_quad, *g_cb, *g_cb_quad;
static ID3D11RasterizerState *g_rs_scissor, *g_rs_plain;
static ID3D11SamplerState *g_smp[8];  // bit0 linear, bit1 clamp u, bit2 clamp v
static ID3D11BlendState *g_bs_opaque, *g_bs_alpha;
static ID3D11DepthStencilState *g_ds_off;
static uint64_t g_gpu_frame, g_flush_id;

#define REL(p) do { if (p) { ((IUnknown *)(p))->lpVtbl->Release((IUnknown *)(p)); (p) = NULL; } } while (0)

typedef struct { float x, y, z, iw, u, v, r, g, b, a, fog; } GV;  // main vertex, 44 bytes
typedef struct { float x, y, u, v; } QV;                          // quad vertex
#define GV_MAX (MAX_CMDS * 6)

typedef struct {
    float envc[4], fogc[4], fixa[4], texs[4], texr[4];
    int f0[4], f1[4], f2[4];
    float vp[4];
} MainCB;

// ---------------------------------------------------------------- shaders

static const char g_hlsl_main[] =
    "cbuffer CB : register(b0) { float4 envc; float4 fogc; float4 fixa; float4 texs; float4 texr; int4 f0; int4 f1; int4 f2; float4 vp; };\n"
    "Texture2D tx : register(t0); SamplerState sm : register(s0);\n"
    "struct VI { float4 p : POSITION; float2 uv : TEXCOORD0; float4 c : COLOR0; float fog : TEXCOORD1; };\n"
    "struct VO { float4 p : SV_Position; float2 uv : TEXCOORD0; float4 c : COLOR0; float fog : TEXCOORD1; };\n"
    "VO vs_main(VI i) { VO o; float W = 1.0 / max(i.p.w, 1e-30);\n"
    "  o.p = float4((i.p.x * vp.x - 1.0) * W, (1.0 - i.p.y * vp.y) * W, i.p.z * W, W);\n"
    "  o.uv = i.uv; o.c = i.c; o.fog = i.fog; return o; }\n"
    "bool cmpf(int f, int a, int b) { if (f == 0) return false; if (f == 1) return true; if (f == 2) return a == b;\n"
    "  if (f == 3) return a != b; if (f == 4) return a < b; if (f == 5) return a <= b; if (f == 6) return a > b; return a >= b; }\n"
    "float cw(float x) { x = abs(x); return x < 1.0 ? (1.5 * x - 2.5) * x * x + 1.0 : x < 2.0 ? ((-0.5 * x + 2.5) * x - 4.0) * x + 2.0 : 0.0; }\n"
    "float4 sharp(float2 uv) {  // text: bicubic, then steeper edges the larger a texel is on the screen\n"
    "  float2 p = uv - 0.5; float2 b = floor(p); float2 f = p - b; float4 s = float4(0, 0, 0, 0); float4 mx = s; int2 sz; tx.GetDimensions(sz.x, sz.y);\n"
    "  [unroll] for (int j = -1; j <= 2; j++) [unroll] for (int k = -1; k <= 2; k++) {\n"
    "    float4 q = tx.Load(int3(clamp(int2(b) + int2(k, j), int2(0, 0), sz - 1), 0)); mx = max(mx, q);\n"
    "    s += q * cw(k - f.x) * cw(j - f.y); }\n"
    "  s = saturate(s); float2 d = fwidth(uv); float n = clamp(0.7 / max(max(d.x, d.y), 0.01), 1.0, 3.0);\n"
    "  float top = max(mx.a, 0.01); s.a = saturate((s.a / top - 0.58) * n + 0.58) * top; return s; }\n"
    "float3 lim(float3 x) { return (f2.w & 2) != 0 ? max(x, 0.0) : saturate(x); }\n"
    "struct PO { float4 c0 : SV_Target0; float4 c1 : SV_Target1; };\n"
    "PO ps_main(VO i) { PO o; float4 c = saturate(i.c); o.c1 = float4(0, 0, 0, 0);\n"
    "  if (f1.w != 0) { o.c0 = c; return o; }\n"
    "  if (f0.x != 0) {\n"
    "    float2 uv = i.uv;\n"
    "    if (texr.x > 0.0) {  // texture inside a render target: wrap/clamp at the PSP texture size\n"
    "      uv.x = texr.z > 0.5 ? clamp(uv.x, 0.5, texr.x - 0.5) : uv.x - floor(uv.x / texr.x) * texr.x;\n"
    "      uv.y = texr.w > 0.5 ? clamp(uv.y, 0.5, texr.y - 0.5) : uv.y - floor(uv.y / texr.y) * texr.y; }\n"
    "    float4 t = (f2.w & 1) != 0 ? sharp(uv) : tx.Sample(sm, (uv + texs.zw) * texs.xy);\n"
    "    if (f0.z == 0) t.a = 1.0;\n"
    "    int fn = f0.y;\n"
    "    if (fn == 0) { c.rgb *= t.rgb; if (f0.z != 0) c.a *= t.a; }\n"
    "    else if (fn == 1) { c.rgb = (f0.z != 0) ? lerp(c.rgb, t.rgb, t.a) : t.rgb; }\n"
    "    else if (fn == 2) { c.rgb = lerp(c.rgb, envc.rgb, t.rgb); if (f0.z != 0) c.a *= t.a; }\n"
    "    else if (fn == 3) { c.rgb = t.rgb; if (f0.z != 0) c.a = t.a; }\n"
    "    else { c.rgb = lim(c.rgb + t.rgb); if (f0.z != 0) c.a *= t.a; }\n"
    "    if (f0.w != 0) c.rgb = lim(c.rgb * 2.0);\n"
    "  }\n"
    "  if (f1.x != 0) c.rgb = lerp(fogc.rgb, c.rgb, saturate(i.fog));\n"
    "  if (f1.y != 0) { int a = ((int)(c.a * 255.0 + 0.5)) & f2.y; if (!cmpf(f1.z, a, f2.x & f2.y)) discard; }\n"
    // HDR: nearly white parts of the 3D picture get brighter; menus and displays (2D) do not
    "  if ((f2.w & 2) != 0) { float hi = max(c.r, max(c.g, c.b)), lo = min(c.r, min(c.g, c.b)), m = dot(c.rgb, float3(0.2126, 0.7152, 0.0722));\n"
    "    float k = saturate((m - 0.65) / 0.35) * saturate(1.0 - 2.0 * (hi - lo) / max(hi, 0.001)); c.rgb *= 1.0 + vp.z * k * k; }\n"
    "  o.c0 = c;\n"
    "  if (f2.z == 1) o.c1 = saturate(2.0 * c.a).xxxx; else if (f2.z == 2) o.c1 = saturate(1.0 - 2.0 * c.a).xxxx;\n"
    "  else if (f2.z == 3) o.c1 = fixa;\n"
    "  return o; }\n";

static const char g_hlsl_quad[] =
    "cbuffer QB : register(b0) { float4 qp; float4 cg0; float4 cg1; float4 cg2; };\n"
    "Texture2D tx : register(t0); SamplerState sm : register(s0);\n"
    "struct QI { float2 p : POSITION; float2 uv : TEXCOORD0; };\n"
    "struct QO { float4 p : SV_Position; float2 uv : TEXCOORD0; };\n"
    "Texture2D tg : register(t1); SamplerState sg : register(s1);\n"
    // last step on the way to the screen: colour settings (cg0 brightness, contrast, saturation, glow) and the
    // output; cg1.x 0 none, 1 normal, 2 HDR (linear, 1.0 = 80 nits; y white, z brightest, both / 80)
    "float3 dec(float3 x) { return x <= 0.8 ? x / 0.8 : 1.0 + (x - 0.8) * 15.0; }  float3 enc(float3 x) { return saturate(x <= 1.0 ? x * 0.8 : 0.8 + (x - 1.0) / 15.0); }\n"
    "float4 fin(float4 c, float2 uv) { if (cg1.x < 0.5) return c;\n"
    "  if (cg2.y > 0.5) c.rgb = dec(c.rgb);  // a picture from the frame generation\n"
    "  if (cg0.w > 0.0) c.rgb += tg.SampleLevel(sg, uv, 0).rgb * cg0.w;\n"
    "  c.rgb = (c.rgb - 0.5) * cg0.y + 0.5; c.rgb *= cg0.x; float l = dot(c.rgb, float3(0.2126, 0.7152, 0.0722));\n"
    "  c.rgb = lerp(float3(l, l, l), c.rgb, cg0.z); if (cg1.x < 1.5) { c.rgb = saturate(c.rgb); return c; }\n"
    // HDR: gamma 2.2 as on TVs; light above white rolls off softly to the brightest the screen can show, the
    // colour stays the same; cg2.x: the colours taken as P3 (wider) instead of sRGB
    "  float3 n = pow(max(c.rgb, 0.0), 2.2); float t = max(n.r, max(n.g, n.b)), r = cg1.z / max(cg1.y, 0.001);\n"
    "  if (r < 1.02) n = saturate(n); else if (t > 1.0) n *= (1.0 + (r - 1.0) * (1.0 - exp(-(t - 1.0) / (r - 1.0)))) / t;\n"
    "  float3 p = float3(dot(n, float3(1.2249, -0.2247, 0.0)), dot(n, float3(-0.0420, 1.0419, 0.0)), dot(n, float3(-0.0197, -0.0786, 1.0979)));\n"
    "  c.rgb = lerp(n, p, cg2.x) * cg1.y; return c; }\n"
    // glow: the bright part of the picture, small; then blurred along one direction (qp.yz)
    "float4 ps_bright(QO i) : SV_Target { float3 s = 0; int2 sz; tx.GetDimensions(sz.x, sz.y); float2 px = 1.0 / sz;\n"
    "  [unroll] for (int j = -1; j <= 1; j++) [unroll] for (int k = -1; k <= 1; k++) s += tx.SampleLevel(sg, i.uv + float2(k, j) * px * qp.y, 0).rgb;\n"
    "  s /= 9.0; if (cg2.y > 0.5) s = dec(s); float m = max(s.r, max(s.g, s.b)); return float4(s * saturate((m - 0.7) / 0.3), 1.0); }\n"
    "float4 ps_blur(QO i) : SV_Target { float3 s = tx.SampleLevel(sg, i.uv, 0).rgb * 0.2; int2 sz; tx.GetDimensions(sz.x, sz.y); float2 d = (qp.y > 0.0 ? float2(1, 0) : float2(0, 1)) / sz;\n"
    "  [unroll] for (int k = 1; k <= 5; k++) { float w = 0.4 / (1.0 + 0.5 * k) * 0.5; s += (tx.SampleLevel(sg, i.uv + d * k * 1.5, 0).rgb + tx.SampleLevel(sg, i.uv - d * k * 1.5, 0).rgb) * w; }\n"
    "  return float4(s * 0.8, 1.0); }\n"
    // doubles a picture: source pixels stay, new pixels are averaged along the direction with the smaller differences
    "float4 px4(int2 p) { int2 sz; tx.GetDimensions(sz.x, sz.y); float4 c = tx.Load(int3(clamp(p, 0, sz - 1), 0)); c.rgb *= c.a; return c; }\n"
    "float df(float4 a, float4 b) { float4 d = abs(a - b); return dot(d, float4(1, 1.5, 0.8, 1.5)); }\n"
    "float4 mixd(float4 a, float4 b, float da, float db) { float t = saturate((da + 0.02) / (da + db + 0.04)); t = smoothstep(0.25, 0.75, t); return lerp(a, b, t); }\n"
    "float4 diag(int2 p) { float4 a = px4(p), b = px4(p + int2(1, 0)), c = px4(p + int2(0, 1)), d = px4(p + int2(1, 1));\n"
    "  float4 n0 = px4(p + int2(-1, 0)), n1 = px4(p + int2(0, -1)), n2 = px4(p + int2(1, -1)), n3 = px4(p + int2(2, 0));\n"
    "  float4 n4 = px4(p + int2(2, 1)), n5 = px4(p + int2(1, 2)), n6 = px4(p + int2(0, 2)), n7 = px4(p + int2(-1, 1));\n"
    "  float d1 = 3.0 * df(a, d) + df(n0, c) + df(n1, b) + df(b, n4) + df(c, n5);\n"
    "  float d2 = 3.0 * df(b, c) + df(a, n7) + df(n3, d) + df(n2, a) + df(d, n6);\n"
    "  return mixd((a + d) * 0.5, (b + c) * 0.5, d1, d2); }\n"
    "float4 ps_up2(QO i) : SV_Target { int2 q = int2(i.p.xy); int2 p = q >> 1; int2 o = q & 1; float4 r;\n"
    "  if (o.x == 0 && o.y == 0) r = px4(p); else if (o.x == 1 && o.y == 1) r = diag(p);\n"
    "  else { float4 a = px4(p), b = px4(p + o), c = diag(p - o.yx), d = diag(p); float da = df(a, b), db = df(c, d); r = mixd((a + b) * 0.5, (c + d) * 0.5, da, db); }\n"
    "  if (r.a > 0.0) r.rgb /= r.a; return saturate(r); }\n"
    "QO vs_quad(QI i) { QO o; o.p = float4(i.p, 0.0, 1.0); o.uv = i.uv; return o; }\n"
    "float4 ps_quad(QO i) : SV_Target { float4 c = tx.Sample(sm, i.uv); return fin(float4(c.rgb, qp.x < 0.0 ? c.a : qp.x), i.uv); }\n"
    // enlarging the picture: bicubic, kept within the colours around it (no halos), then sharpened where the
    // contrast is low to medium; qp.y = strength, the visible part is 480/512 x 272/512 of the texture
    "float cw(float x) { x = abs(x); return x < 1.0 ? (1.5 * x - 2.5) * x * x + 1.0 : x < 2.0 ? ((-0.5 * x + 2.5) * x - 4.0) * x + 2.0 : 0.0; }\n"
    "float4 ps_up(QO i) : SV_Target { int2 sz; tx.GetDimensions(sz.x, sz.y); int2 hi = (qp.y < 0.0 ? sz : int2(sz.x * 480 / 512, sz.y * 272 / 512)) - 1;\n"
    "  float2 p = i.uv * sz - 0.5; float2 b = floor(p); float2 f = p - b; float3 s = 0, mn = 1, mx = 0, all = 0;\n"
    "  [unroll] for (int j = -1; j <= 2; j++) [unroll] for (int k = -1; k <= 2; k++) {\n"
    "    float3 q = tx.Load(int3(clamp(int2(b) + int2(k, j), int2(0, 0), hi), 0)).rgb; s += q * cw(k - f.x) * cw(j - f.y); all += q;\n"
    "    if (j >= 0 && j <= 1 && k >= 0 && k <= 1) { mn = min(mn, q); mx = max(mx, q); } }\n"
    "  float3 c = clamp(s, mn, mx), d = mx - mn;\n"
    "  float3 amt = abs(qp.y) * saturate(1.0 - d);\n"
    "  c = clamp(c + (c - all / 16.0) * amt, mn - d * 0.25, mx + d * 0.25);\n"
    "  return fin(float4(max(c, 0.0), 1.0), i.uv); }\n"
    "float4 ps_enc(QO i) : SV_Target { return float4(enc(max(tx.Load(int3(int2(i.p.xy), 0)).rgb, 0.0)), 1.0); }\n"
    // smooths edges of the finished picture: finds the direction of an edge from the brightness around a pixel
    // and averages along it; falls back to the short average where the long one would take in other things
    "float lum(float3 c) { return dot(c, float3(0.299, 0.587, 0.114)); }\n"
    "float4 ps_fxaa(QO i) : SV_Target { int2 sz; tx.GetDimensions(sz.x, sz.y); float2 px = 1.0 / sz; int2 p = int2(i.p.xy); int2 hi = sz - 1;\n"
    "  float3 c = tx.Load(int3(p, 0)).rgb; float m = lum(c);\n"
    "  float a = lum(tx.Load(int3(max(p + int2(-1, -1), 0), 0)).rgb), b = lum(tx.Load(int3(clamp(p + int2(1, -1), 0, hi), 0)).rgb);\n"
    "  float d = lum(tx.Load(int3(clamp(p + int2(-1, 1), 0, hi), 0)).rgb), e = lum(tx.Load(int3(min(p + int2(1, 1), hi), 0)).rgb);\n"
    "  float lo = min(m, min(min(a, b), min(d, e))), up = max(m, max(max(a, b), max(d, e)));\n"
    "  if (up - lo < max(0.04, up * 0.125)) return float4(c, 1.0);\n"
    "  float2 dir = float2((d + e) - (a + b), (a + d) - (b + e));\n"
    "  float r = max((a + b + d + e) * 0.03125, 0.0078125); float s = 1.0 / (min(abs(dir.x), abs(dir.y)) + r);\n"
    "  dir = clamp(dir * s, -8.0, 8.0) * px; float2 uv = i.p.xy * px;\n"
    "  float3 n = 0.5 * (tx.SampleLevel(sm, uv - dir / 6.0, 0).rgb + tx.SampleLevel(sm, uv + dir / 6.0, 0).rgb);\n"
    "  float3 w = 0.5 * n + 0.25 * (tx.SampleLevel(sm, uv - dir * 0.5, 0).rgb + tx.SampleLevel(sm, uv + dir * 0.5, 0).rgb);\n"
    "  float l = lum(w); return float4(l < lo || l > up ? n : w, 1.0); }\n"
    "float4 ps_down(QO i) : SV_Target { int n = (int)qp.y; int2 b = int2(i.p.xy) * n; float4 s = float4(0, 0, 0, 0);\n"
    "  [loop] for (int j = 0; j < n; j++) [loop] for (int k = 0; k < n; k++) s += tx.Load(int3(b.x + k, b.y + j, 0));\n"
    "  return s / (float)(n * n); }\n";

static pD3DCompile p_D3DCompile;

static ID3DBlob *compile(const char *src, const char *entry, const char *target) {
    ID3DBlob *code = NULL, *err = NULL;
    HRESULT hr = p_D3DCompile(src, strlen(src), "tennis", NULL, NULL, entry, target, D3DCOMPILE_OPTIMIZATION_LEVEL3, 0, &code, &err);
    if (FAILED(hr)) {
        log_msg("gpu: shader %s failed: %s", entry, err ? (const char *)ID3D10Blob_GetBufferPointer(err) : "?");
        REL(err);
        return NULL;
    }
    REL(err);
    return code;
}

// ---------------------------------------------------------------- render targets and depth buffers

typedef struct {
    uint32_t base, fbw;
    int fmt, rows, used;
    int force_sync, gpu_dirty;
    uint64_t sync_id, last_used;
    // multisampling: the newest picture is in ms (ms_valid), in tex (ss_valid) or in both
    int ms_valid, ss_valid;
    ID3D11Texture2D *ms;
    ID3D11RenderTargetView *msrtv;
    ID3D11Texture2D *tex;
    ID3D11RenderTargetView *rtv;
    ID3D11ShaderResourceView *srv;
} GRT;
typedef struct {
    uint32_t base;
    int used;
    uint64_t last_used;
    ID3D11Texture2D *tex;
    ID3D11DepthStencilView *dsv;
} GDT;
#define MAX_GRT 24
#define MAX_GDT 16
static GRT g_rt[MAX_GRT];
static GDT g_dt[MAX_GDT];
static uint64_t g_rt_clock;
static ID3D11Texture2D *g_copy_tex, *g_native_tex, *g_stage_tex, *g_upload_tex, *g_img_tex, *g_ovl_tex;
static ID3D11RenderTargetView *g_native_rtv;
static ID3D11ShaderResourceView *g_copy_srv, *g_native_srv, *g_upload_srv, *g_img_srv, *g_ovl_srv;
static int g_stage_dim, g_img_w, g_img_h, g_ovl_w, g_ovl_h, g_ovl_on;

static int make_tex(int w, int h, DXGI_FORMAT f, UINT bind, D3D11_USAGE usage, UINT cpu, ID3D11Texture2D **t,
                    ID3D11ShaderResourceView **srv, ID3D11RenderTargetView **rtv) {
    D3D11_TEXTURE2D_DESC d = { 0 };
    d.Width = (UINT)w; d.Height = (UINT)h; d.MipLevels = 1; d.ArraySize = 1; d.Format = f;
    d.SampleDesc.Count = 1; d.Usage = usage; d.BindFlags = bind; d.CPUAccessFlags = cpu;
    if (FAILED(ID3D11Device_CreateTexture2D(gd, &d, NULL, t))) return 0;
    if (srv && FAILED(ID3D11Device_CreateShaderResourceView(gd, (ID3D11Resource *)*t, NULL, srv))) return 0;
    if (rtv && FAILED(ID3D11Device_CreateRenderTargetView(gd, (ID3D11Resource *)*t, NULL, rtv))) return 0;
    return 1;
}

static int g_ms = 1;  // samples per pixel in use
static DXGI_FORMAT g_rtfmt = DXGI_FORMAT_R8G8B8A8_UNORM;  // 16 bit float with HDR output: keeps light above white
static int ms_wanted(void) {
    int s = 1 << g_cfg.msaa;
    if (g_gpu_res_req >= 6 && s > 2) s = 2;  // video memory
    for (; s > 1; s >>= 1) {
        UINT q = 0, q2 = 0;
        if (SUCCEEDED(ID3D11Device_CheckMultisampleQualityLevels(gd, g_rtfmt, (UINT)s, &q)) && q &&
            SUCCEEDED(ID3D11Device_CheckMultisampleQualityLevels(gd, DXGI_FORMAT_D32_FLOAT, (UINT)s, &q2)) && q2) break;
    }
    return s;
}
static void rt_ss(GRT *r) {  // tex holds the newest picture
    if (!r->ms || r->ss_valid) return;
    ID3D11DeviceContext_ResolveSubresource(gx, (ID3D11Resource *)r->tex, 0, (ID3D11Resource *)r->ms, 0, g_rtfmt);
    r->ss_valid = 1;
}

static void rt_free(GRT *r) { REL(r->msrtv); REL(r->ms); REL(r->srv); REL(r->rtv); REL(r->tex); r->used = 0; }

static int g_targets_logged;  // render targets + depth buffers last logged (gpu_log_targets)
static void gpu_reset_targets(void) {
    for (int i = 0; i < MAX_GRT; i++) rt_free(&g_rt[i]);
    for (int i = 0; i < MAX_GDT; i++) { REL(g_dt[i].dsv); REL(g_dt[i].tex); g_dt[i].used = 0; }
    REL(g_copy_srv); REL(g_copy_tex);
    REL(g_stage_tex); g_stage_dim = 0;
    g_gpu_res = g_gpu_res_req;
    g_ms = ms_wanted();
    g_targets_logged = 0;
    log_msg("gpu: internal resolution %dx (%dx%d), %d samples", g_gpu_res, 480 * g_gpu_res, 272 * g_gpu_res, g_ms);
}

// video memory in use for render targets and depth buffers (logged when it grows)
static void gpu_log_targets(void) {
    int last = g_targets_logged;
    int nr = 0, nd = 0;
    for (int i = 0; i < MAX_GRT; i++) nr += g_rt[i].used;
    for (int i = 0; i < MAX_GDT; i++) nd += g_dt[i].used;
    if (nr + nd <= last) return;
    g_targets_logged = nr + nd;
    double mb = (double)(512 * g_gpu_res) * (512 * g_gpu_res) * 4 * ((nr + nd) * g_ms + (g_ms > 1 ? nr : 0)) / (1024.0 * 1024.0);
    log_msg("gpu: %d render targets + %d depth buffers at %dx: %.0f MB", nr, nd, g_gpu_res, mb);
}

static GRT *rt_get(uint32_t base, uint32_t fbw, int fmt) {
    int dim = 512 * g_gpu_res, lru = 0;
    for (int i = 0; i < MAX_GRT; i++) {
        GRT *r = &g_rt[i];
        if (r->used && r->base == base) {
            if (r->fbw != fbw || r->fmt != fmt) { r->fbw = fbw; r->fmt = fmt; r->force_sync = 1; r->rows = 0; }
            r->last_used = ++g_rt_clock;
            return r;
        }
        if (!r->used) { lru = i; break; }
        if (r->last_used < g_rt[lru].last_used) lru = i;
    }
    GRT *r = &g_rt[lru];
    rt_free(r);
    memset(r, 0, sizeof(*r));
    if (!make_tex(dim, dim, g_rtfmt, D3D11_BIND_RENDER_TARGET | D3D11_BIND_SHADER_RESOURCE,
                  D3D11_USAGE_DEFAULT, 0, &r->tex, &r->srv, &r->rtv))
        fatal("GPU: cannot create a %dx%d render target", dim, dim);
    float z[4] = { 0, 0, 0, 0 };
    ID3D11DeviceContext_ClearRenderTargetView(gx, r->rtv, z);
    r->ss_valid = 1;
    if (g_ms > 1) {
        D3D11_TEXTURE2D_DESC md = { 0 };
        md.Width = md.Height = (UINT)dim; md.MipLevels = 1; md.ArraySize = 1; md.Format = g_rtfmt;
        md.SampleDesc.Count = (UINT)g_ms; md.Usage = D3D11_USAGE_DEFAULT; md.BindFlags = D3D11_BIND_RENDER_TARGET;
        if (FAILED(ID3D11Device_CreateTexture2D(gd, &md, NULL, &r->ms)) ||
            FAILED(ID3D11Device_CreateRenderTargetView(gd, (ID3D11Resource *)r->ms, NULL, &r->msrtv)))
            fatal("GPU: not enough memory for anti-aliasing. Set msaa=0 in tennis.ini.");
    }
    r->used = 1; r->base = base; r->fbw = fbw; r->fmt = fmt; r->force_sync = 1; r->last_used = ++g_rt_clock;
    gpu_log_targets();
    return r;
}

static GDT *dt_get(uint32_t base) {
    int dim = 512 * g_gpu_res, lru = 0;
    for (int i = 0; i < MAX_GDT; i++) {
        GDT *d = &g_dt[i];
        if (d->used && d->base == base) { d->last_used = ++g_rt_clock; return d; }
        if (!d->used) { lru = i; break; }
        if (d->last_used < g_dt[lru].last_used) lru = i;
    }
    GDT *d = &g_dt[lru];
    REL(d->dsv); REL(d->tex);
    D3D11_TEXTURE2D_DESC td = { 0 };
    td.Width = td.Height = (UINT)dim; td.MipLevels = 1; td.ArraySize = 1; td.Format = DXGI_FORMAT_D32_FLOAT;
    td.SampleDesc.Count = (UINT)g_ms; td.Usage = D3D11_USAGE_DEFAULT; td.BindFlags = D3D11_BIND_DEPTH_STENCIL;
    if (FAILED(ID3D11Device_CreateTexture2D(gd, &td, NULL, &d->tex)) ||
        FAILED(ID3D11Device_CreateDepthStencilView(gd, (ID3D11Resource *)d->tex, NULL, &d->dsv)))
        fatal("GPU: cannot create a depth buffer");
    ID3D11DeviceContext_ClearDepthStencilView(gx, d->dsv, D3D11_CLEAR_DEPTH, 0.0f, 0);
    d->used = 1; d->base = base; d->last_used = ++g_rt_clock;
    gpu_log_targets();
    return d;
}

static uint32_t rt_bytes(const GRT *r) { return (uint32_t)r->rows * r->fbw * (uint32_t)tbpp(r->fmt); }

static GRT *rt_containing(uint32_t a) {
    for (int i = 0; i < MAX_GRT; i++) {
        GRT *r = &g_rt[i];
        if (r->used && r->rows > 0 && a >= r->base && a < r->base + rt_bytes(r)) return r;
    }
    return NULL;
}

// ---------------------------------------------------------------- quad drawing helpers

static float g_out_cb[12];                 // colour settings of the last step to the screen; all 0 in between
static ID3D11ShaderResourceView *g_out_glow;
static void quad_draw(ID3D11RenderTargetView *rtv, int vw, int vh, ID3D11PixelShader *ps, ID3D11ShaderResourceView *srv,
                      int linear, ID3D11BlendState *bs, float x0, float y0, float x1, float y1, float u0, float v0,
                      float u1, float v1, float p0, float p1) {
    // x/y in NDC, u/v normalised
    D3D11_MAPPED_SUBRESOURCE ms;
    ID3D11ShaderResourceView *none = NULL;
    ID3D11DeviceContext_PSSetShaderResources(gx, 0, 1, &none);
    ID3D11DeviceContext_OMSetRenderTargets(gx, 1, &rtv, NULL);
    if (SUCCEEDED(ID3D11DeviceContext_Map(gx, (ID3D11Resource *)g_vb_quad, 0, D3D11_MAP_WRITE_DISCARD, 0, &ms))) {
        QV *q = (QV *)ms.pData;
        QV v[4] = { { x0, y0, u0, v0 }, { x1, y0, u1, v0 }, { x0, y1, u0, v1 }, { x1, y1, u1, v1 } };
        memcpy(q, v, sizeof(v));
        ID3D11DeviceContext_Unmap(gx, (ID3D11Resource *)g_vb_quad, 0);
    }
    if (SUCCEEDED(ID3D11DeviceContext_Map(gx, (ID3D11Resource *)g_cb_quad, 0, D3D11_MAP_WRITE_DISCARD, 0, &ms))) {
        float p[16] = { p0, p1, 0, 0 };
        memcpy(p + 4, g_out_cb, sizeof(g_out_cb));
        memcpy(ms.pData, p, sizeof(p));
        ID3D11DeviceContext_Unmap(gx, (ID3D11Resource *)g_cb_quad, 0);
    }
    D3D11_VIEWPORT vp = { 0, 0, (float)vw, (float)vh, 0, 1 };
    UINT stride = sizeof(QV), off = 0;
    ID3D11DeviceContext_RSSetViewports(gx, 1, &vp);
    ID3D11DeviceContext_RSSetState(gx, g_rs_plain);
    ID3D11DeviceContext_IASetInputLayout(gx, g_il_quad);
    ID3D11DeviceContext_IASetVertexBuffers(gx, 0, 1, &g_vb_quad, &stride, &off);
    ID3D11DeviceContext_IASetPrimitiveTopology(gx, D3D11_PRIMITIVE_TOPOLOGY_TRIANGLESTRIP);
    ID3D11DeviceContext_VSSetShader(gx, g_vs_quad, NULL, 0);
    ID3D11DeviceContext_PSSetShader(gx, ps, NULL, 0);
    ID3D11DeviceContext_VSSetConstantBuffers(gx, 0, 1, &g_cb_quad);
    ID3D11DeviceContext_PSSetConstantBuffers(gx, 0, 1, &g_cb_quad);
    ID3D11DeviceContext_PSSetShaderResources(gx, 0, 1, &srv);
    ID3D11DeviceContext_PSSetShaderResources(gx, 1, 1, &g_out_glow);
    ID3D11DeviceContext_PSSetSamplers(gx, 0, 1, &g_smp[(linear ? 1 : 0) | 6]);
    ID3D11DeviceContext_PSSetSamplers(gx, 1, 1, &g_smp[7]);
    float bf[4] = { 0, 0, 0, 0 };
    ID3D11DeviceContext_OMSetBlendState(gx, bs, bf, 0xFFFFFFFF);
    ID3D11DeviceContext_OMSetDepthStencilState(gx, g_ds_off, 0);
    ID3D11DeviceContext_Draw(gx, 4, 0);
}

static void rt_ms(GRT *r) {  // the multisampled picture is up to date
    if (!r->ms || r->ms_valid) return;
    int dim = 512 * g_gpu_res;
    quad_draw(r->msrtv, dim, dim, g_ps_quad, r->srv, 0, g_bs_opaque, -1, 1, 1, -1, 0, 0, 1, 1, -1, 0);
    r->ms_valid = 1;
}

// ---------------------------------------------------------------- VRAM <-> GPU synchronisation

static uint32_t g_up_buf[512 * 512];

// decode PSP rows y0..y1 of a buffer into g_up_buf (RGBA8, 512 wide) and the upload texture
static void upload_rows(uint32_t base, uint32_t fbw, int fmt, int y0, int y1) {
    int bpp = tbpp(fmt), w = fbw > 512 ? 512 : (int)fbw;
    for (int y = y0; y <= y1; y++) {
        const uint8_t *v = ADDR(base + (uint32_t)y * fbw * bpp);
        uint32_t *d = g_up_buf + y * 512;
        for (int x = 0; x < w; x++) d[x] = px_decode(v + x * bpp, fmt) | (fmt == 0 ? 0xFF000000u : 0);
        for (int x = w; x < 512; x++) d[x] = 0;
    }
    D3D11_BOX box = { 0, (UINT)y0, 0, 512, (UINT)y1 + 1, 1 };
    ID3D11DeviceContext_UpdateSubresource(gx, (ID3D11Resource *)g_upload_tex, 0, &box, g_up_buf + y0 * 512, 512 * 4, 0);
}

// rows the CPU changed since the last synchronisation -> render target
static void sync_up(GRT *r, int min_rows) {
    int rows = r->rows > min_rows ? r->rows : min_rows;
    if (rows > 512) rows = 512;
    int bpp = tbpp(r->fmt), w = r->fbw > 512 ? 512 : (int)r->fbw;
    int lo = 1 << 30, hi = -1;
    for (int y = 0; y < rows; y++) {
        uint32_t off = (r->base & (VRAM_SPAN - 1)) + (uint32_t)y * r->fbw * bpp, len = (uint32_t)w * bpp;
        if (off + len > VRAM_SPAN) break;
        const uint8_t *v = ADDR(r->base + (uint32_t)y * r->fbw * bpp);
        if (r->force_sync || memcmp(v, g_mirror + off, len)) {
            memcpy(g_mirror + off, v, len);
            if (y < lo) lo = y;
            hi = y;
        }
    }
    r->force_sync = 0;
    if (hi < 0) return;
    rt_ss(r);
    r->ms_valid = 0;
    upload_rows(r->base, r->fbw, r->fmt, lo, hi);
    float y0 = 1.f - lo * 2.f / 512.f, y1 = 1.f - (hi + 1) * 2.f / 512.f;
    quad_draw(r->rtv, 512 * g_gpu_res, 512 * g_gpu_res, g_ps_quad, g_upload_srv, 0, g_bs_opaque, -1, y0, 1, y1, 0,
              lo / 512.f, 1, (hi + 1) / 512.f, -1, 0);
    if (rows > r->rows) r->rows = rows;
}

static void ensure_stage(void) {
    int dim = 512 * g_gpu_res;
    if (g_stage_dim == dim) return;
    REL(g_stage_tex);
    if (!make_tex(dim, dim, DXGI_FORMAT_R8G8B8A8_UNORM, 0, D3D11_USAGE_STAGING, D3D11_CPU_ACCESS_READ, &g_stage_tex, NULL, NULL))
        fatal("GPU: cannot create a staging texture");
    g_stage_dim = dim;
}

// render target -> VRAM (box filtered down to PSP resolution)
static void gpu_download(GRT *r) {
    if (!r->gpu_dirty || r->rows <= 0) return;
    int N = g_gpu_res;
    rt_ss(r);
    ID3D11Texture2D *src = r->tex;
    if (N > 1 || g_rtfmt != DXGI_FORMAT_R8G8B8A8_UNORM) {
        quad_draw(g_native_rtv, 512, 512, g_ps_down, r->srv, 0, g_bs_opaque, -1, 1, 1, -1, 0, 0, 1, 1, 1, (float)N);
        src = g_native_tex;
    }
    ensure_stage();
    D3D11_BOX box = { 0, 0, 0, 512, (UINT)r->rows, 1 };
    ID3D11DeviceContext_CopySubresourceRegion(gx, (ID3D11Resource *)g_stage_tex, 0, 0, 0, 0, (ID3D11Resource *)src, 0, &box);
    D3D11_MAPPED_SUBRESOURCE ms;
    if (FAILED(ID3D11DeviceContext_Map(gx, (ID3D11Resource *)g_stage_tex, 0, D3D11_MAP_READ, 0, &ms))) return;
    int bpp = tbpp(r->fmt), w = r->fbw > 512 ? 512 : (int)r->fbw;
    for (int y = 0; y < r->rows; y++) {
        uint32_t off = (r->base & (VRAM_SPAN - 1)) + (uint32_t)y * r->fbw * bpp;
        if (off + (uint32_t)w * bpp > VRAM_SPAN) break;
        const uint32_t *s = (const uint32_t *)((const uint8_t *)ms.pData + (size_t)y * ms.RowPitch);
        uint8_t *v = ADDR(r->base + (uint32_t)y * r->fbw * bpp);
        for (int x = 0; x < w; x++) px_encode(v + x * bpp, s[x], r->fmt);
        memcpy(g_mirror + off, v, (size_t)w * bpp);
    }
    ID3D11DeviceContext_Unmap(gx, (ID3D11Resource *)g_stage_tex, 0);
    r->gpu_dirty = 0;
}

// ---------------------------------------------------------------- texture cache

typedef struct {
    uint64_t key, data_hash, checked, used_frame;
    int w, h, used;
    ID3D11Texture2D *tex;
    ID3D11ShaderResourceView *srv;
    // enlarged for 2D drawing: only while the contents never change
    int changed, up;      // up: factor of big (0 none yet)
    uint64_t born;
    ID3D11Texture2D *big;
    ID3D11ShaderResourceView *bigsrv;
} GTex;
static GTex *g_tex_last;  // entry of the last tex_lookup
static size_t g_big_bytes;
static void big_free(GTex *e) {
    if (e->big) g_big_bytes -= (size_t)e->w * e->up * e->h * e->up * 4;
    REL(e->bigsrv); REL(e->big);
    e->up = 0;
}
#define MAX_GTEX 1024
static GTex g_tex[MAX_GTEX];
static uint32_t g_tex_buf[1024 * 1024];

static uint64_t hash_mem(const void *data, size_t n) {
    const uint8_t *p = (const uint8_t *)data;
    uint64_t h = 0x9E3779B97F4A7C15ull ^ (uint64_t)n;
    size_t i = 0;
    for (; i + 8 <= n; i += 8) {
        uint64_t v;
        memcpy(&v, p + i, 8);
        h ^= v * 0x87C37B91114253D5ull;
        h = ((h << 31) | (h >> 33)) * 0x4CF5AD432745937Full;
    }
    for (; i < n; i++) h = (h ^ p[i]) * 0x100000001B3ull;
    return h ^ (h >> 29);
}

static void tex_decode(const DS *st, int w, int h) {
    const DS *old = S;
    S = st;
    for (int y = 0; y < h; y++)
        for (int x = 0; x < w; x++) g_tex_buf[y * w + x] = fetch_texel(&st->tex, x, y);
    S = old;
}

static ID3D11ShaderResourceView *tex_lookup(const DS *st, float *texs) {
    static const int bits[16] = { 16, 16, 16, 32, 4, 8, 16, 32, 4, 8, 8, 16, 16, 16, 16, 16 };
    int w = st->tex.w > 1024 ? 1024 : st->tex.w, h = st->tex.h > 1024 ? 1024 : st->tex.h;
    struct { uint32_t addr, bufw; int w, h, fmt, swz; uint64_t clut; uint32_t cs, cm, cst; } k;
    memset(&k, 0, sizeof(k));
    k.addr = st->tex.addr & 0x1FFFFFFF; k.bufw = st->tex.bufw; k.w = w; k.h = h; k.fmt = st->tex.fmt; k.swz = st->tex.swz;
    if (st->tex.fmt >= 4 && st->tex.fmt <= 7 && st->clut32) {
        k.clut = hash_mem(st->clut32, 512 * 4);
        k.cs = st->clut_shift; k.cm = st->clut_mask; k.cst = st->clut_start;
    }
    uint64_t key = hash_mem(&k, sizeof(k));
    size_t bytes = (size_t)st->tex.bufw * (size_t)h * bits[st->tex.fmt] / 8;
    if (bytes > (8u << 20)) bytes = 8u << 20;
    texs[0] = 1.f / w; texs[1] = 1.f / h; texs[2] = 0; texs[3] = 0;
    GTex *e = NULL;
    int lru = -1;
    for (int i = 0; i < MAX_GTEX; i++) {
        if (g_tex[i].used && g_tex[i].key == key) { e = &g_tex[i]; break; }
        if (!g_tex[i].used && lru < 0) lru = i;
    }
    if (!e && lru < 0) {
        lru = 0;
        for (int i = 1; i < MAX_GTEX; i++) if (g_tex[i].used_frame < g_tex[lru].used_frame) lru = i;
    }
    g_tex_last = e ? e : &g_tex[lru];
    if (e) {
        e->used_frame = g_gpu_frame;
        if (e->checked != g_gpu_frame) {  // contents are checked once per frame
            e->checked = g_gpu_frame;
            uint64_t dh = hash_mem(ADDR(k.addr), bytes);
            if (dh != e->data_hash) {
                e->data_hash = dh;
                e->changed++;
                big_free(e);
                tex_decode(st, w, h);
                ID3D11DeviceContext_UpdateSubresource(gx, (ID3D11Resource *)e->tex, 0, NULL, g_tex_buf, (UINT)w * 4, 0);
            }
        }
        return e->srv;
    }
    e = &g_tex[lru];
    big_free(e);
    REL(e->srv); REL(e->tex);
    memset(e, 0, sizeof(*e));
    tex_decode(st, w, h);
    D3D11_TEXTURE2D_DESC d = { 0 };
    d.Width = (UINT)w; d.Height = (UINT)h; d.MipLevels = 1; d.ArraySize = 1; d.Format = DXGI_FORMAT_R8G8B8A8_UNORM;
    d.SampleDesc.Count = 1; d.Usage = D3D11_USAGE_DEFAULT; d.BindFlags = D3D11_BIND_SHADER_RESOURCE;
    D3D11_SUBRESOURCE_DATA init = { g_tex_buf, (UINT)w * 4, 0 };
    if (FAILED(ID3D11Device_CreateTexture2D(gd, &d, &init, &e->tex)) ||
        FAILED(ID3D11Device_CreateShaderResourceView(gd, (ID3D11Resource *)e->tex, NULL, &e->srv))) {
        REL(e->tex);
        return NULL;
    }
    e->used = 1; e->key = key; e->w = w; e->h = h;
    e->data_hash = hash_mem(ADDR(k.addr), bytes);
    e->checked = e->used_frame = e->born = g_gpu_frame;
    return e->srv;
}

// texture for a state: GPU copy of a render target, or the cache
static ID3D11ShaderResourceView *resolve_texture(const DS *st, MainCB *cb, GRT *cur) {
    float *texs = cb->texs;
    uint32_t ta = st->tex.addr & 0x1FFFFFFF;
    GRT *src = rt_containing(ta);
    if (src) {
        if (st->tex.fmt <= 3) {
            if (src->sync_id != g_flush_id) { sync_up(src, 0); src->sync_id = g_flush_id; }
            uint32_t rowb = src->fbw * (uint32_t)tbpp(src->fmt), off = ta - src->base;
            rt_ss(src);
            texs[0] = 1.f / 512.f; texs[1] = 1.f / 512.f;
            texs[2] = (float)((off % rowb) / (uint32_t)tbpp(src->fmt));
            texs[3] = (float)(off / rowb);
            cb->texr[0] = (float)st->tex.w; cb->texr[1] = (float)st->tex.h;
            cb->texr[2] = st->wrap_u ? 0.f : 1.f; cb->texr[3] = st->wrap_v ? 0.f : 1.f;
            if (src == cur) {  // sampling the buffer being drawn: use a copy
                if (!g_copy_tex) {
                    int dim = 512 * g_gpu_res;
                    if (!make_tex(dim, dim, g_rtfmt, D3D11_BIND_SHADER_RESOURCE, D3D11_USAGE_DEFAULT, 0,
                                  &g_copy_tex, &g_copy_srv, NULL))
                        return NULL;
                }
                ID3D11DeviceContext_CopyResource(gx, (ID3D11Resource *)g_copy_tex, (ID3D11Resource *)cur->tex);
                return g_copy_srv;
            }
            return src->srv;
        }
        gpu_download(src);  // palette lookup into a rendered picture: needs the bytes
    }
    return tex_lookup(st, texs);
}

// ---------------------------------------------------------------- pipeline state objects

typedef struct { uint32_t key; ID3D11BlendState *bs; } BSE;
typedef struct { uint32_t key; ID3D11DepthStencilState *ds; } DSE;
static BSE g_bse[256];
static DSE g_dse[64];

static ID3D11BlendState *blend_state(int enable, int src, int dst, int op, int mask) {
    uint32_t key = 1u | (uint32_t)enable << 1 | (uint32_t)src << 2 | (uint32_t)dst << 7 | (uint32_t)op << 12 | (uint32_t)mask << 16;
    for (int i = 0; i < 256; i++) {
        if (g_bse[i].key == key) return g_bse[i].bs;
        if (!g_bse[i].key) {
            D3D11_BLEND_DESC d = { 0 };
            D3D11_RENDER_TARGET_BLEND_DESC *t = &d.RenderTarget[0];
            t->BlendEnable = enable;
            t->SrcBlend = (D3D11_BLEND)src; t->DestBlend = (D3D11_BLEND)dst; t->BlendOp = (D3D11_BLEND_OP)op;
            t->SrcBlendAlpha = D3D11_BLEND_ONE; t->DestBlendAlpha = D3D11_BLEND_ZERO; t->BlendOpAlpha = D3D11_BLEND_OP_ADD;
            t->RenderTargetWriteMask = (UINT8)mask;
            if (FAILED(ID3D11Device_CreateBlendState(gd, &d, &g_bse[i].bs))) return g_bs_opaque;
            g_bse[i].key = key;
            return g_bse[i].bs;
        }
    }
    return g_bs_opaque;
}

static ID3D11DepthStencilState *depth_state(int enable, int func, int write) {
    uint32_t key = 1u | (uint32_t)enable << 1 | (uint32_t)func << 2 | (uint32_t)write << 6;
    for (int i = 0; i < 64; i++) {
        if (g_dse[i].key == key) return g_dse[i].ds;
        if (!g_dse[i].key) {
            D3D11_DEPTH_STENCIL_DESC d = { 0 };
            d.DepthEnable = enable;
            d.DepthWriteMask = write ? D3D11_DEPTH_WRITE_MASK_ALL : D3D11_DEPTH_WRITE_MASK_ZERO;
            d.DepthFunc = (D3D11_COMPARISON_FUNC)func;
            if (FAILED(ID3D11Device_CreateDepthStencilState(gd, &d, &g_dse[i].ds))) return g_ds_off;
            g_dse[i].key = key;
            return g_dse[i].ds;
        }
    }
    return g_ds_off;
}

// PSP blend factor -> D3D11; *src1 receives the second shader colour that factors 6/7/10 need
static int map_factor(int sel, int isdst, uint32_t fix, int *src1, int *use_bf) {
    static const int src_tab[6] = { D3D11_BLEND_DEST_COLOR, D3D11_BLEND_INV_DEST_COLOR, D3D11_BLEND_SRC_ALPHA,
                                    D3D11_BLEND_INV_SRC_ALPHA, D3D11_BLEND_DEST_ALPHA, D3D11_BLEND_INV_DEST_ALPHA };
    static const int dst_tab[6] = { D3D11_BLEND_SRC_COLOR, D3D11_BLEND_INV_SRC_COLOR, D3D11_BLEND_SRC_ALPHA,
                                    D3D11_BLEND_INV_SRC_ALPHA, D3D11_BLEND_DEST_ALPHA, D3D11_BLEND_INV_DEST_ALPHA };
    if (sel < 6) return isdst ? dst_tab[sel] : src_tab[sel];
    if (sel == 6 || sel == 7) {
        int m = sel == 6 ? 1 : 2;
        if (!*src1 || *src1 == m) { *src1 = m; return D3D11_BLEND_SRC1_COLOR; }
        return sel == 6 ? D3D11_BLEND_SRC_ALPHA : D3D11_BLEND_INV_SRC_ALPHA;
    }
    if (sel == 8) return D3D11_BLEND_DEST_ALPHA;      // 2 x dst alpha: approximated
    if (sel == 9) return D3D11_BLEND_INV_DEST_ALPHA;
    fix &= 0xFFFFFF;
    if (fix == 0xFFFFFF) return D3D11_BLEND_ONE;
    if (fix == 0) return D3D11_BLEND_ZERO;
    if (!isdst) {
        if (!*src1) { *src1 = 3; return D3D11_BLEND_SRC1_COLOR; }
        *use_bf = 1;
        return D3D11_BLEND_BLEND_FACTOR;
    }
    *use_bf = 1;
    return D3D11_BLEND_BLEND_FACTOR;
}

static void unpack_f(uint32_t c, float *o) {
    o[0] = (c & 255) / 255.f; o[1] = ((c >> 8) & 255) / 255.f; o[2] = ((c >> 16) & 255) / 255.f; o[3] = (c >> 24) / 255.f;
}

// ---------------------------------------------------------------- drawing a queue

static int *g_cmd_first, *g_cmd_count;

static void gv_from_sv(GV *o, const SV *s, const SV *col) {
    o->x = s->x; o->y = s->y; o->z = s->z / 65535.f; o->iw = s->iw;
    o->u = s->uw / s->iw; o->v = s->vw / s->iw;
    o->r = col->r; o->g = col->g; o->b = col->b; o->a = col->a; o->fog = s->fog;
}

static int emit_cmd(const Cmd *c, GV *v) {
    if (c->kind == CMD_TRI) {
        for (int i = 0; i < 3; i++) gv_from_sv(&v[i], &c->v[i], c->flat ? &c->fv : &c->v[i]);
        return 3;
    }
    if (c->kind == CMD_SPRITE) {
        const SV *a = &c->v[0], *b = &c->v[1];
        float u0 = a->uw / a->iw, v0 = a->vw / a->iw, u1 = b->uw / b->iw, v1 = b->vw / b->iw;
        GV k[4];
        float xs[4] = { a->x, b->x, a->x, b->x }, ys[4] = { a->y, a->y, b->y, b->y };
        float us[4] = { u0, u1, u0, u1 }, vs[4] = { v0, v0, v1, v1 };
        for (int i = 0; i < 4; i++) {
            k[i].x = xs[i]; k[i].y = ys[i]; k[i].z = b->z / 65535.f; k[i].iw = 1.f; k[i].u = us[i]; k[i].v = vs[i];
            k[i].r = b->r; k[i].g = b->g; k[i].b = b->b; k[i].a = b->a; k[i].fog = b->fog;
        }
        v[0] = k[0]; v[1] = k[1]; v[2] = k[2]; v[3] = k[1]; v[4] = k[3]; v[5] = k[2];
        return 6;
    }
    // line or point: a one pixel wide quad through the pixel centres
    const SV *a = &c->v[0], *b = &c->v[1];
    float ax = floorf(a->x) + 0.5f, ay = floorf(a->y) + 0.5f, bx = floorf(b->x) + 0.5f, by = floorf(b->y) + 0.5f;
    float dx = bx - ax, dy = by - ay, len = sqrtf(dx * dx + dy * dy);
    float tx = len > 1e-3f ? dx / len * 0.5f : 0.5f, ty = len > 1e-3f ? dy / len * 0.5f : 0.f;
    float nx = -ty, ny = tx;
    if (len <= 1e-3f) { nx = 0; ny = 0.5f; }
    GV p0, p1;
    gv_from_sv(&p0, a, a);
    gv_from_sv(&p1, b, b);
    GV k[4] = { p0, p0, p1, p1 };
    k[0].x = ax - tx + nx; k[0].y = ay - ty + ny;
    k[1].x = ax - tx - nx; k[1].y = ay - ty - ny;
    k[2].x = bx + tx + nx; k[2].y = by + ty + ny;
    k[3].x = bx + tx - nx; k[3].y = by + ty - ny;
    v[0] = k[0]; v[1] = k[1]; v[2] = k[2]; v[3] = k[1]; v[4] = k[3]; v[5] = k[2];
    return 6;
}

// the enlarged version of a texture that never changed, for 2D drawing; NULL: use the normal one
static ID3D11ShaderResourceView *big_texture(GTex *e) {
    static uint64_t made_frame;
    static int made;
    if (e->bigsrv) return e->bigsrv;
    if (e->changed || g_gpu_frame < e->born + 2) return NULL;  // movies and pictures that are still being built
    if (made_frame != g_gpu_frame) { made_frame = g_gpu_frame; made = 0; }
    if (made >= 4) return NULL;                                // a few per picture, so that nothing stutters
    int f = g_gpu_res >= 3 && e->w <= 256 && e->h <= 256 ? 4 : 2;
    if (e->w > 512 || e->h > 512 || g_big_bytes > (256u << 20)) return NULL;
    ID3D11Texture2D *mid = NULL, *t = NULL;
    ID3D11ShaderResourceView *msrv = NULL, *srv = NULL;
    ID3D11RenderTargetView *mrtv = NULL, *rtv = NULL;
    const UINT bind = D3D11_BIND_SHADER_RESOURCE | D3D11_BIND_RENDER_TARGET;
    int ok = make_tex(e->w * f, e->h * f, DXGI_FORMAT_R8G8B8A8_UNORM, bind, D3D11_USAGE_DEFAULT, 0, &t, &srv, &rtv);
    if (ok && f == 4) {
        ok = make_tex(e->w * 2, e->h * 2, DXGI_FORMAT_R8G8B8A8_UNORM, bind, D3D11_USAGE_DEFAULT, 0, &mid, &msrv, &mrtv);
        if (ok) quad_draw(mrtv, e->w * 2, e->h * 2, g_ps_up2, e->srv, 0, g_bs_opaque, -1, 1, 1, -1, 0, 0, 1, 1, 1, 0);
    }
    if (ok) quad_draw(rtv, e->w * f, e->h * f, g_ps_up2, f == 4 ? msrv : e->srv, 0, g_bs_opaque, -1, 1, 1, -1, 0, 0, 1, 1, 1, 0);
    REL(mrtv); REL(msrv); REL(mid); REL(rtv);
    if (!ok) { REL(srv); REL(t); e->changed = 1; return NULL; }
    made++;
    e->big = t; e->bigsrv = srv; e->up = f;
    g_big_bytes += (size_t)e->w * f * e->h * f * 4;
    return srv;
}

// Anisotropic filtering without smaller texture levels: it averages along the direction in which a surface
// is seen at an angle and leaves everything else as it is, so neighbouring pictures in a texture cannot bleed in.
static ID3D11SamplerState **aniso_sampler(int si) {
    static ID3D11SamplerState *smp[8];
    static int made[8];
    if (made[si] != g_cfg.aniso) {
        REL(smp[si]);
        D3D11_SAMPLER_DESC s = { 0 };
        s.Filter = D3D11_FILTER_ANISOTROPIC;
        s.MaxAnisotropy = 1u << g_cfg.aniso;
        s.AddressU = (si & 2) ? D3D11_TEXTURE_ADDRESS_CLAMP : D3D11_TEXTURE_ADDRESS_WRAP;
        s.AddressV = (si & 4) ? D3D11_TEXTURE_ADDRESS_CLAMP : D3D11_TEXTURE_ADDRESS_WRAP;
        s.AddressW = D3D11_TEXTURE_ADDRESS_CLAMP;
        s.MaxLOD = D3D11_FLOAT32_MAX;
        s.ComparisonFunc = D3D11_COMPARISON_NEVER;
        if (FAILED(ID3D11Device_CreateSamplerState(gd, &s, &smp[si]))) { smp[si] = NULL; return &g_smp[si]; }
        made[si] = g_cfg.aniso;
    }
    return &smp[si];
}

static int g_hdr_chain;             // the swap chain was made for HDR (16 bit float)
static const Cmd *g_draw_cmd;  // first primitive of the run
static void draw_run(const DS *st, int first, int count) {
    const Pipe *p = &st->P;
    int N = g_gpu_res;
    GRT *rt = rt_get(p->fb & 0x1FFFFFFF, p->fbw ? p->fbw : 512, p->fbfmt);
    int rows = p->sy2 + 1;
    if (rows > 512) rows = 512;
    if (rows > rt->rows) {
        // newly covered rows may hold CPU-written pixels
        if (rt->rows > 0 && rt->sync_id == g_flush_id) rt->sync_id = 0;
        rt->rows = rows;
    }
    MainCB cb;
    memset(&cb, 0, sizeof(cb));
    ID3D11ShaderResourceView *srv = NULL;
    int big = 0;
    int textured = p->tex && !p->clear;
    if (textured) {
        srv = resolve_texture(st, &cb, rt);
        if (!srv) textured = 0;
        // 2D drawing (no perspective): the enlarged picture. Its source pixels sit at the first of the new pixels
        const SV *v0 = &g_draw_cmd->v[0], *v1 = &g_draw_cmd->v[1];
        if (textured && g_cfg.up2d && N > 1 && cb.texr[0] == 0.f && v0->iw == 1.f && v1->iw == 1.f && g_tex_last && g_tex_last->srv == srv &&
            !font_is_text_texture(st->tex.addr, st->tex.bufw, st->tex.w, st->tex.h)) {
            ID3D11ShaderResourceView *bs2 = big_texture(g_tex_last);
            if (bs2) { srv = bs2; big = 1; cb.texs[2] = cb.texs[3] = g_tex_last->up == 4 ? -0.375f : -0.25f; }
        }
    }
    if (rt->sync_id != g_flush_id) { sync_up(rt, 0); rt->sync_id = g_flush_id; }
    GDT *dt = dt_get(p->zb & 0x1FFFFFFF);
    rt_ms(rt);

    // blend, depth and write mask
    int src1 = 0, use_bf = 0, mask = 0;
    ID3D11BlendState *bs;
    ID3D11DepthStencilState *ds;
    if (p->clear) {
        if (p->clear_flags & 1) mask |= D3D11_COLOR_WRITE_ENABLE_RED | D3D11_COLOR_WRITE_ENABLE_GREEN | D3D11_COLOR_WRITE_ENABLE_BLUE;
        if (p->clear_flags & 2) mask |= D3D11_COLOR_WRITE_ENABLE_ALPHA;
        bs = blend_state(0, D3D11_BLEND_ONE, D3D11_BLEND_ZERO, D3D11_BLEND_OP_ADD, mask);
        ds = (p->clear_flags & 4) ? depth_state(1, D3D11_COMPARISON_ALWAYS, 1) : g_ds_off;
    } else {
        if ((p->mask_rgb & 0xFF) != 0xFF) mask |= D3D11_COLOR_WRITE_ENABLE_RED;
        if (((p->mask_rgb >> 8) & 0xFF) != 0xFF) mask |= D3D11_COLOR_WRITE_ENABLE_GREEN;
        if (((p->mask_rgb >> 16) & 0xFF) != 0xFF) mask |= D3D11_COLOR_WRITE_ENABLE_BLUE;
        if (p->mask_a != 0xFF && p->fbfmt != 0) mask |= D3D11_COLOR_WRITE_ENABLE_ALPHA;
        if (p->blend) {
            static const int ops[6] = { D3D11_BLEND_OP_ADD, D3D11_BLEND_OP_SUBTRACT, D3D11_BLEND_OP_REV_SUBTRACT,
                                        D3D11_BLEND_OP_MIN, D3D11_BLEND_OP_MAX, D3D11_BLEND_OP_SUBTRACT };
            int sf = map_factor(p->bsrc, 0, p->fixa, &src1, &use_bf);
            int df = map_factor(p->bdst, 1, p->fixb, &src1, &use_bf);
            bs = blend_state(1, sf, df, ops[p->beq > 5 ? 0 : p->beq], mask);
        } else bs = blend_state(0, D3D11_BLEND_ONE, D3D11_BLEND_ZERO, D3D11_BLEND_OP_ADD, mask);
        static const int funcs[8] = { D3D11_COMPARISON_NEVER, D3D11_COMPARISON_ALWAYS, D3D11_COMPARISON_EQUAL,
                                      D3D11_COMPARISON_NOT_EQUAL, D3D11_COMPARISON_LESS, D3D11_COMPARISON_LESS_EQUAL,
                                      D3D11_COMPARISON_GREATER, D3D11_COMPARISON_GREATER_EQUAL };
        ds = p->ztest ? depth_state(1, funcs[p->zfunc & 7], p->zwrite) : g_ds_off;
    }

    unpack_f(p->envc, cb.envc);
    unpack_f(p->fogcol, cb.fogc);
    unpack_f(p->fixa | 0xFF000000u, cb.fixa);
    cb.f0[0] = textured; cb.f0[1] = p->texfunc; cb.f0[2] = p->texalpha; cb.f0[3] = p->dbl;
    cb.f1[0] = p->fog && !p->clear; cb.f1[1] = p->atest && !p->clear; cb.f1[2] = p->afunc; cb.f1[3] = p->clear;
    cb.f2[0] = p->aref; cb.f2[1] = p->amask; cb.f2[2] = src1;
    cb.f2[3] = textured && g_cfg.sharp && N > 1 && st->tex.fmt == 4 && cb.texr[0] == 0.f &&
               font_is_text_texture(st->tex.addr, st->tex.bufw, st->tex.w, st->tex.h);
    if (g_hdr_chain && !p->clear && !(g_draw_cmd->v[0].iw == 1.f && g_draw_cmd->v[1].iw == 1.f)) cb.f2[3] |= 2;
    cb.vp[2] = 0.35f * g_cfg.hdr_boost / 100.f;
    cb.vp[0] = 2.f / 512.f; cb.vp[1] = 2.f / 512.f;
    D3D11_MAPPED_SUBRESOURCE ms;
    if (SUCCEEDED(ID3D11DeviceContext_Map(gx, (ID3D11Resource *)g_cb, 0, D3D11_MAP_WRITE_DISCARD, 0, &ms))) {
        memcpy(ms.pData, &cb, sizeof(cb));
        ID3D11DeviceContext_Unmap(gx, (ID3D11Resource *)g_cb, 0);
    }

    ID3D11ShaderResourceView *none = NULL;
    ID3D11DeviceContext_PSSetShaderResources(gx, 0, 1, &none);
    ID3D11DeviceContext_OMSetRenderTargets(gx, 1, rt->ms ? &rt->msrtv : &rt->rtv, dt->dsv);
    D3D11_VIEWPORT vp = { 0, 0, (float)(512 * N), (float)(512 * N), 0, 1 };
    D3D11_RECT sc = { p->sx1 * N, p->sy1 * N, (p->sx2 + 1) * N, (p->sy2 + 1) * N };
    UINT stride = sizeof(GV), off = 0;
    ID3D11DeviceContext_RSSetViewports(gx, 1, &vp);
    ID3D11DeviceContext_RSSetScissorRects(gx, 1, &sc);
    ID3D11DeviceContext_RSSetState(gx, g_rs_scissor);
    ID3D11DeviceContext_IASetInputLayout(gx, g_il_main);
    ID3D11DeviceContext_IASetVertexBuffers(gx, 0, 1, &g_vb, &stride, &off);
    ID3D11DeviceContext_IASetPrimitiveTopology(gx, D3D11_PRIMITIVE_TOPOLOGY_TRIANGLELIST);
    ID3D11DeviceContext_VSSetShader(gx, g_vs_main, NULL, 0);
    ID3D11DeviceContext_PSSetShader(gx, g_ps_main, NULL, 0);
    ID3D11DeviceContext_VSSetConstantBuffers(gx, 0, 1, &g_cb);
    ID3D11DeviceContext_PSSetConstantBuffers(gx, 0, 1, &g_cb);
    if (textured) {
        int si = (st->linear || big ? 1 : 0) | (st->wrap_u ? 0 : 2) | (st->wrap_v ? 0 : 4);
        ID3D11DeviceContext_PSSetShaderResources(gx, 0, 1, &srv);
        ID3D11DeviceContext_PSSetSamplers(gx, 0, 1, st->linear && g_cfg.aniso ? aniso_sampler(si) : &g_smp[si]);
    }
    float bf[4];
    unpack_f(p->fixb | 0xFF000000u, bf);
    ID3D11DeviceContext_OMSetBlendState(gx, bs, bf, 0xFFFFFFFF);
    ID3D11DeviceContext_OMSetDepthStencilState(gx, ds, 0);
    ID3D11DeviceContext_Draw(gx, (UINT)count, (UINT)first);
    if (rt->ms) rt->ss_valid = 0;
    rt->gpu_dirty = 1;
    (void)use_bf;
}

static void gpu_flush(void) {
    static int msaa_seen = -1;
    if (msaa_seen < 0 && g_gpu_res_req == g_gpu_res) g_ms = ms_wanted();
    if (g_gpu_res_req != g_gpu_res || (msaa_seen >= 0 && msaa_seen != g_cfg.msaa)) gpu_reset_targets();
    msaa_seen = g_cfg.msaa;
    g_flush_id++;
    D3D11_MAPPED_SUBRESOURCE ms;
    if (FAILED(ID3D11DeviceContext_Map(gx, (ID3D11Resource *)g_vb, 0, D3D11_MAP_WRITE_DISCARD, 0, &ms))) return;
    GV *v = (GV *)ms.pData;
    int nv = 0;
    for (int i = 0; i < g_ncmds; i++) {
        g_cmd_first[i] = nv;
        g_cmd_count[i] = emit_cmd(&g_cmds[i], v + nv);
        nv += g_cmd_count[i];
    }
    ID3D11DeviceContext_Unmap(gx, (ID3D11Resource *)g_vb, 0);
    for (int i = 0; i < g_ncmds;) {
        int st = g_cmds[i].state, j = i, cnt = 0;
        while (j < g_ncmds && g_cmds[j].state == st) cnt += g_cmd_count[j++];
        g_draw_cmd = &g_cmds[i];
        if (cnt) draw_run(&g_states[st], g_cmd_first[i], cnt);
        i = j;
    }
}

// block transfer: returns 1 when it was done on the GPU (render target to render target)
static int gpu_block_transfer(uint32_t src, uint32_t dst, uint32_t sw, uint32_t dw, uint32_t sx, uint32_t sy,
                              uint32_t dx, uint32_t dy, uint32_t w, uint32_t h, uint32_t bpp) {
    uint32_t sa = (src + (sy * sw + sx) * bpp) & 0x1FFFFFFF, da = (dst + (dy * dw + dx) * bpp) & 0x1FFFFFFF;
    GRT *s = rt_containing(sa), *d = rt_containing(da);
    if (s && d && (uint32_t)tbpp(s->fmt) == bpp && (uint32_t)tbpp(d->fmt) == bpp && sw == s->fbw && dw == d->fbw) {
        int N = g_gpu_res;
        if (s->sync_id != g_flush_id) { sync_up(s, 0); s->sync_id = g_flush_id; }
        if (d->sync_id != g_flush_id) { sync_up(d, 0); d->sync_id = g_flush_id; }
        rt_ss(s);
        rt_ss(d);
        d->ms_valid = 0;
        uint32_t so = sa - s->base, doff = da - d->base, srow = s->fbw * bpp, drow = d->fbw * bpp;
        uint32_t px = (so % srow) / bpp, py = so / srow, qx = (doff % drow) / bpp, qy = doff / drow;
        if (px + w > 512) w = 512 - px;
        if (qx + w > 512) w = 512 - qx;
        if (py + h > 512) h = 512 - py;
        if (qy + h > 512) h = 512 - qy;
        D3D11_BOX box = { px * N, py * N, 0, (px + w) * N, (py + h) * N, 1 };
        ID3D11Texture2D *from = s->tex;
        if (s == d) {
            if (!g_copy_tex) {
                int dim = 512 * N;
                if (!make_tex(dim, dim, g_rtfmt, D3D11_BIND_SHADER_RESOURCE, D3D11_USAGE_DEFAULT, 0,
                              &g_copy_tex, &g_copy_srv, NULL))
                    return 0;
            }
            ID3D11DeviceContext_CopyResource(gx, (ID3D11Resource *)g_copy_tex, (ID3D11Resource *)s->tex);
            from = g_copy_tex;
        }
        ID3D11DeviceContext_CopySubresourceRegion(gx, (ID3D11Resource *)d->tex, 0, qx * N, qy * N, 0, (ID3D11Resource *)from, 0, &box);
        if ((int)(qy + h) > d->rows) d->rows = (int)(qy + h);
        d->gpu_dirty = 1;
        return 1;
    }
    if (s) gpu_download(s);
    if (d) gpu_download(d);  // the CPU copy then overwrites part of an up-to-date picture
    return 0;
}

// ---------------------------------------------------------------- presentation

static void bb_create(void) {
    ID3D11Texture2D *bb = NULL;
    if (SUCCEEDED(IDXGISwapChain_GetBuffer(gsw, 0, &IID_ID3D11Texture2D, (void **)&bb))) {
        ID3D11Device_CreateRenderTargetView(gd, (ID3D11Resource *)bb, NULL, &g_bb_rtv);
        D3D11_TEXTURE2D_DESC d;
        ID3D11Texture2D_GetDesc(bb, &d);
        g_bb_w = (int)d.Width; g_bb_h = (int)d.Height;
        REL(bb);
    }
}

void gpu_resize(int cw, int ch) {
    if (!g_gpu || cw <= 0 || ch <= 0 || (cw == g_bb_w && ch == g_bb_h)) return;
    ID3D11DeviceContext_OMSetRenderTargets(gx, 0, NULL, NULL);
    REL(g_bb_rtv);
    IDXGISwapChain_ResizeBuffers(gsw, 0, (UINT)cw, (UINT)ch, DXGI_FORMAT_UNKNOWN, 0);
    bb_create();
}

int gpu_res(void) { return g_gpu_res; }

// picture source for a displayed PSP framebuffer: render target, or VRAM uploaded
static ID3D11ShaderResourceView *display_source(uint32_t fb, int stride, int fmt, float *uw, float *vh, int *n) {
    fb &= 0x1FFFFFFF;
    GRT *r = NULL;
    for (int i = 0; i < MAX_GRT; i++)
        if (g_rt[i].used && g_rt[i].base == fb && g_rt[i].fbw == (uint32_t)stride && g_rt[i].fmt == fmt) { r = &g_rt[i]; break; }
    *uw = 480.f / 512.f;
    *vh = 272.f / 512.f;
    if (r) {
        if (g_gpu_res_req != g_gpu_res) gpu_reset_targets();
        if (r->used) {
            sync_up(r, 272);
            rt_ss(r);
            *n = g_gpu_res;
            return r->srv;
        }
    }
    upload_rows(fb, (uint32_t)stride, fmt, 0, 271);
    *n = 1;
    return g_upload_srv;
}

void gpu_set_overlay(const uint32_t *bgrx, int w, int h) {
    if (!bgrx) { g_ovl_on = 0; return; }
    if (w != g_ovl_w || h != g_ovl_h) {
        REL(g_ovl_srv); REL(g_ovl_tex);
        if (!make_tex(w, h, DXGI_FORMAT_B8G8R8A8_UNORM, D3D11_BIND_SHADER_RESOURCE, D3D11_USAGE_DEFAULT, 0, &g_ovl_tex, &g_ovl_srv, NULL)) return;
        g_ovl_w = w; g_ovl_h = h;
    }
    ID3D11DeviceContext_UpdateSubresource(gx, (ID3D11Resource *)g_ovl_tex, 0, NULL, bgrx, (UINT)w * 4, 0);
    g_ovl_on = 1;
}

// the sign of the character select (with alpha), at x,y of the picture
static ID3D11Texture2D *g_ban_tex;
static ID3D11ShaderResourceView *g_ban_srv;
static int g_ban_w, g_ban_h, g_ban_x, g_ban_y, g_ban_on;
void gpu_set_banner(const uint32_t *bgra, int w, int h, int x, int y) {
    g_ban_on = 0;
    if (!bgra) return;
    if (w != g_ban_w || h != g_ban_h) {
        REL(g_ban_srv); REL(g_ban_tex);
        g_ban_w = 0;
        if (!make_tex(w, h, DXGI_FORMAT_B8G8R8A8_UNORM, D3D11_BIND_SHADER_RESOURCE, D3D11_USAGE_DEFAULT, 0, &g_ban_tex, &g_ban_srv, NULL)) return;
        g_ban_w = w; g_ban_h = h;
    }
    ID3D11DeviceContext_UpdateSubresource(gx, (ID3D11Resource *)g_ban_tex, 0, NULL, bgra, (UINT)w * 4, 0);
    g_ban_x = x; g_ban_y = y;
    g_ban_on = 1;
}

// the finished picture with smoothed edges (FXAA), in a texture of its own
static ID3D11ShaderResourceView *fxaa_pass(ID3D11ShaderResourceView *src, int n) {
    int dim = 512 * n;
    if (g_fx_dim != dim) {
        REL(g_fx_srv); REL(g_fx_rtv); REL(g_fx_tex);
        g_fx_dim = 0;
        if (!make_tex(dim, dim, g_rtfmt, D3D11_BIND_SHADER_RESOURCE | D3D11_BIND_RENDER_TARGET, D3D11_USAGE_DEFAULT, 0,
                      &g_fx_tex, &g_fx_srv, &g_fx_rtv)) return src;
        g_fx_dim = dim;
    }
    quad_draw(g_fx_rtv, dim, dim, g_ps_fxaa, src, 1, g_bs_opaque, -1, 1, 1, -1, 0, 0, 1, 1, 1, 0);
    return g_fx_srv;
}

#include "framegen.inc"

// ---------------------------------------------------------------- HDR and colour settings

static float g_hdr_max = 600;
static HWND g_hdr_wnd;
// is the screen with the window in HDR mode? Asked every 2 seconds
static int hdr_on(void) {
    static DWORD asked;
    static int on;
    if (!g_hdr_chain) return 0;
    if (asked && GetTickCount() - asked < 2000) return on;
    asked = GetTickCount();
    on = 0;
    typedef HRESULT(WINAPI * pCF)(REFIID, void **);
    static pCF cf;
    if (!cf) cf = (pCF)GetProcAddress(LoadLibraryA("dxgi.dll"), "CreateDXGIFactory1");
    IDXGIFactory1 *f = NULL;
    IDXGIAdapter1 *a = NULL;
    IDXGIOutput *o = NULL;
    HMONITOR mon = MonitorFromWindow(g_hdr_wnd, MONITOR_DEFAULTTOPRIMARY);
    if (!cf || FAILED(cf(&IID_IDXGIFactory1, (void **)&f))) return 0;
    for (UINT i = 0; IDXGIFactory1_EnumAdapters1(f, i, &a) == S_OK; i++) {
        for (UINT k = 0; IDXGIAdapter1_EnumOutputs(a, k, &o) == S_OK; k++) {
            IDXGIOutput6 *o6 = NULL;
            DXGI_OUTPUT_DESC1 d;
            if (SUCCEEDED(IDXGIOutput_QueryInterface(o, &IID_IDXGIOutput6, (void **)&o6)) && SUCCEEDED(IDXGIOutput6_GetDesc1(o6, &d)) &&
                d.Monitor == mon && d.ColorSpace == DXGI_COLOR_SPACE_RGB_FULL_G2084_NONE_P2020) {
                on = 1;
                if (d.MaxLuminance > 100) g_hdr_max = d.MaxLuminance;
            }
            REL(o6); REL(o);
        }
        REL(a);
    }
    REL(f);
    return on;
}
// the brightness Windows shows normal (not HDR) programs with on this screen, in nits
static float sdr_white(void) {
    static DWORD asked;
    static float nits = 200;
    if (asked && GetTickCount() - asked < 2000) return nits;
    asked = GetTickCount();
    MONITORINFOEXW mi;
    mi.cbSize = sizeof(mi);
    UINT32 np = 0, nm = 0;
    if (!GetMonitorInfoW(MonitorFromWindow(g_hdr_wnd, MONITOR_DEFAULTTOPRIMARY), (MONITORINFO *)&mi) ||
        GetDisplayConfigBufferSizes(QDC_ONLY_ACTIVE_PATHS, &np, &nm)) return nits;
    DISPLAYCONFIG_PATH_INFO *paths = calloc(np ? np : 1, sizeof(*paths));
    DISPLAYCONFIG_MODE_INFO *modes = calloc(nm ? nm : 1, sizeof(*modes));
    if (paths && modes && !QueryDisplayConfig(QDC_ONLY_ACTIVE_PATHS, &np, paths, &nm, modes, NULL))
        for (UINT32 i = 0; i < np; i++) {
            DISPLAYCONFIG_SOURCE_DEVICE_NAME src = { 0 };
            src.header.type = DISPLAYCONFIG_DEVICE_INFO_GET_SOURCE_NAME;
            src.header.size = sizeof(src);
            src.header.adapterId = paths[i].sourceInfo.adapterId;
            src.header.id = paths[i].sourceInfo.id;
            if (DisplayConfigGetDeviceInfo(&src.header) || wcscmp(src.viewGdiDeviceName, mi.szDevice)) continue;
            struct { DISPLAYCONFIG_DEVICE_INFO_HEADER header; ULONG level; } w = { 0 };
            w.header.type = (DISPLAYCONFIG_DEVICE_INFO_TYPE)11;  // SDR white level, 1000 = 80 nits
            w.header.size = sizeof(w);
            w.header.adapterId = paths[i].targetInfo.adapterId;
            w.header.id = paths[i].targetInfo.id;
            if (!DisplayConfigGetDeviceInfo(&w.header) && w.level) nits = w.level * 80.f / 1000.f;
        }
    free(paths);
    free(modes);
    return nits;
}
float gpu_hdr_white(void) { return g_cfg.hdr_white ? (float)g_cfg.hdr_white : sdr_white(); }
int gpu_hdr_state(void) {
    if (g_cfg.hdr != g_hdr_chain) return 3;
    return !g_cfg.hdr ? 0 : hdr_on() ? 1 : 2;
}
// --debug: every 5 seconds the brightness of the picture that goes to the screen
static float half_f(uint16_t h) {
    int e = (h >> 10) & 31, m = h & 1023;
    float v = e ? ldexpf(1.f + m / 1024.f, e - 15) : ldexpf(m / 1024.f, -14);
    return h & 0x8000 ? -v : v;
}
static void hdr_measure(void) {
    static DWORD last;
    if (GetTickCount() - last < 5000) return;
    last = GetTickCount();
    ID3D11Texture2D *bb = NULL, *st = NULL;
    D3D11_TEXTURE2D_DESC d;
    D3D11_MAPPED_SUBRESOURCE ms;
    if (FAILED(IDXGISwapChain_GetBuffer(gsw, 0, &IID_ID3D11Texture2D, (void **)&bb))) return;
    ID3D11Texture2D_GetDesc(bb, &d);
    d.Usage = D3D11_USAGE_STAGING; d.BindFlags = 0; d.CPUAccessFlags = D3D11_CPU_ACCESS_READ; d.MiscFlags = 0;
    if (SUCCEEDED(ID3D11Device_CreateTexture2D(gd, &d, NULL, &st))) {
        ID3D11DeviceContext_CopyResource(gx, (ID3D11Resource *)st, (ID3D11Resource *)bb);
        if (SUCCEEDED(ID3D11DeviceContext_Map(gx, (ID3D11Resource *)st, 0, D3D11_MAP_READ, 0, &ms))) {
            float mx = 0;
            double sum = 0;
            size_t cnt = 0, over = 0;
            for (UINT y = 0; y < d.Height; y += 4)
                for (UINT x = 0; x < d.Width; x += 4) {
                    const uint16_t *q = (const uint16_t *)((const uint8_t *)ms.pData + (size_t)y * ms.RowPitch) + x * 4;
                    float l = 0.2126f * half_f(q[0]) + 0.7152f * half_f(q[1]) + 0.0722f * half_f(q[2]);
                    if (l > mx) mx = l;
                    sum += l;
                    cnt++;
                    if (l * 80 > gpu_hdr_white() * 1.02f) over++;
                }
            log_msg("hdr: screen in HDR mode %d (up to %.0f nits), white %.0f, picture: brightest %.0f nits, average %.0f, %.1f%% brighter than white",
                    hdr_on(), g_hdr_max, gpu_hdr_white(), mx * 80, sum / cnt * 80, over * 100.0 / cnt);
            ID3D11DeviceContext_Unmap(gx, (ID3D11Resource *)st, 0);
        }
    }
    REL(st); REL(bb);
}
// colours = 0: menu and texts, which stay as they are
static void out_begin(int colours) {
    memset(g_out_cb, 0, sizeof(g_out_cb));
    g_out_cb[0] = g_out_cb[1] = g_out_cb[2] = 1.f;
    if (colours) { g_out_cb[0] = g_cfg.bright / 100.f; g_out_cb[1] = g_cfg.contrast / 100.f; g_out_cb[2] = g_cfg.satur / 100.f; }
    g_out_cb[4] = 1.f;
    if (g_hdr_chain) {  // linear output: without HDR mode 1.0 is the screen's white
        int on = hdr_on();
        g_out_cb[4] = 2.f;
        g_out_cb[5] = on ? gpu_hdr_white() / 80.f : 1.f;
        g_out_cb[6] = on ? g_hdr_max / 80.f : 1.f;
                g_out_cb[8] = on ? g_cfg.hdr_gamut / 100.f : 0.f;
    }
}
static void out_end(void) { memset(g_out_cb, 0, sizeof(g_out_cb)); g_out_glow = NULL; }

static ID3D11Texture2D *g_gl_tex[2];
static ID3D11ShaderResourceView *g_gl_srv[2];
static ID3D11RenderTargetView *g_gl_rtv[2];
static ID3D11ShaderResourceView *glow_pass(ID3D11ShaderResourceView *src, int n) {
    for (int i = 0; i < 2; i++)
        if (!g_gl_tex[i] && !make_tex(256, 256, DXGI_FORMAT_R8G8B8A8_UNORM, D3D11_BIND_SHADER_RESOURCE | D3D11_BIND_RENDER_TARGET,
                                      D3D11_USAGE_DEFAULT, 0, &g_gl_tex[i], &g_gl_srv[i], &g_gl_rtv[i])) return NULL;
    quad_draw(g_gl_rtv[0], 256, 256, g_ps_bright, src, 1, g_bs_opaque, -1, 1, 1, -1, 0, 0, 1, 1, 1, (float)n * 0.6f);
    for (int k = 0; k < 2; k++) {
        quad_draw(g_gl_rtv[1], 256, 256, g_ps_blur, g_gl_srv[0], 1, g_bs_opaque, -1, 1, 1, -1, 0, 0, 1, 1, 1, 1);
        quad_draw(g_gl_rtv[0], 256, 256, g_ps_blur, g_gl_srv[1], 1, g_bs_opaque, -1, 1, 1, -1, 0, 0, 1, 1, 1, -1);
    }
    return g_gl_srv[0];
}

int g_gpu_cover;
// draws the PSP picture into the window rectangle (x,y,w,h) and presents
void gpu_present(uint32_t fb, int stride, int fmt, int x, int y, int w, int h, int filter) {
    if (!g_bb_rtv) return;
    float uw, vh;
    int n;
    int fg = g_cfg.framegen && !g_gpu_novsync && fg_load(), full = 0;
    ID3D11ShaderResourceView *src = NULL;
    if (fg && g_fg_active && !g_fg_flip) { n = g_fg_w / 480; uw = vh = 1.f; }  // everything needed is already there
    else src = display_source(fb, stride, fmt, &uw, &vh, &n);
    if (g_cfg.fxaa && (!fg || g_fg_flip)) src = fxaa_pass(src, n);
    if (fg) {
        // generated pictures first, spread over the time until the next game picture, the game's own one last
        if (g_fg_flip) {
            double t = fg_now(), dt = t - g_fg_last_flip;
            g_fg_last_flip = t;
            if (dt > 25 && dt < 50) g_fg_period += (dt - g_fg_period) * 0.1;
            fg_promote(1);
            g_fg_active = fg_submit(src, n);
        }
        g_fg_flip = 0;
        fg_promote(0);
        if (g_fg_active) {
            if (!fg_time()) return;  // the next picture is not due yet
            // pictures whose time has passed are left out
            while (g_fg_next < g_fg_n && fg_now() >= g_fg_t0 + g_fg_next * g_fg_period / g_fg_n) g_fg_next++;
            full = 1;
            uw = vh = 1.f;
            if (g_fg_next < g_fg_n) { fg_generate((float)g_fg_next / g_fg_n); src = fg_out.s; }
            else src = fg_in[g_fg_fc % 3].s;
        }
        g_fg_next++;
        g_fg_shown++;
    } else { g_fg_have = 0; g_fg_active = 0; g_fg_wait = 0; }
    g_fg_pending = 0;
    g_fg_flip = 0;
    static int shown_gen, gen0;
    static uint64_t t_log;
    shown_gen++;
    if (g_debug && fg && kernel_time_us() - t_log > 5000000) {
        log_msg("framegen: %d pictures shown, %d generated, %d cuts so far", shown_gen, g_fg_gen - gen0, g_fg_cuts);
        t_log = kernel_time_us(); shown_gen = 0; gen0 = g_fg_gen;
    }
    float black[4] = { 0, 0, 0, 1 };
    ID3D11DeviceContext_ClearRenderTargetView(gx, g_bb_rtv, black);
    float x0 = x * 2.f / g_bb_w - 1.f, x1 = (x + w) * 2.f / g_bb_w - 1.f;
    float y0 = 1.f - y * 2.f / g_bb_h, y1 = 1.f - (y + h) * 2.f / g_bb_h;
    int same = w == 480 * n && h == 272 * n;
    if (g_hdr_chain && full) g_out_cb[9] = 1.f;
    ID3D11ShaderResourceView *glow = g_cfg.bloom ? glow_pass(src, n) : NULL;
    out_begin(1);
    if (glow) { g_out_glow = glow; g_out_cb[3] = g_cfg.bloom / 100.f; }
    if (g_hdr_chain && full) g_out_cb[9] = 1.f;
    int up = filter == 2 && (w > 480 * n || h > 272 * n);
    if (!g_gpu_cover) quad_draw(g_bb_rtv, g_bb_w, g_bb_h, up ? g_ps_up : g_ps_quad, src, filter && !same, g_bs_opaque, x0, y0, x1, y1, 0, 0, uw, vh, 1, up ? (full ? -0.6f : 0.6f) : 0);
    out_begin(0);
    g_out_glow = NULL;
    if (g_ban_on) {
        float ox0 = (x + g_ban_x) * 2.f / g_bb_w - 1.f, ox1 = (x + g_ban_x + g_ban_w) * 2.f / g_bb_w - 1.f;
        float oy0 = 1.f - (y + g_ban_y) * 2.f / g_bb_h, oy1 = 1.f - (y + g_ban_y + g_ban_h) * 2.f / g_bb_h;
        quad_draw(g_bb_rtv, g_bb_w, g_bb_h, g_ps_quad, g_ban_srv, 0, g_bs_alpha, ox0, oy0, ox1, oy1, 0, 0, 1, 1, -1, 0);
    }
    if (g_ovl_on) {
        int m = h / 40 > 4 ? h / 40 : 4;
        float ox0 = (x + m) * 2.f / g_bb_w - 1.f, ox1 = (x + m + g_ovl_w) * 2.f / g_bb_w - 1.f;
        float oy0 = 1.f - (y + m) * 2.f / g_bb_h, oy1 = 1.f - (y + m + g_ovl_h) * 2.f / g_bb_h;
        quad_draw(g_bb_rtv, g_bb_w, g_bb_h, g_ps_quad, g_ovl_srv, 0, g_bs_alpha, ox0, oy0, ox1, oy1, 0, 0, 1, 1, 0.7f, 0);
    }
    out_end();
    if (g_debug && g_hdr_chain) hdr_measure();
    IDXGISwapChain_Present(gsw, g_cfg.vsync && !g_gpu_novsync ? 1 : 0, 0);
    g_gpu_frame++;
}
int g_gpu_novsync;
void gpu_skip_present(void) { ID3D11DeviceContext_Flush(gx); g_gpu_frame++; }

// whole window picture from the CPU (settings menu)
void gpu_present_image(const uint32_t *bgrx, int w, int h) {
    if (!g_bb_rtv || w <= 0 || h <= 0) return;
    if (w != g_img_w || h != g_img_h) {
        REL(g_img_srv); REL(g_img_tex);
        if (!make_tex(w, h, DXGI_FORMAT_B8G8R8A8_UNORM, D3D11_BIND_SHADER_RESOURCE, D3D11_USAGE_DEFAULT, 0, &g_img_tex, &g_img_srv, NULL)) return;
        g_img_w = w; g_img_h = h;
    }
    ID3D11DeviceContext_UpdateSubresource(gx, (ID3D11Resource *)g_img_tex, 0, NULL, bgrx, (UINT)w * 4, 0);
    out_begin(0);
    quad_draw(g_bb_rtv, g_bb_w, g_bb_h, g_ps_quad, g_img_srv, 0, g_bs_opaque, -1, 1, 1, -1, 0, 0, 1, 1, 1, 0);
    out_end();
    IDXGISwapChain_Present(gsw, 0, 0);
}

// displayed picture at internal resolution as 0x00RRGGBB (menu background, screenshots); returns N
int gpu_read_display(uint32_t fb, int stride, int fmt, uint32_t *dst) {
    float uw, vh;
    int n;
    ID3D11ShaderResourceView *srv = display_source(fb, stride, fmt, &uw, &vh, &n);
    ID3D11Resource *res = NULL;
    ID3D11Texture2D *conv = NULL;
    ID3D11ShaderResourceView *csrv = NULL;
    ID3D11RenderTargetView *crtv = NULL;
    if (g_rtfmt != DXGI_FORMAT_R8G8B8A8_UNORM && srv != g_upload_srv &&  // HDR: an ordinary copy for the menu and screenshots
        make_tex(512 * n, 512 * n, DXGI_FORMAT_R8G8B8A8_UNORM, D3D11_BIND_SHADER_RESOURCE | D3D11_BIND_RENDER_TARGET, D3D11_USAGE_DEFAULT, 0, &conv, &csrv, &crtv)) {
        quad_draw(crtv, 512 * n, 512 * n, g_ps_quad, srv, 0, g_bs_opaque, -1, 1, 1, -1, 0, 0, 1, 1, 1, 0);
        srv = csrv;
    }
    ID3D11ShaderResourceView_GetResource(srv, &res);
    ensure_stage();
    D3D11_BOX box = { 0, 0, 0, (UINT)(480 * n), (UINT)(272 * n), 1 };
    ID3D11DeviceContext_CopySubresourceRegion(gx, (ID3D11Resource *)g_stage_tex, 0, 0, 0, 0, res, 0, &box);
    REL(res); REL(crtv); REL(csrv); REL(conv);
    D3D11_MAPPED_SUBRESOURCE ms;
    if (FAILED(ID3D11DeviceContext_Map(gx, (ID3D11Resource *)g_stage_tex, 0, D3D11_MAP_READ, 0, &ms))) return 0;
    for (int y = 0; y < 272 * n; y++) {
        const uint32_t *s = (const uint32_t *)((const uint8_t *)ms.pData + (size_t)y * ms.RowPitch);
        for (int x = 0; x < 480 * n; x++) dst[y * 480 * n + x] = to_bgrx(s[x]);
    }
    ID3D11DeviceContext_Unmap(gx, (ID3D11Resource *)g_stage_tex, 0);
    return n;
}

// ---------------------------------------------------------------- start-up

int render_gpu_init(void *hwnd) {
    HMODULE dc = LoadLibraryA("d3dcompiler_47.dll");
    if (dc) p_D3DCompile = (pD3DCompile)GetProcAddress(dc, "D3DCompile");
    if (!p_D3DCompile) { log_msg("gpu: d3dcompiler_47.dll missing - software renderer"); return 0; }
    DXGI_SWAP_CHAIN_DESC sd = { 0 };
    sd.BufferDesc.Format = DXGI_FORMAT_R8G8B8A8_UNORM;
    sd.BufferUsage = DXGI_USAGE_RENDER_TARGET_OUTPUT;
    sd.BufferCount = 1;
    sd.OutputWindow = (HWND)hwnd;
    sd.Windowed = TRUE;
    sd.SwapEffect = DXGI_SWAP_EFFECT_DISCARD;
    sd.SampleDesc.Count = 1;
    g_hdr_wnd = (HWND)hwnd;
    if (g_cfg.hdr) {  // linear 16 bit output, needs the newer presentation model
        sd.BufferDesc.Format = DXGI_FORMAT_R16G16B16A16_FLOAT;
        sd.BufferCount = 2;
        sd.SwapEffect = DXGI_SWAP_EFFECT_FLIP_DISCARD;
        g_hdr_chain = 1;
        g_rtfmt = DXGI_FORMAT_R16G16B16A16_FLOAT;
    }
    D3D_FEATURE_LEVEL fl[] = { D3D_FEATURE_LEVEL_11_0, D3D_FEATURE_LEVEL_10_1, D3D_FEATURE_LEVEL_10_0 }, got;
    HRESULT hr = D3D11CreateDeviceAndSwapChain(NULL, D3D_DRIVER_TYPE_HARDWARE, NULL, 0, fl, 3, D3D11_SDK_VERSION, &sd,
                                               &gsw, &gd, &got, &gx);
    if (FAILED(hr) && g_hdr_chain) {
        g_hdr_chain = 0;
        g_rtfmt = DXGI_FORMAT_R8G8B8A8_UNORM;
        sd.BufferDesc.Format = DXGI_FORMAT_R8G8B8A8_UNORM;
        sd.BufferCount = 1;
        sd.SwapEffect = DXGI_SWAP_EFFECT_DISCARD;
        log_msg("gpu: no HDR output possible (%08lX)", (unsigned long)hr);
        hr = D3D11CreateDeviceAndSwapChain(NULL, D3D_DRIVER_TYPE_HARDWARE, NULL, 0, fl, 3, D3D11_SDK_VERSION, &sd, &gsw, &gd, &got, &gx);
    }
    if (FAILED(hr)) { log_msg("gpu: D3D11CreateDeviceAndSwapChain failed (%08lX) - software renderer", (unsigned long)hr); return 0; }
    // no automatic Alt+Enter: the window handles fullscreen itself
    IDXGIDevice *dxd = NULL;
    IDXGIAdapter *ad = NULL;
    IDXGIFactory *fac = NULL;
    if (SUCCEEDED(ID3D11Device_QueryInterface(gd, &IID_IDXGIDevice, (void **)&dxd)) && SUCCEEDED(IDXGIDevice_GetAdapter(dxd, &ad))) {
        DXGI_ADAPTER_DESC ade;
        if (SUCCEEDED(IDXGIAdapter_GetDesc(ad, &ade))) {
            char name[128];
            WideCharToMultiByte(CP_UTF8, 0, ade.Description, -1, name, sizeof(name), NULL, NULL);
            log_msg("gpu: Direct3D 11 on %s (feature level %X)", name, (unsigned)got);
        }
        if (SUCCEEDED(IDXGIAdapter_GetParent(ad, &IID_IDXGIFactory, (void **)&fac))) IDXGIFactory_MakeWindowAssociation(fac, (HWND)hwnd, DXGI_MWA_NO_ALT_ENTER);
    }
    IDXGIDevice1 *dx1 = NULL;  // with vsync: at most one waiting picture, so that input does not lag
    if (SUCCEEDED(ID3D11Device_QueryInterface(gd, &IID_IDXGIDevice1, (void **)&dx1))) IDXGIDevice1_SetMaximumFrameLatency(dx1, 1);
    REL(dx1);
    REL(fac); REL(ad); REL(dxd);
    bb_create();

    const char *vt = got >= D3D_FEATURE_LEVEL_11_0 ? "vs_5_0" : "vs_4_0", *pt = got >= D3D_FEATURE_LEVEL_11_0 ? "ps_5_0" : "ps_4_0";
    ID3DBlob *b_vs = compile(g_hlsl_main, "vs_main", vt), *b_ps = compile(g_hlsl_main, "ps_main", pt);
    ID3DBlob *b_vq = compile(g_hlsl_quad, "vs_quad", vt), *b_pq = compile(g_hlsl_quad, "ps_quad", pt);
    ID3DBlob *b_pd = compile(g_hlsl_quad, "ps_down", pt), *b_pu = compile(g_hlsl_quad, "ps_up", pt), *b_pf = compile(g_hlsl_quad, "ps_fxaa", pt);
    static const char *xn[4] = { "ps_bright", "ps_blur", "ps_up2", "ps_enc" };
    ID3D11PixelShader **xs[4] = { &g_ps_bright, &g_ps_blur, &g_ps_up2, &g_ps_enc };
    for (int i = 0; i < 4; i++) {
        ID3DBlob *b = compile(g_hlsl_quad, xn[i], pt);
        if (!b) return 0;
        ID3D11Device_CreatePixelShader(gd, ID3D10Blob_GetBufferPointer(b), ID3D10Blob_GetBufferSize(b), NULL, xs[i]);
        REL(b);
    }
    if (!b_vs || !b_ps || !b_vq || !b_pq || !b_pd || !b_pu || !b_pf) return 0;
#define BP(b) ID3D10Blob_GetBufferPointer(b)
#define BS(b) ID3D10Blob_GetBufferSize(b)
    ID3D11Device_CreateVertexShader(gd, BP(b_vs), BS(b_vs), NULL, &g_vs_main);
    ID3D11Device_CreatePixelShader(gd, BP(b_ps), BS(b_ps), NULL, &g_ps_main);
    ID3D11Device_CreateVertexShader(gd, BP(b_vq), BS(b_vq), NULL, &g_vs_quad);
    ID3D11Device_CreatePixelShader(gd, BP(b_pq), BS(b_pq), NULL, &g_ps_quad);
    ID3D11Device_CreatePixelShader(gd, BP(b_pd), BS(b_pd), NULL, &g_ps_down);
    ID3D11Device_CreatePixelShader(gd, BP(b_pu), BS(b_pu), NULL, &g_ps_up);
    ID3D11Device_CreatePixelShader(gd, BP(b_pf), BS(b_pf), NULL, &g_ps_fxaa);
    D3D11_INPUT_ELEMENT_DESC il_main[] = {
        { "POSITION", 0, DXGI_FORMAT_R32G32B32A32_FLOAT, 0, 0, D3D11_INPUT_PER_VERTEX_DATA, 0 },
        { "TEXCOORD", 0, DXGI_FORMAT_R32G32_FLOAT, 0, 16, D3D11_INPUT_PER_VERTEX_DATA, 0 },
        { "COLOR", 0, DXGI_FORMAT_R32G32B32A32_FLOAT, 0, 24, D3D11_INPUT_PER_VERTEX_DATA, 0 },
        { "TEXCOORD", 1, DXGI_FORMAT_R32_FLOAT, 0, 40, D3D11_INPUT_PER_VERTEX_DATA, 0 },
    };
    D3D11_INPUT_ELEMENT_DESC il_quad[] = {
        { "POSITION", 0, DXGI_FORMAT_R32G32_FLOAT, 0, 0, D3D11_INPUT_PER_VERTEX_DATA, 0 },
        { "TEXCOORD", 0, DXGI_FORMAT_R32G32_FLOAT, 0, 8, D3D11_INPUT_PER_VERTEX_DATA, 0 },
    };
    ID3D11Device_CreateInputLayout(gd, il_main, 4, BP(b_vs), BS(b_vs), &g_il_main);
    ID3D11Device_CreateInputLayout(gd, il_quad, 2, BP(b_vq), BS(b_vq), &g_il_quad);
#undef BP
#undef BS
    REL(b_vs); REL(b_ps); REL(b_vq); REL(b_pq); REL(b_pd); REL(b_pu); REL(b_pf);

    D3D11_BUFFER_DESC bd = { 0 };
    bd.Usage = D3D11_USAGE_DYNAMIC; bd.CPUAccessFlags = D3D11_CPU_ACCESS_WRITE;
    bd.BindFlags = D3D11_BIND_VERTEX_BUFFER; bd.ByteWidth = (UINT)(sizeof(GV) * GV_MAX);
    ID3D11Device_CreateBuffer(gd, &bd, NULL, &g_vb);
    bd.ByteWidth = sizeof(QV) * 4;
    ID3D11Device_CreateBuffer(gd, &bd, NULL, &g_vb_quad);
    bd.BindFlags = D3D11_BIND_CONSTANT_BUFFER; bd.ByteWidth = sizeof(MainCB);
    ID3D11Device_CreateBuffer(gd, &bd, NULL, &g_cb);
    bd.ByteWidth = 64;
    ID3D11Device_CreateBuffer(gd, &bd, NULL, &g_cb_quad);

    D3D11_RASTERIZER_DESC rd = { 0 };
    rd.FillMode = D3D11_FILL_SOLID; rd.CullMode = D3D11_CULL_NONE; rd.DepthClipEnable = FALSE; rd.ScissorEnable = TRUE;
    ID3D11Device_CreateRasterizerState(gd, &rd, &g_rs_scissor);
    rd.ScissorEnable = FALSE;
    ID3D11Device_CreateRasterizerState(gd, &rd, &g_rs_plain);
    for (int i = 0; i < 8; i++) {
        D3D11_SAMPLER_DESC s = { 0 };
        s.Filter = (i & 1) ? D3D11_FILTER_MIN_MAG_MIP_LINEAR : D3D11_FILTER_MIN_MAG_MIP_POINT;
        s.AddressU = (i & 2) ? D3D11_TEXTURE_ADDRESS_CLAMP : D3D11_TEXTURE_ADDRESS_WRAP;
        s.AddressV = (i & 4) ? D3D11_TEXTURE_ADDRESS_CLAMP : D3D11_TEXTURE_ADDRESS_WRAP;
        s.AddressW = D3D11_TEXTURE_ADDRESS_CLAMP;
        s.MaxLOD = D3D11_FLOAT32_MAX;
        s.ComparisonFunc = D3D11_COMPARISON_NEVER;
        ID3D11Device_CreateSamplerState(gd, &s, &g_smp[i]);
    }
    D3D11_BLEND_DESC bl = { 0 };
    bl.RenderTarget[0].SrcBlend = D3D11_BLEND_ONE; bl.RenderTarget[0].DestBlend = D3D11_BLEND_ZERO;
    bl.RenderTarget[0].BlendOp = D3D11_BLEND_OP_ADD; bl.RenderTarget[0].SrcBlendAlpha = D3D11_BLEND_ONE;
    bl.RenderTarget[0].DestBlendAlpha = D3D11_BLEND_ZERO; bl.RenderTarget[0].BlendOpAlpha = D3D11_BLEND_OP_ADD;
    bl.RenderTarget[0].RenderTargetWriteMask = D3D11_COLOR_WRITE_ENABLE_ALL;
    ID3D11Device_CreateBlendState(gd, &bl, &g_bs_opaque);
    bl.RenderTarget[0].BlendEnable = TRUE;
    bl.RenderTarget[0].SrcBlend = D3D11_BLEND_SRC_ALPHA; bl.RenderTarget[0].DestBlend = D3D11_BLEND_INV_SRC_ALPHA;
    ID3D11Device_CreateBlendState(gd, &bl, &g_bs_alpha);
    D3D11_DEPTH_STENCIL_DESC dd = { 0 };
    dd.DepthEnable = FALSE; dd.DepthWriteMask = D3D11_DEPTH_WRITE_MASK_ZERO; dd.DepthFunc = D3D11_COMPARISON_ALWAYS;
    ID3D11Device_CreateDepthStencilState(gd, &dd, &g_ds_off);

    if (!make_tex(512, 512, DXGI_FORMAT_R8G8B8A8_UNORM, D3D11_BIND_SHADER_RESOURCE, D3D11_USAGE_DEFAULT, 0, &g_upload_tex, &g_upload_srv, NULL) ||
        !make_tex(512, 512, DXGI_FORMAT_R8G8B8A8_UNORM, D3D11_BIND_SHADER_RESOURCE | D3D11_BIND_RENDER_TARGET, D3D11_USAGE_DEFAULT, 0,
                  &g_native_tex, &g_native_srv, &g_native_rtv))
        return 0;
    g_cmd_first = malloc(sizeof(int) * MAX_CMDS);
    g_cmd_count = malloc(sizeof(int) * MAX_CMDS);
    g_gpu = 1;
    g_res = g_res_req = 1;  // the software shadow buffers are not used
    return 1;
}
