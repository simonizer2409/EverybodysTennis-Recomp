// Generated pictures between two game pictures (30 -> 60 per second), included by render_vk.inc.
// Uses the compute shaders in the user's own copy of Lossless.dll (Lossless Scaling, sold on Steam). The file is
// only read as data: its ready Vulkan shaders are used, or (older versions) its shaders are translated when the game
// starts (dxbc.inc). None of its program code runs, and nothing from it is part of this project. Optional, off by default.
// Steps per game picture: brightness pyramid (255), features (267-270), then motion search from coarse to
// fine (275-279 differences over time, 257/259-262 motion, 257/263-266 and 258/271-274 refinement), picture (256).

#include <stdio.h>
#include <stdarg.h>
#include "dxbc.inc"

typedef struct { VImg v; VkImageView sv; int w, h; } FgIm;  // sv: for reading (one colour only: the others 0)
typedef struct { int off[2]; uint32_t first, first_s, color, hdr; float inv, ts, ui[4]; } FgCB;

int g_fg_flip, g_fg_pending;     // a new game picture arrived / the real picture has yet to be shown
static int g_fg_state;           // 0 not tried, 1 ready, -1 failed
static VkPipeline g_fg_cs[303];
static int g_fg_light;           // the DLL's second set of shaders (its performance mode, 280-302): half as many pictures in between, about half the work
static VkDescriptorSetLayout g_fg_dsl;
static VkPipelineLayout g_fg_pl;
static VkSampler g_fg_smp[2];
static VkDescriptorPool g_fg_pool;
#define FG_SETS 256
typedef struct { int id, n; FgIm *l[16]; VkDescriptorSet s; } FgSet;
static FgSet g_fg_set[FG_SETS];
static int g_fg_nset;
static FgIm fg_in[3], fg_out, fg_black, fg_mip[7], fg_a1[7][2], fg_a2[7][2], fg_a3[7][4], fg_A[7][3][4], fg_b1[2], fg_b2[2], fg_B[6];
static FgIm fg_t1[7][4], fg_t2[7][4], fg_G[7], fg_D1[3], fg_D2[3];
static VkBuffer g_fg_buf;        // the smallest brightness picture, for the processor
static VkDeviceMemory g_fg_mem;
static const uint8_t *g_fg_map;
static uint64_t g_fg_serial;     // the work that fills it
static int g_fg_w, g_fg_h, g_fg_fc, g_fg_newfc, g_fg_wait, g_fg_have;
static float g_fg_inv, g_fg_ts = 0.5f;
int g_fg_rest;                   // no generated pictures for now: the phone cannot keep up
int g_fg_active, g_fg_shown;     // pictures are being generated; pictures shown so far
double g_fg_hz = 60;
static int g_fg_n, g_fg_next;    // pictures per game picture; the next one to show (n = the game's own)
static double g_fg_t0, g_fg_period = 33.37, g_fg_last_flip;  // ms
static int g_fg_gen, g_fg_cuts;  // statistics
static int g_fg_line;            // the pictures are shown evenly, always the same number per second, however the game's own come (fg_line_plan)
static double g_fg_latest;       // the newest stretch starts by then, or the line of pictures falls behind the game
static double g_fg_out;          // ms from one shown picture to the next
static float g_fg_at[17];        // place of each picture between the last two game pictures; 1: the game's own

static double fg_now(void) {
    static LARGE_INTEGER f;
    LARGE_INTEGER n;
    if (!f.QuadPart) QueryPerformanceFrequency(&f);
    QueryPerformanceCounter(&n);
    return (double)n.QuadPart * 1000.0 / (double)f.QuadPart;
}

// ---------------------------------------------------------------- the file

static int fg_exists(const char *p) { FILE *f = fopen(p, "rb"); if (f) fclose(f); return f != NULL; }
// the DLL: chosen in the menu, next to the program, or in the usual Steam folder
int fg_dll_path(char *out, int n) {
    if (g_cfg.fg_dll[0] && fg_exists(g_cfg.fg_dll)) { snprintf(out, (size_t)n, "%s", g_cfg.fg_dll); return 1; }
    snprintf(out, (size_t)n, "%s\\Lossless.dll", io_root());
    if (fg_exists(out)) return 1;
#ifdef __ANDROID__
    return 0;
#else
    snprintf(out, (size_t)n, "C:\\Program Files (x86)\\Steam\\steamapps\\common\\Lossless Scaling\\Lossless.dll");
    return fg_exists(out);
#endif
}
static int g_fg_dead;            // far too slow on this graphics chip or driver: off until the next start
int fg_failed(void) { return g_fg_state < 0 || g_fg_dead; }

typedef struct { const uint8_t *d; size_t n; uint32_t sec; int nsec; uint32_t res; } FgPe;
static uint32_t pe_u(const FgPe *p, size_t o, int bytes) {
    uint32_t v = 0;
    if (o + (size_t)bytes <= p->n) memcpy(&v, p->d + o, (size_t)bytes);
    return v;
}
static size_t pe_off(const FgPe *p, uint32_t rva) {
    for (int i = 0; i < p->nsec; i++) {
        size_t s = p->sec + (size_t)i * 40;
        uint32_t va = pe_u(p, s + 12, 4), raw = pe_u(p, s + 16, 4);
        if (rva >= va && rva - va < raw) return (size_t)pe_u(p, s + 20, 4) + (rva - va);
    }
    return p->n;
}
static uint32_t pe_child(const FgPe *p, uint32_t dir, uint32_t id) {  // entry of a resource directory (id ~0: the first)
    size_t b = p->res + (size_t)dir;
    uint32_t n = pe_u(p, b + 12, 2) + pe_u(p, b + 14, 2);
    for (uint32_t i = 0; i < n && i < 4096; i++) {
        uint32_t name = pe_u(p, b + 16 + (size_t)i * 8, 4);
        if (id == ~0u || name == id) return pe_u(p, b + 20 + (size_t)i * 8, 4);
    }
    return 0;
}
static const uint8_t *pe_resource(const uint8_t *d, size_t n, uint32_t id, size_t *size) {  // data (type 10) with a number
    FgPe p = { d, n, 0, 0, 0 };
    if (n < 64 || d[0] != 'M' || d[1] != 'Z') return NULL;
    size_t pe = pe_u(&p, 60, 4);
    if (pe_u(&p, pe, 4) != 0x4550) return NULL;
    p.nsec = (int)pe_u(&p, pe + 6, 2);
    p.sec = (uint32_t)(pe + 24 + pe_u(&p, pe + 20, 2));
    size_t dirs = pe + 24 + (pe_u(&p, pe + 24, 2) == 0x20B ? 112 : 96);
    size_t res = pe_off(&p, pe_u(&p, dirs + 16, 4));
    if (res >= n) return NULL;
    p.res = (uint32_t)res;
    uint32_t t = pe_child(&p, 0, 10), e = t >> 31 ? pe_child(&p, t & 0x7FFFFFFF, id) : 0;
    if (e >> 31) e = pe_child(&p, e & 0x7FFFFFFF, ~0u);
    if (!e || e >> 31) return NULL;
    size_t o = pe_off(&p, pe_u(&p, res + e, 4)), len = pe_u(&p, res + e + 4, 4);
    if (o >= n || len > n - o) return NULL;
    *size = len;
    return d + o;
}

// Newer versions of the DLL also hold each step as a ready Vulkan shader (SPIR-V): resource id + 98 (id + 49 is a
// 16 bit variant, used where the driver can). These run much faster on some drivers (Turnip) than our own translation. They number
// their inputs differently: constants 0, samplers 16.., textures 32.., outputs 48... This changes them to our layout
// (dxbc.inc), with the constants as push constants. NULL: the shader does not fit, use the translation.
static uint32_t *fg_spirv_fix(const uint8_t *res, size_t len, size_t *bytes) {
    if (len < 20 || len % 4 || len > (1u << 20)) return NULL;
    size_t n = len / 4;
    uint32_t *w = malloc(len), *o = malloc(len);
    if (!w || !o) { free(w); free(o); return NULL; }
    memcpy(w, res, len);
    int ok = w[0] == 0x07230203 && w[1] == 0x00010000;  // SPIR-V 1.0
    uint32_t cb = 0;  // the constants
    for (size_t i = 5; ok && i < n;) {
        uint32_t op = w[i] & 0xFFFF, k = w[i] >> 16;
        if (!k || i + k > n) { ok = 0; break; }
        if (op == 59 && k >= 4 && w[i + 3] == 2) { if (cb) ok = 0; cb = w[i + 2]; }  // OpVariable, Uniform
        if (op == 17 && k == 2 && w[i + 1] != 1 && w[i + 1] != 49 && w[i + 1] != 50 && !(w[i + 1] == 56 && vk_wwf) && !(w[i + 1] == 9 && vk_f16)) ok = 0;  // capabilities
        if (op == 10) ok = 0;  // extensions
        if (op == 11 && (k < 6 || memcmp(&w[i + 2], "GLSL.std.450", 13))) ok = 0;  // only the usual maths set
        i += k;
    }
    size_t m = 5;
    memcpy(o, w, 20);
    for (size_t i = 5; ok && i < n;) {
        uint32_t op = w[i] & 0xFFFF, k = w[i] >> 16;
        int keep = 1;
        if (op == 71 && k == 4 && w[i + 2] == 34) {  // descriptor set
            if (w[i + 3] != 0) ok = 0;
            keep = w[i + 1] != cb;
        } else if (op == 71 && k == 4 && w[i + 2] == 33) {  // binding
            uint32_t b = w[i + 3];
            if (w[i + 1] == cb) keep = 0;
            else if (b >= 48 && b < 48 + 7) w[i + 3] = 12 + b - 48;
            else if (b >= 32 && b < 32 + 12) w[i + 3] = b - 32;
            else if (b >= 16 && b < 16 + 2) w[i + 3] = 20 + b - 16;
            else ok = 0;
        } else if ((op == 32 && k == 4 && w[i + 2] == 2) || (op == 59 && k >= 4 && w[i + 3] == 2)) {
            w[i + (op == 32 ? 2 : 3)] = 9;  // Uniform -> PushConstant
        } else if (op == 59 && k >= 4 && w[i + 3] == 12) ok = 0;  // storage buffers: not in our layout
        if (keep) { memcpy(o + m, w + i, k * 4); m += k; }
        i += k;
    }
    free(w);
    if (!ok) { free(o); return NULL; }
    *bytes = m * 4;
    return o;
}

// ---------------------------------------------------------------- shaders and pictures

static void fg_drop_shaders(void) {
    if (!vkd) return;
    vk_idle();
    for (int i = 0; i < 303; i++) { if (g_fg_cs[i]) p_vkDestroyPipeline(vkd, g_fg_cs[i], NULL); g_fg_cs[i] = 0; }
}
void fg_retry(void) {
    if (g_fg_state > 0) return;   // the shaders are in use and fit
    g_fg_state = 0;
}

static int fg_setup(void) {
    if (g_fg_pl) return 1;
    if (vk_lim.maxPerStageDescriptorStorageImages < 7 || vk_lim.maxDescriptorSetStorageImages < 7 || vk_lim.maxPerStageDescriptorSampledImages < 12 ||
        vk_lim.maxPerStageResources < 21 || vk_lim.maxComputeSharedMemorySize < 4096 ||
        vk_lim.maxComputeWorkGroupInvocations < 1024 || vk_lim.maxComputeWorkGroupSize[0] < 32 || vk_lim.maxComputeWorkGroupSize[1] < 32 || !vk_compute) {
        log_msg("framegen: the graphics chip cannot do it");
        return 0;
    }
    VkDescriptorSetLayoutBinding b[21];
    memset(b, 0, sizeof(b));
    for (uint32_t i = 0; i < 21; i++) {
        b[i].binding = i < 19 ? i : i + 1;  // 0.. pictures to read, 12.. to write, 20.. samplers
        b[i].descriptorType = i < 12 ? VK_DESCRIPTOR_TYPE_SAMPLED_IMAGE : i < 19 ? VK_DESCRIPTOR_TYPE_STORAGE_IMAGE : VK_DESCRIPTOR_TYPE_SAMPLER;
        b[i].descriptorCount = 1;
        b[i].stageFlags = VK_SHADER_STAGE_COMPUTE_BIT;
    }
    VkDescriptorSetLayoutCreateInfo li = { VK_STRUCTURE_TYPE_DESCRIPTOR_SET_LAYOUT_CREATE_INFO };
    li.bindingCount = 21; li.pBindings = b;
    VkPushConstantRange pr = { VK_SHADER_STAGE_COMPUTE_BIT, 0, sizeof(FgCB) };
    VkPipelineLayoutCreateInfo pli = { VK_STRUCTURE_TYPE_PIPELINE_LAYOUT_CREATE_INFO };
    pli.setLayoutCount = 1; pli.pSetLayouts = &g_fg_dsl; pli.pushConstantRangeCount = 1; pli.pPushConstantRanges = &pr;
    VkDescriptorPoolSize ps[3] = { { VK_DESCRIPTOR_TYPE_SAMPLED_IMAGE, 12 * FG_SETS }, { VK_DESCRIPTOR_TYPE_STORAGE_IMAGE, 7 * FG_SETS }, { VK_DESCRIPTOR_TYPE_SAMPLER, 2 * FG_SETS } };
    VkDescriptorPoolCreateInfo ci = { VK_STRUCTURE_TYPE_DESCRIPTOR_POOL_CREATE_INFO };
    ci.maxSets = FG_SETS; ci.poolSizeCount = 3; ci.pPoolSizes = ps;
    for (int i = 0; i < 2; i++) {
        VkSamplerCreateInfo s = { VK_STRUCTURE_TYPE_SAMPLER_CREATE_INFO };
        s.magFilter = s.minFilter = VK_FILTER_LINEAR;
        s.addressModeU = s.addressModeV = s.addressModeW = i ? VK_SAMPLER_ADDRESS_MODE_CLAMP_TO_EDGE : VK_SAMPLER_ADDRESS_MODE_CLAMP_TO_BORDER;
        s.borderColor = VK_BORDER_COLOR_FLOAT_TRANSPARENT_BLACK;
        s.maxLod = 1000.f;
        if (p_vkCreateSampler(vkd, &s, NULL, &g_fg_smp[i]) != VK_SUCCESS) return 0;
    }
    return p_vkCreateDescriptorSetLayout(vkd, &li, NULL, &g_fg_dsl) == VK_SUCCESS &&
           p_vkCreateDescriptorPool(vkd, &ci, NULL, &g_fg_pool) == VK_SUCCESS &&
           p_vkCreatePipelineLayout(vkd, &pli, NULL, &g_fg_pl) == VK_SUCCESS;
}

static int fg_load(void) {
    if (g_fg_state) return g_fg_state > 0;
    char path[MAX_PATH];
    g_fg_state = -1;
    if (!fg_dll_path(path, sizeof(path))) { log_msg("framegen: Lossless.dll not found"); return 0; }
    if (!fg_setup()) return 0;
    double t0 = fg_now();
    fg_drop_shaders();
    uint8_t *d = NULL;
    long n = 0;
    FILE *f = fopen(path, "rb");
    if (f) {
        fseek(f, 0, SEEK_END);
        n = ftell(f);
        rewind(f);
        if (n > 0 && n < (256 << 20) && (d = malloc((size_t)n)) != NULL && fread(d, 1, (size_t)n, f) != (size_t)n) { free(d); d = NULL; }
        fclose(f);
    }
    if (!d) { log_msg("framegen: Lossless.dll cannot be read"); return 0; }
    int ready = 0, half = 0;  // steps that use the DLL's own Vulkan shaders, of them with 16 bit maths
#ifdef __ANDROID__
    g_fg_light = 1;
#endif
#ifdef FG_TEST
    if (getenv("FG_PERF")) g_fg_light = atoi(getenv("FG_PERF"));
#endif
again:
    for (uint32_t k = 0; k < 25; k++) {
        uint32_t id = g_fg_light && k > 1 ? 278 + k : 255 + k;
        VkResult r = VK_ERROR_UNKNOWN;
        for (int v = vk_f16 ? 2 : 1; v >= 0 && r != VK_SUCCESS; v--) {  // the DLL's 16 bit, 32 bit shader, our translation
            int own = v > 0;
            size_t len = 0, bytes = 0;
            uint32_t *spv = NULL;
            if (own) {
                const uint8_t *res = pe_resource(d, (size_t)n, id + (v == 2 ? 49 : 98), &len);
                spv = res ? fg_spirv_fix(res, len, &bytes) : NULL;
            } else {
                uint8_t fmt[8];  // formats of the pictures written: 2 16 bit float, 4 8 bit
                memset(fmt, id == 262 || id == 266 || id == 274 || id == 285 || id == 289 || id == 297 || (id == 256 && g_hdr_chain) ? 2 : 4, sizeof(fmt));
                const uint8_t *res = pe_resource(d, (size_t)n, id, &len);
                uint8_t *copy = res ? malloc(len + 4) : NULL;  // aligned
                if (copy) memcpy(copy, res, len);
                spv = copy ? dxbc_to_spirv(copy, len, fmt, &bytes) : NULL;
                free(copy);
            }
            if (!spv) {
                if (own) log_msg("framegen: step %u: the DLL has no %d bit shader that fits", id, v == 2 ? 16 : 32);
                continue;
            }
            VkShaderModuleCreateInfo mi = { VK_STRUCTURE_TYPE_SHADER_MODULE_CREATE_INFO };
            mi.codeSize = bytes; mi.pCode = spv;
            VkShaderModule m = 0;
            r = p_vkCreateShaderModule(vkd, &mi, NULL, &m);
            if (r == VK_SUCCESS) {
                VkComputePipelineCreateInfo ci = { VK_STRUCTURE_TYPE_COMPUTE_PIPELINE_CREATE_INFO };
                ci.stage.sType = VK_STRUCTURE_TYPE_PIPELINE_SHADER_STAGE_CREATE_INFO;
                ci.stage.stage = VK_SHADER_STAGE_COMPUTE_BIT; ci.stage.module = m; ci.stage.pName = "main";
                ci.layout = g_fg_pl;
                r = p_vkCreateComputePipelines(vkd, vk_pcache, 1, &ci, NULL, &g_fg_cs[id]);
                p_vkDestroyShaderModule(vkd, m, NULL);
            }
            free(spv);
            if (r == VK_SUCCESS) { ready += own; half += v == 2; }
            else if (own) log_msg("framegen: step %u: the DLL's own shader (%d bit) does not fit (%d)", id, v == 2 ? 16 : 32, (int)r);
        }
        if (r != VK_SUCCESS) {
            log_msg("framegen: this version of Lossless.dll does not fit (part %u)", id);
            fg_drop_shaders();
            if (g_fg_light) { g_fg_light = ready = half = 0; goto again; }  // then the usual ones
            free(d);
            return 0;
        }
    }
    free(d);
    vk_cache_save();
    log_msg("framegen: ready after %d ms, %d of 25 steps with the DLL's own Vulkan shaders, %d of them 16 bit%s (%s)", (int)(fg_now() - t0), ready, half, g_fg_light ? ", performance mode" : "", path);
    g_fg_state = 1;
    return 1;
}

static void fg_free(FgIm *i) {
    if (i->sv && i->sv != i->v.view) p_vkDestroyImageView(vkd, i->sv, NULL);
    vk_img_free(&i->v);
    memset(i, 0, sizeof(*i));
}
enum { FG_C8, FG_R8, FG_F16, FG_P };
static int fg_mk(FgIm *i, int w, int h, int f) {
    fg_free(i);
    if (w < 1) w = 1;
    if (h < 1) h = 1;
    VkImageUsageFlags use = VK_IMAGE_USAGE_SAMPLED_BIT | VK_IMAGE_USAGE_TRANSFER_DST_BIT;
    if (f == FG_P) use |= VK_IMAGE_USAGE_COLOR_ATTACHMENT_BIT;
    use |= VK_IMAGE_USAGE_STORAGE_BIT;
    if (f == FG_R8) use |= VK_IMAGE_USAGE_TRANSFER_SRC_BIT;
    if (!vk_img_make(&i->v, w, h, f == FG_F16 || (f == FG_P && g_hdr_chain) ? VK_FORMAT_R16G16B16A16_SFLOAT : VK_FORMAT_R8G8B8A8_UNORM, use, 1)) return 0;
    i->w = w; i->h = h;
    i->sv = i->v.view;
    if (f == FG_R8) {
        VkImageViewCreateInfo vi = { VK_STRUCTURE_TYPE_IMAGE_VIEW_CREATE_INFO };
        vi.image = i->v.img; vi.viewType = VK_IMAGE_VIEW_TYPE_2D; vi.format = i->v.fmt;
        vi.components.r = VK_COMPONENT_SWIZZLE_R; vi.components.g = vi.components.b = VK_COMPONENT_SWIZZLE_ZERO; vi.components.a = VK_COMPONENT_SWIZZLE_ONE;
        vi.subresourceRange.aspectMask = VK_IMAGE_ASPECT_COLOR_BIT; vi.subresourceRange.levelCount = vi.subresourceRange.layerCount = 1;
        if (p_vkCreateImageView(vkd, &vi, NULL, &i->sv) != VK_SUCCESS) { i->sv = 0; return 0; }
    }
    vk_clear(&i->v);
    return 1;
}

static int fg_size(int W, int H) {
    if (g_fg_w == W && g_fg_h == H) return 1;
    vk_submit(0, 0, 1);  // the old pictures are no longer in use
    vk_idle();
    vk_begin();
    p_vkResetDescriptorPool(vkd, g_fg_pool, 0);
    g_fg_nset = 0;
    float most = 960;  // the motion search works on at most 960 pixels width
#ifdef FG_TEST
    if (getenv("FG_FLOW")) most = (float)atoi(getenv("FG_FLOW"));
#endif
#ifdef __ANDROID__
    most = 720;        // a phone: a little coarser, almost half the work; the pictures themselves stay as they are
#endif
    float fl = W > most ? most / W : 1.f;
    int ok = fg_mk(&fg_in[0], W, H, FG_P) && fg_mk(&fg_in[1], W, H, FG_P) && fg_mk(&fg_in[2], W, H, FG_P) && fg_mk(&fg_out, W, H, FG_P) && fg_mk(&fg_black, 1, 1, FG_C8);
    for (int i = 0; i < 7 && ok; i++) {
        ok = fg_mk(&fg_mip[i], (int)(W * fl) >> i, (int)(H * fl) >> i, FG_R8);
        int hw = (fg_mip[i].w + 1) / 2, hh = (fg_mip[i].h + 1) / 2, qw = (hw + 1) / 2, qh = (hh + 1) / 2;
        for (int k = 0; k < 2 && ok; k++) ok = fg_mk(&fg_a1[i][k], hw, hh, FG_C8) && fg_mk(&fg_a2[i][k], hw, hh, FG_C8);
        for (int k = 0; k < 4 && ok; k++) {
            ok = fg_mk(&fg_a3[i][k], qw, qh, FG_C8) && fg_mk(&fg_t1[i][k], qw, qh, FG_C8) && fg_mk(&fg_t2[i][k], qw, qh, FG_C8);
            for (int f = 0; f < 3 && ok; f++) ok = fg_mk(&fg_A[i][f][k], qw, qh, FG_C8);
        }
        ok = ok && fg_mk(&fg_G[i], qw, qh, FG_F16);
        if (i < 3) ok = ok && fg_mk(&fg_D1[i], qw, qh, FG_F16) && fg_mk(&fg_D2[i], qw, qh, FG_F16);
    }
    int qw = fg_A[0][0][0].w, qh = fg_A[0][0][0].h;
    for (int k = 0; k < 2 && ok; k++) ok = fg_mk(&fg_b1[k], qw, qh, FG_C8) && fg_mk(&fg_b2[k], qw, qh, FG_C8);
    for (int k = 0; k < 6 && ok; k++) ok = fg_mk(&fg_B[k], qw >> k, qh >> k, FG_R8);
    if (ok && !g_fg_buf) {
        VkBufferCreateInfo bi = { VK_STRUCTURE_TYPE_BUFFER_CREATE_INFO };
        bi.size = 4096 * 4; bi.usage = VK_BUFFER_USAGE_TRANSFER_DST_BIT;
        VkMemoryRequirements mr;
        VkMemoryAllocateInfo ai = { VK_STRUCTURE_TYPE_MEMORY_ALLOCATE_INFO };
        ok = p_vkCreateBuffer(vkd, &bi, NULL, &g_fg_buf) == VK_SUCCESS;
        if (ok) {
            p_vkGetBufferMemoryRequirements(vkd, g_fg_buf, &mr);
            ai.allocationSize = mr.size;
            ai.memoryTypeIndex = vk_memtype(mr.memoryTypeBits, VK_MEMORY_PROPERTY_HOST_VISIBLE_BIT | VK_MEMORY_PROPERTY_HOST_COHERENT_BIT);
            ok = p_vkAllocateMemory(vkd, &ai, NULL, &g_fg_mem) == VK_SUCCESS && p_vkBindBufferMemory(vkd, g_fg_buf, g_fg_mem, 0) == VK_SUCCESS &&
                 p_vkMapMemory(vkd, g_fg_mem, 0, VK_WHOLE_SIZE, 0, (void **)&g_fg_map) == VK_SUCCESS;
        }
    }
    g_fg_w = W; g_fg_h = H; g_fg_inv = 1.f / fl; g_fg_have = 0; g_fg_wait = 0; g_fg_next = 2; g_fg_n = 1;
    if (!ok) { log_msg("framegen: not enough video memory"); g_fg_state = -1; g_fg_w = 0; }
    return ok;
}

// ---------------------------------------------------------------- one step

static VkDescriptorSet fg_set(int id, FgIm **l, int ni, int no) {
    int n = ni + no;
    for (int i = 0; i < g_fg_nset; i++) {
        FgSet *s = &g_fg_set[i];
        if (s->id == id && s->n == n && !memcmp(s->l, l, sizeof(*l) * (size_t)n)) return s->s;
    }
    if (g_fg_nset == FG_SETS) fatal("framegen: too many sets");
    FgSet *s = &g_fg_set[g_fg_nset++];
    s->id = id; s->n = n;
    memcpy(s->l, l, sizeof(*l) * (size_t)n);
    VkDescriptorSetAllocateInfo ai = { VK_STRUCTURE_TYPE_DESCRIPTOR_SET_ALLOCATE_INFO };
    ai.descriptorPool = g_fg_pool; ai.descriptorSetCount = 1; ai.pSetLayouts = &g_fg_dsl;
    vk_check(p_vkAllocateDescriptorSets(vkd, &ai, &s->s), "framegen: set");
    VkDescriptorImageInfo ii[18];
    VkWriteDescriptorSet w[18];
    memset(ii, 0, sizeof(ii));
    memset(w, 0, sizeof(w));
    for (int i = 0; i < n + 2; i++) {
        int smp = i >= n, out = !smp && i >= ni;
        w[i].sType = VK_STRUCTURE_TYPE_WRITE_DESCRIPTOR_SET;
        w[i].dstSet = s->s; w[i].descriptorCount = 1; w[i].pImageInfo = &ii[i];
        w[i].dstBinding = (uint32_t)(smp ? 20 + i - n : out ? 12 + i - ni : i);
        w[i].descriptorType = smp ? VK_DESCRIPTOR_TYPE_SAMPLER : out ? VK_DESCRIPTOR_TYPE_STORAGE_IMAGE : VK_DESCRIPTOR_TYPE_SAMPLED_IMAGE;
        if (smp) ii[i].sampler = g_fg_smp[i - n];
        else { ii[i].imageView = out ? l[i]->v.view : l[i]->sv; ii[i].imageLayout = VK_IMAGE_LAYOUT_GENERAL; }
    }
    p_vkUpdateDescriptorSets(vkd, (uint32_t)(n + 2), w, 0, NULL);
    return s->s;
}
// every few seconds: how long each step takes on the graphics chip, written to the log (shows which shader is slow
// with a driver)
#define FGP 64
static VkQueryPool g_fgp_pool;
static int g_fgp_state, g_fgp_n, g_fgp_id[FGP];   // state 0 waiting, 1 measuring, 2 measured
static double g_fgp_t;
static void fg_probe(void) {
    double now = fg_now();
    if (!vk_qp) return;
    if (!g_fgp_pool) {
        VkQueryPoolCreateInfo qc = { VK_STRUCTURE_TYPE_QUERY_POOL_CREATE_INFO };
        qc.queryType = VK_QUERY_TYPE_TIMESTAMP; qc.queryCount = 2 * FGP;
        if (p_vkCreateQueryPool(vkd, &qc, NULL, &g_fgp_pool) != VK_SUCCESS) { vk_qp = 0; return; }
        g_fgp_t = now;
    }
    if (g_fgp_state == 1 && (g_fgp_n >= FGP || now - g_fgp_t > 2000)) { g_fgp_state = 2; g_fgp_t = now; }
    if (g_fgp_state == 2 && now - g_fgp_t > 1500) {
        static uint64_t t[2 * FGP];
        if (g_fgp_n && p_vkGetQueryPoolResults(vkd, g_fgp_pool, 0, (uint32_t)g_fgp_n * 2, sizeof(t), t, 8, VK_QUERY_RESULT_64_BIT) != VK_SUCCESS) return;
        double ms[303] = { 0 }, all = 0;
        int cnt[303] = { 0 };
        for (int i = 0; i < g_fgp_n; i++) {
            double d = t[2 * i + 1] > t[2 * i] ? (double)(t[2 * i + 1] - t[2 * i]) * vk_lim.timestampPeriod / 1e6 : 0;
            ms[g_fgp_id[i]] += d; cnt[g_fgp_id[i]]++; all += d;
        }
        char line[512];
        int p = snprintf(line, sizeof(line), "framegen steps: %d measured, %.1f ms in all; slowest:", g_fgp_n, all);
        for (int k = 0; k < 6; k++) {
            int best = -1;
            for (int i = 0; i < 303; i++) if (cnt[i] && (best < 0 || ms[i] > ms[best])) best = i;
            if (best < 0) break;
            p += snprintf(line + p, sizeof(line) - (size_t)p, " %d: %.2f ms (%dx)", best, ms[best], cnt[best]);
            cnt[best] = 0;
        }
        if (g_fgp_n) log_msg("%s", line);
        if (all > 80) { g_fg_dead = 1; log_msg("framegen: far too slow here (%.0f ms for %d steps), off until the next start", all, g_fgp_n); }
        g_fgp_state = 0; g_fgp_t = now;
    }
    if (g_fgp_state == 0 && now - g_fgp_t > 5000) { g_fgp_state = 1; g_fgp_n = 0; g_fgp_t = now; }
}

static void fg_run(int id, FgIm **l, int ni, int no, int tg, int first, int first_s) {
    VkCommandBuffer cb = vk_f()->cmd;
    vk_end_pass();
    for (int i = 0; i < ni + no; i++) if (l[i]->v.lay != VK_IMAGE_LAYOUT_GENERAL) vk_to(&l[i]->v, VK_IMAGE_LAYOUT_GENERAL);
    VkDescriptorSet s = fg_set(id, l, ni, no);
    FgCB c = { { 0, 0 }, (uint32_t)first, (uint32_t)first_s, 0, 0, g_fg_inv, g_fg_ts, { 0.5f, 0, 0, 0 } };
    p_vkCmdBindPipeline(cb, VK_PIPELINE_BIND_POINT_COMPUTE, g_fg_cs[id]);
    p_vkCmdBindDescriptorSets(cb, VK_PIPELINE_BIND_POINT_COMPUTE, g_fg_pl, 0, 1, &s, 0, NULL);
    p_vkCmdPushConstants(cb, g_fg_pl, VK_SHADER_STAGE_COMPUTE_BIT, 0, sizeof(c), &c);
    int probe = g_fgp_state == 1 && g_fgp_n < FGP;
    if (probe) {
        if (!g_fgp_n) p_vkCmdResetQueryPool(cb, g_fgp_pool, 0, 2 * FGP);
        p_vkCmdWriteTimestamp(cb, VK_PIPELINE_STAGE_TOP_OF_PIPE_BIT, g_fgp_pool, (uint32_t)g_fgp_n * 2);
    }
    p_vkCmdDispatch(cb, (uint32_t)((l[ni]->w + tg - 1) / tg), (uint32_t)((l[ni]->h + tg - 1) / tg), 1);
    if (probe) { p_vkCmdWriteTimestamp(cb, VK_PIPELINE_STAGE_BOTTOM_OF_PIPE_BIT, g_fgp_pool, (uint32_t)g_fgp_n * 2 + 1); g_fgp_id[g_fgp_n++] = id; }
    VkMemoryBarrier mb = { VK_STRUCTURE_TYPE_MEMORY_BARRIER, NULL, VK_ACCESS_SHADER_WRITE_BIT, VK_ACCESS_SHADER_READ_BIT | VK_ACCESS_SHADER_WRITE_BIT };
    p_vkCmdPipelineBarrier(cb, VK_PIPELINE_STAGE_COMPUTE_SHADER_BIT, VK_PIPELINE_STAGE_COMPUTE_SHADER_BIT, 0, 1, &mb, 0, NULL, 0, NULL);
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
    if (w * h > (int)sizeof(prev)) return 0;
    for (int i = 0; i < VK_FRAMES; i++) {
        VFrame *f = &vk_fr[i];
        if (!f->pending || f->serial != g_fg_serial) continue;
        if (wait) {
            // a stall of the whole PC (seen while the program had just started: the game's thread stuck 3 s as
            // well) is no reason to stop: this is only a measurement, the picture is judged unchanged
            double t = vk_ms_now();
            vq_wait_for(f->given);
            VkResult r = p_vkWaitForFences(vkd, 1, &f->fence, VK_TRUE, 5000000000ull);
            t = vk_ms_now() - t;
            vk_st.gpu_wait += t; g_vk_wait_ms += t;
            if (t > 2) vk_line = vk_line + 1 > 3 ? 3 : vk_line + 1;  // more are waiting than thought: leave one out
            if (r == VK_TIMEOUT) { log_msg("framegen: the graphics card took over 5 s, measurement skipped"); return 0; }
            vk_check(r, "framegen: waiting");
        } else if (vq_busy(f->given) || p_vkGetFenceStatus(vkd, f->fence) != VK_SUCCESS) return -1;
    }
    for (int i = 0; i < w * h; i++) {
        uint8_t n = g_fg_map[i * 4];
        d += abs(n - prev[i]);
        prev[i] = n;
    }
    return d / (w * h);
}

// how many pictures to show per game picture: the chosen factor, within the limit and (with vsync) what the screen can show
static int fg_count(void) {
    static const int lim[4] = { 60, 120, 240, 100000 };
    int n = 1 << g_cfg.framegen, m = lim[g_cfg.fg_limit & 3] / 30;
    if (g_cfg.vsync && (g_fg_hz + 2) / 30 < m) m = (int)((g_fg_hz + 2) / 30);
    if (n > m) n = m;
    return n < 1 ? 1 : n;
}
// The pictures of the next stretch, evenly on the time line of the game although its own pictures are not: they are
// further apart in time when it manages fewer than 30
static float g_fg_dt[32];        // how long the last game steps took, ms
static int g_fg_ndt;
static double fg_step_time(void) {   // 33.37 unless the game is really slower over a second: one late picture is caught up by the next ones
    static int slow;
    double sum = 0;
    if (g_fg_ndt < 32) return 33.37;
    for (int i = 0; i < 32; i++) sum += g_fg_dt[i];
    sum /= 32;
    slow = sum > (slow ? 34.0 : 34.6);
    return slow ? sum : 33.37;
}
static void fg_line_plan(double now, int count) {
    static double phase;             // game steps already gone at the start of this stretch, 0..step
    double per = fg_step_time();     // a slower game: more pictures between its own, always 60 per second
    double half = 1.0 / count, step = half * 33.37 / per, end = fmin(g_fg_t0 + g_fg_n * g_fg_out, g_fg_latest);
    if (g_fg_have < 3 || !g_fg_line) { phase = 0; end = 0; }
    g_fg_line = 1;
    g_fg_out = half * 33.37;
    if (step == 0.5) {               // back to the game's own pictures, in small steps
        double off = phase - (phase < -0.25 ? -0.5 : 0);
        phase -= off > 0.06 ? 0.06 : off < -0.06 ? -0.06 : off;
    }
    g_fg_n = 0;
    for (phase += step; phase < 1.01 && g_fg_n < 16; phase += step) g_fg_at[++g_fg_n] = (float)(phase > 0.9 ? 1 : phase);  // almost there: its own picture
    phase -= step + 1;             // the last one shown, seen from the next stretch
    if (g_fg_have < 3) { g_fg_n = 1; g_fg_at[1] = 1; phase = 0; }
    g_fg_t0 = end > now && end < now + 50 ? end : now;
}
int fg_saving(void) { return g_fg_active && g_cfg.framegen && !g_fg_rest && !g_fg_dead && g_fg_have >= 3; }
// Is there a place on the screen's side for one more picture? Asked before anything is worked out for it, and without
// waiting: with all places taken the game would stand still for up to one turn of the screen, each time.
// The picture stays with vk_present, which is on its way to use it.
static double g_fg_ask;          // not again before
static int g_fg_full;            // statistics: how often there was none
static int fg_room(void) {
#ifdef __ANDROID__
    if (vk_held || !vk_sc || vk_sc_old || vk_vsync_made != g_cfg.vsync) return 1;  // the usual way
    if (vq_busy(vq_put)) { g_fg_ask = fg_now() + 0.3; return 0; }  // the picture before is just on its way
    double t0 = vk_ms_now();
    VkResult r = p_vkAcquireNextImageKHR(vkd, vk_sc, 0, vk_f()->acq, VK_NULL_HANDLE, &vk_held_idx);
    vk_st.acquire += vk_ms_now() - t0;
    if (r == VK_TIMEOUT || r == VK_NOT_READY) { g_fg_ask = fg_now() + 0.7; g_fg_full++; return 0; }
    if (r == VK_SUCCESS || r == VK_SUBOPTIMAL_KHR) vk_held = 1;
#endif
    return 1;                    // anything else: vk_present asks again and knows what to do
}
static int fg_time(void) { return g_fg_next <= g_fg_n && fg_now() >= g_fg_t0 + (g_fg_next - 1) * g_fg_out; }
static int fg_hold(void) { return g_fg_line && fg_now() < fmin(g_fg_t0 + g_fg_n * g_fg_out, g_fg_latest); }  // the stretch before is still shown
int fg_due(void) {
    static double asked;
    if (!g_fg_active) return 0;
    if (g_fg_wait && !fg_hold() && fg_now() - asked > 0.3) { asked = fg_now(); return 1; }
    return fg_time() && fg_now() >= g_fg_ask && vk_line_room();
}

// takes a new game picture: copies it and starts the preparation, without waiting for the graphics card. The
// pictures of the previous pair stay usable meanwhile (three inputs, three sets of features).
static int fg_submit(VImg *src, int n) {
    if (!fg_size(480 * n, 272 * n)) return 0;
    int fc = g_fg_newfc = g_fg_fc + 1, cur = fc % 3, f = fc % 3;
    vk_blit(&fg_in[cur].v, 1, VS_ENC, src, 0, -1, 1, 0, 1, g_hdr_chain ? 1.f : 0.f, 0);
    FGR(255, 1, 7, 32, 0, 0, &fg_in[cur], &fg_mip[0], &fg_mip[1], &fg_mip[2], &fg_mip[3], &fg_mip[4], &fg_mip[5], &fg_mip[6]);
    vk_to(&fg_mip[5].v, VK_IMAGE_LAYOUT_TRANSFER_SRC_OPTIMAL);
    VkBufferImageCopy c = { 0 };
    c.imageSubresource.aspectMask = VK_IMAGE_ASPECT_COLOR_BIT; c.imageSubresource.layerCount = 1;
    c.imageExtent.width = (uint32_t)fg_mip[5].w; c.imageExtent.height = (uint32_t)fg_mip[5].h; c.imageExtent.depth = 1;
    p_vkCmdCopyImageToBuffer(vk_f()->cmd, fg_mip[5].v.img, fg_mip[5].v.lay, g_fg_buf, 1, &c);
    VkMemoryBarrier mb = { VK_STRUCTURE_TYPE_MEMORY_BARRIER, NULL, VK_ACCESS_TRANSFER_WRITE_BIT, VK_ACCESS_HOST_READ_BIT };
    p_vkCmdPipelineBarrier(vk_f()->cmd, VK_PIPELINE_STAGE_TRANSFER_BIT, VK_PIPELINE_STAGE_HOST_BIT, 0, 1, &mb, 0, NULL, 0, NULL);
    for (int i = 6; i >= 0 && g_fg_light; i--) {
        FGR(290, 1, 1, 8, 0, 0, &fg_mip[i], &fg_a1[i][0]);
        FGR(291, 1, 1, 8, 0, 0, &fg_a1[i][0], &fg_a2[i][0]);
        FGR(292, 1, 2, 8, 0, 0, &fg_a2[i][0], IM2(fg_a3[i]));
        FGR(293, 2, 2, 8, 0, 0, IM2(fg_a3[i]), IM2(fg_A[i][f]));
    }
    for (int i = 6; i >= 0 && !g_fg_light; i--) {
        FGR(267, 1, 2, 8, 0, 0, &fg_mip[i], IM2(fg_a1[i]));
        FGR(268, 2, 2, 8, 0, 0, IM2(fg_a1[i]), IM2(fg_a2[i]));
        FGR(269, 2, 4, 8, 0, 0, IM2(fg_a2[i]), IM4(fg_a3[i]));
        FGR(270, 4, 4, 8, 0, 0, IM4(fg_a3[i]), IM4(fg_A[i][f]));
    }
    g_fg_serial = vk_f()->serial;
    vk_submit(0, 0, 0);
    vk_begin();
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
    g_fg_next = 1;
    if (ch > 18.0) { g_fg_have = 1; g_fg_cuts++; }  // camera cut: start again with this picture
    else g_fg_have++;
    int count = fg_count();
    if (count > 1) fg_line_plan(fg_now(), count);
    else {
        g_fg_line = 0;
        g_fg_t0 = fg_now();
        g_fg_n = 1; g_fg_at[1] = 1;
        g_fg_out = g_fg_period;
    }
    if (g_fg_have < 3) return;                      // only the game's own picture
    int fc = g_fg_fc, f = fc % 3, p1 = (fc + 2) % 3, p2 = (fc + 1) % 3;
    if (g_fg_light) {
        FGR(298, 6, 2, 8, 0, 0, IM2(fg_A[0][p2]), IM2(fg_A[0][p1]), IM2(fg_A[0][f]), IM2(fg_b1));
        FGR(299, 2, 2, 8, 0, 0, IM2(fg_b1), IM2(fg_b2));
        FGR(300, 2, 2, 8, 0, 0, IM2(fg_b2), IM2(fg_b1));
        FGR(301, 2, 2, 8, 0, 0, IM2(fg_b1), IM2(fg_b2));
        FGR(302, 2, 6, 32, 0, 0, IM2(fg_b2), &fg_B[0], &fg_B[1], &fg_B[2], &fg_B[3], &fg_B[4], &fg_B[5]);
        return;
    }
    FGR(275, 12, 2, 8, 0, 0, IM4(fg_A[0][p2]), IM4(fg_A[0][p1]), IM4(fg_A[0][f]), IM2(fg_b1));
    FGR(276, 2, 2, 8, 0, 0, IM2(fg_b1), IM2(fg_b2));
    FGR(277, 2, 2, 8, 0, 0, IM2(fg_b2), IM2(fg_b1));
    FGR(278, 2, 2, 8, 0, 0, IM2(fg_b1), IM2(fg_b2));
    FGR(279, 2, 6, 32, 0, 0, IM2(fg_b2), &fg_B[0], &fg_B[1], &fg_B[2], &fg_B[3], &fg_B[4], &fg_B[5]);
}

// one level of the motion search with the light shaders
static void fg_light_level(int lv, int i, FgIm *prev, FgIm *bt) {
    int f = g_fg_fc % 3, p1 = (g_fg_fc + 2) % 3;
    FgIm *p = fg_A[lv][p1], *c = fg_A[lv][f], *t1 = fg_t1[lv], *t2 = fg_t2[lv];
    FGR(280, 5, 3, 8, !i, 0, IM2(p), IM2(c), prev, &t1[0], &t1[1], &t1[2]);
    FGR(282, 3, 2, 8, 0, 0, &t1[0], &t1[1], &t1[2], IM2(t2));
    FGR(283, 2, 2, 8, 0, 0, IM2(t2), IM2(t1));
    FGR(284, 2, 2, 8, 0, 0, IM2(t1), IM2(t2));
    FGR(285, 4, 1, 8, !i, 0, IM2(t2), prev, bt, &fg_G[lv]);
    if (lv > 2) return;
    FgIm *o1 = lv < 2 ? prev : &fg_black, *o2 = lv < 2 ? &fg_D1[lv + 1] : &fg_black, *o3 = lv < 2 ? &fg_D2[lv + 1] : &fg_black;
    int fs = lv == 2;
    FGR(280, 5, 3, 8, 0, fs, IM2(p), IM2(c), o1, &t1[0], &t1[1], &t1[2]);
    FGR(286, 3, 2, 8, 0, 0, &t1[0], &t1[1], &t1[2], IM2(t2));
    FGR(287, 2, 2, 8, 0, 0, IM2(t2), IM2(t1));
    FGR(288, 2, 2, 8, 0, 0, IM2(t1), IM2(t2));
    FGR(289, 4, 1, 8, 0, fs, IM2(t2), o1, &fg_B[lv], &fg_D1[lv]);
    FGR(281, 6, 1, 8, 0, fs, IM2(p), IM2(c), o1, o2, &t2[0]);
    FGR(294, 1, 1, 8, 0, 0, &t2[0], &t1[0]);
    FGR(295, 1, 1, 8, 0, 0, &t1[0], &t2[0]);
    FGR(296, 1, 1, 8, 0, 0, &t2[0], &t1[0]);
    FGR(297, 2, 1, 8, 0, fs, &t1[0], o3, &fg_D2[lv]);
}

// fg_out = the picture at time ts (0..1) between the last two game pictures
static void fg_generate(float ts) {
    int fc = g_fg_fc, cur = fc % 3, f = fc % 3, p1 = (fc + 2) % 3;
    g_fg_ts = ts;
    for (int i = 0; i < 7; i++) {
        int lv = 6 - i;
        FgIm *p = fg_A[lv][p1], *c = fg_A[lv][f], *t1 = fg_t1[lv], *t2 = fg_t2[lv], *G = &fg_G[lv];
        FgIm *prev = i ? &fg_G[lv + 1] : &fg_black, *bt = &fg_B[lv < 5 ? lv : 5];
        if (g_fg_light) { fg_light_level(lv, i, prev, bt); continue; }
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

// is a picture due? Pictures whose time has passed are left out
static int fg_pick(void) {
    if (!fg_time()) return 0;
    double late = g_fg_line ? g_fg_out : 0;          // one that is a little late still finds its turn of the screen
    while (g_fg_next < g_fg_n && fg_now() >= g_fg_t0 + g_fg_next * g_fg_out + late) g_fg_next++;
    return 1;
}

// for vk_present: 0 no generated pictures, 1 *src is the picture to show (without a border), 2 nothing to show yet
static int vk_fg_step(uint32_t fb, int stride, int fmt, int *n, VImg **src) {
    static int shown, gen0;
    static uint64_t t_log;
    int fg = g_cfg.framegen && !g_gpu_novsync && !g_fg_rest && !g_fg_dead && fg_load();
    g_fg_pending = 0;
    if (!fg) { g_fg_have = g_fg_active = g_fg_wait = g_fg_flip = 0; return 0; }
    fg_probe();
    if (g_fg_flip || !g_fg_active) {
        *src = vk_display_source(fb, stride, fmt, n);
        if (g_cfg.fxaa) *src = vk_fxaa_pass(*src, *n);
    }
    if (g_fg_flip) {
        g_fg_flip = 0;
        double t = fg_now(), dt = t - g_fg_last_flip;  // how long game pictures last
        g_fg_last_flip = t;
        if (dt > 200) g_fg_ndt = 0;                    // a pause
        else { float d1 = (float)dt; static int at; g_fg_dt[at++ & 31] = d1; if (g_fg_ndt < 32) g_fg_ndt++; }
        if (dt > 25 && dt < 50) g_fg_period += (dt - g_fg_period) * 0.1;
        fg_promote(1);                                 // and the last one becomes the current one
        g_fg_latest = t + 30;
        g_fg_active = fg_submit(*src, *n);
    }
    if (!fg_hold()) fg_promote(0);
    if (!g_fg_active) return 0;
    if (!vk_line_room() || !fg_time() || fg_now() < g_fg_ask || !fg_room() || !fg_pick()) return 2;
    if (g_fg_at[g_fg_next & 15] < 1) {
        fg_generate(g_fg_at[g_fg_next & 15]);
        *src = &fg_out.v;
    }
    else *src = &fg_in[g_fg_fc % 3].v;
    *n = g_fg_w / 480;
    g_fg_next++;
    g_fg_shown++;
    shown++;
    int logs = g_debug;
#ifdef __ANDROID__
    logs = 1;
#endif
    if (logs && kernel_time_us() - t_log > 5000000) {
        log_msg("framegen: %d pictures shown, %d generated, %d cuts so far, %d times no place", shown, g_fg_gen - gen0, g_fg_cuts, g_fg_full);
        g_fg_full = 0;
        t_log = kernel_time_us(); shown = 0; gen0 = g_fg_gen;
    }
    return 1;
}
