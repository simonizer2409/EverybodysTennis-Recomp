// The remastered look, part 2 (g_cfg.remaster; included by render_vk.inc): everything on the graphics card.
//
// Off, nothing here runs and the picture is the same as before. On, the triangles of a queue are used up to three
// times: once seen from the sun (shadow map, from the list of remaster_geo.inc), once small with normal and
// depth (rm_pre, for corners that get less light and for light shafts), and once for the picture itself with
// rm.frag, which lights every pixel. Menus, texts and effects keep the old shaders; there is no step over
// the finished picture, so nothing can spill onto them.

// checksum of a texture as in the names of texture packs: palette << 32 | pixels
static uint64_t rm_tex_id(const DS *st) {
    static const int bits[8] = { 16, 16, 16, 32, 4, 8, 16, 32 };
    int w = st->tex.w, h = st->tex.h, fmt = st->tex.fmt, lw = 0, lh = 0;
    if (w > 512 || h > 512 || fmt > 7) return 0;
    const uint8_t *px = ADDR(st->tex.addr & 0x1FFFFFFF);
    size_t pitch = st->tex.bufw * (size_t)bits[fmt] / 8;
    while (1 << lw < w) lw++;
    while (1 << lh < h) lh++;
    uint32_t pal = (fmt >= 4 ? st->clut_id : 0) ^ (uint32_t)(lh << 8 | lw), v = hd_sum(st, px, (int)pitch);
    return (uint64_t)pal << 32 | v;
}

// The same for what is asked in every picture (the clothes of the figures, the racket): the whole checksum is made only
// when some of the pixels, spread over the texture, are not what they were, and every 30 pictures.
static uint64_t rm_tex_id_of(const DS *st) {
    static const int bits[8] = { 16, 16, 16, 32, 4, 8, 16, 32 };
    static struct { uint64_t few, id, frame; uint32_t addr, clut, form; } was[256];
    if (st->tex.w > 512 || st->tex.h > 512 || st->tex.fmt > 7) return 0;
    uint32_t addr = st->tex.addr & 0x1FFFFFFF, clut = st->tex.fmt >= 4 ? st->clut_id : 0;
    uint32_t form = (uint32_t)st->tex.w << 20 ^ (uint32_t)st->tex.h << 8 ^ (uint32_t)st->tex.bufw << 4 ^ (uint32_t)st->tex.fmt;
    size_t size = (size_t)bits[st->tex.fmt] * st->tex.bufw * (size_t)st->tex.h / 8;
    if (size < 4096) return rm_tex_id(st);
    const uint8_t *px = ADDR(addr);
    uint64_t few = 0;
    for (size_t i = 0; i < 128; i++) { uint64_t v; memcpy(&v, px + ((size - 8) * i / 127 & ~(size_t)7), 8); few = (few ^ v) * 0x9E3779B97F4A7C15ull; few ^= few >> 29; }
    uint32_t h = ((addr >> 4 ^ clut) * 2654435761u) >> 24;
    if (was[h].addr == addr && was[h].clut == clut && was[h].form == form && was[h].few == few && was[h].id && g_gpu_frame - was[h].frame < 30 + (h & 15)) {
#ifdef RB_CHECK
        static int n, bad; bad += was[h].id != rm_tex_id(st); if (++n % 20000 == 0) log_msg("texture id check: %d asked, %d wrong", n, bad);
#endif
        return was[h].id;
    }
    was[h].addr = addr; was[h].clut = clut; was[h].form = form; was[h].few = few; was[h].frame = g_gpu_frame;
    return was[h].id = rm_tex_id(st);
}

static const uint32_t *rm_texels(const DS *st, int w, int h) { tex_decode(st, w, h); return g_tex_buf; }
int g_rm_texdump;  // --texdump: writes every texture drawn with depth test once (to make the table of materials)
static void rm_texdump(const DS *st, int first, int count) {
    static uint64_t seen[2048];
    static int n;
    if (!st->P.ztest || g_draw_cmd->v[0].iw == 1.f || n >= 2048) return;
    uint64_t id = rm_tex_id(st);
    for (int i = 0; i < n; i++) if (seen[i] == id) return;
    seen[n++] = id;
    int w = st->tex.w, h = st->tex.h;
    if (w > 512 || h > 512) return;
    tex_decode(st, w, h);
    char p[MAX_PATH];
    snprintf(p, sizeof(p), "%s\\shots\\tex_%03d_%016llx.bmp", io_root(), n, (unsigned long long)id);
    FILE *f = fopen(p, "wb");
    if (!f) return;
    uint8_t hd[54] = { 'B', 'M' };
    uint32_t v[10] = { 54, 40, (uint32_t)w, (uint32_t)-h, 1 | 32 << 16 };
    memcpy(hd + 10, v, sizeof(v));
    fwrite(hd, 54, 1, f);
    for (int i = 0; i < w * h; i++) { uint32_t c = g_tex_buf[i]; c = (c & 0xFF00FF00u) | (c & 255) << 16 | (c >> 16 & 255); fwrite(&c, 4, 1, f); }
    fclose(f);
    log_msg("texdump %d %016llx %dx%d addr %08X blend %d %X func %d count %d first %d", n, (unsigned long long)id, w, h, st->tex.addr, st->P.blend,
            st->P.bsrc | st->P.bdst << 4 | st->P.beq << 8, st->P.texfunc, count, first);
}

// ---------------------------------------------------------------- materials

typedef struct RmMat { uint64_t id; int kind; float relief, rough, shine, through; int shared; float round; } RmMat;
#include "remaster_mat.inc"
static uint64_t rm_seen;  // when a texture of a prepared place was drawn last (g_flush_id)

static const RmMat *rm_mat_of(const DS *st) {
    uint64_t id = rm_tex_id(st);
    for (size_t i = 0; i < sizeof(rm_mats) / sizeof(rm_mats[0]); i++) if (rm_mats[i].id == id) return &rm_mats[i];
    return NULL;
}

// ---------------------------------------------------------------- objects of the graphics card

typedef struct {
    float sx[4], sy[4], sz[4], cam[4], ray0[4], rayx[4], rayy[4], px0[4], px1[4], px2[4], sun[4], suncol[4], sky[4], bounce[4], res[4], opt[4], pz[4];
} RmFrame;  // rm.glsl
#define RM_SHADOW (rm_lite() ? 3072 : 4096)
#define RM_REACH 32.f    // metres around the middle of the court that throw and get shadows
#define RM_SLICES 32
enum { RMP_MAIN, RMP_DUAL, RMP_SHADOW, RMP_PRE, RMP_PLANT, RMP_PLPRE, RMP_PLSH, RMP_CLOTH, RMP_FLOOR, RMP_FLGEO, RMP_MIR, RMP_MIRPL, RMP_AO, RMP_BLUR, RMP_MAT, RMP_MIRSKY, RMP_SS, RMP_COUNT };
static VkDescriptorSetLayout rm_dsl;
static VkPipelineLayout rm_pl;
static VkShaderModule rm_v[8], rm_f[RMP_COUNT];
static VImg rm_sh, rm_pre, rm_prez, rm_ao[2], rm_mir, rm_mirz, rm_fln, rm_flz, rm_ss;
static VkSampler rm_cmp;
static VkBuffer rm_ub;
static uint8_t *rm_ubmap;
static VkDeviceSize rm_ubstep;
static int rm_slice, rm_ok;       // rm_ok: 0 not tried, 1 ready, -1 not possible
static RmFrame rm_c;
static const char *rm_opt(void);
#include "remaster_plants.inc"
#include "remaster_floor.inc"
#include "remaster_cloth.inc"
#include "remaster_wood.inc"
#include "remaster_palm.inc"
#include "remaster_seats.inc"
#include "remaster_rock.inc"
typedef struct { VkImageView map, ao; VkSampler smp; VkDescriptorSet set; uint64_t used; } RmSet;
#define RM_SETS 1024
static RmSet rm_sets[RM_SETS];
static VkDescriptorPool rm_pool;

// maps made from textures: slope, height, smoothness
typedef struct { VkImageView src; VImg map; uint64_t used; } RmMap;
#define RM_MAPS 512
static RmMap rm_maps[RM_MAPS];

typedef struct { VkRenderPass pass; uint32_t blend; uint16_t samples; uint8_t kind, depth, lite; } RmKey;
static struct { RmKey k; VkPipeline p; } rm_pipes[256];
static int rm_npipes;
static VkPipeline rm_pipe(VkRenderPass pass, int kind, int samples, uint32_t blend, int depth) {
    RmKey k;
    memset(&k, 0, sizeof(k));
    k.pass = pass; k.kind = (uint8_t)kind; k.samples = (uint16_t)samples; k.blend = blend; k.depth = (uint8_t)depth;
    k.lite = (uint8_t)rm_lite();
    for (int i = 0; i < rm_npipes; i++) if (!memcmp(&rm_pipes[i].k, &k, sizeof(k))) return rm_pipes[i].p;
    if (rm_npipes == 256) fatal("Vulkan: too many pipelines");
    int full = kind >= RMP_AO, plant = (kind >= RMP_PLANT && kind <= RMP_FLGEO) || kind == RMP_MIRPL, shadow = kind == RMP_SHADOW || kind == RMP_PLSH, cast = kind == RMP_SHADOW || kind == RMP_PLSH || kind == RMP_MIR;
    VkPipelineShaderStageCreateInfo st[2] = { { VK_STRUCTURE_TYPE_PIPELINE_SHADER_STAGE_CREATE_INFO }, { VK_STRUCTURE_TYPE_PIPELINE_SHADER_STAGE_CREATE_INFO } };
    st[0].stage = VK_SHADER_STAGE_VERTEX_BIT; st[0].module = rm_v[kind == RMP_MIR ? 6 : kind == RMP_MIRPL ? 7 : full ? 2 : kind >= RMP_CLOTH ? 5 : plant ? 3 + shadow : shadow]; st[0].pName = "main";
    st[1].stage = VK_SHADER_STAGE_FRAGMENT_BIT; st[1].module = rm_f[kind]; st[1].pName = "main";
    int32_t lite = rm_lite();
    VkSpecializationMapEntry se = { 0, 0, 4 };
    VkSpecializationInfo si = { 1, &se, 4, &lite };
    st[1].pSpecializationInfo = &si;  // LITE in rm.glsl
    VkVertexInputBindingDescription vb[2] = { { 0, cast ? sizeof(CastV) : sizeof(GV), VK_VERTEX_INPUT_RATE_VERTEX }, { 1, sizeof(RV), VK_VERTEX_INPUT_RATE_VERTEX } };
    VkVertexInputAttributeDescription va[7] = { { 0, 0, VK_FORMAT_R32G32B32A32_SFLOAT, 0 }, { 1, 0, VK_FORMAT_R32G32_SFLOAT, 16 },
        { 2, 0, VK_FORMAT_R32G32B32A32_SFLOAT, 24 }, { 3, 0, VK_FORMAT_R32_SFLOAT, 40 },
        { 4, 1, VK_FORMAT_R32G32B32_SFLOAT, 0 }, { 5, 1, VK_FORMAT_R16G16B16A16_SNORM, 12 }, { 6, 1, VK_FORMAT_R8G8B8A8_UNORM, 20 } };
    VkVertexInputAttributeDescription vs2[3] = { { 0, 0, VK_FORMAT_R32G32B32_SFLOAT, 0 }, { 1, 0, VK_FORMAT_R32G32_SFLOAT, 12 }, { 2, 0, VK_FORMAT_R8G8B8A8_UNORM, 20 } };
    VkPipelineVertexInputStateCreateInfo vi = { VK_STRUCTURE_TYPE_PIPELINE_VERTEX_INPUT_STATE_CREATE_INFO };
    vi.vertexBindingDescriptionCount = full ? 0 : cast ? 1 : 2; vi.pVertexBindingDescriptions = vb;
    vi.vertexAttributeDescriptionCount = full ? 0 : cast ? 3 : 7; vi.pVertexAttributeDescriptions = cast ? vs2 : va;
    VkVertexInputBindingDescription vpb = { 0, sizeof(PlV), VK_VERTEX_INPUT_RATE_VERTEX };
    VkVertexInputAttributeDescription vpa[5] = { { 0, 0, VK_FORMAT_R32G32B32_SFLOAT, 0 }, { 1, 0, VK_FORMAT_R8G8B8A8_SNORM, 12 }, { 2, 0, VK_FORMAT_R8G8B8A8_UNORM, 16 },
        { 3, 0, VK_FORMAT_R32G32_SFLOAT, 20 }, { 4, 0, VK_FORMAT_R32G32_SFLOAT, 28 } };
    if (plant) { vi.vertexBindingDescriptionCount = 1; vi.pVertexBindingDescriptions = &vpb; vi.vertexAttributeDescriptionCount = 5; vi.pVertexAttributeDescriptions = vpa; }
    VkPipelineInputAssemblyStateCreateInfo ia = { VK_STRUCTURE_TYPE_PIPELINE_INPUT_ASSEMBLY_STATE_CREATE_INFO };
    ia.topology = VK_PRIMITIVE_TOPOLOGY_TRIANGLE_LIST;
    VkPipelineViewportStateCreateInfo vs = { VK_STRUCTURE_TYPE_PIPELINE_VIEWPORT_STATE_CREATE_INFO };
    vs.viewportCount = vs.scissorCount = 1;
    VkPipelineRasterizationStateCreateInfo rs = { VK_STRUCTURE_TYPE_PIPELINE_RASTERIZATION_STATE_CREATE_INFO };
    rs.polygonMode = VK_POLYGON_MODE_FILL; rs.cullMode = VK_CULL_MODE_NONE; rs.lineWidth = 1.f;
    if (shadow) { rs.depthBiasEnable = VK_TRUE; rs.depthBiasSlopeFactor = -1.5f; }
    VkPipelineMultisampleStateCreateInfo ms = { VK_STRUCTURE_TYPE_PIPELINE_MULTISAMPLE_STATE_CREATE_INFO };
    ms.rasterizationSamples = (VkSampleCountFlagBits)samples;
    VkPipelineDepthStencilStateCreateInfo ds = { VK_STRUCTURE_TYPE_PIPELINE_DEPTH_STENCIL_STATE_CREATE_INFO };
    ds.depthTestEnable = depth & 1; ds.depthCompareOp = (VkCompareOp)(depth >> 1 & 7); ds.depthWriteEnable = depth >> 4 & 1;
    VkPipelineColorBlendAttachmentState ba = { 0 };
    ba.blendEnable = blend & 1;
    ba.srcColorBlendFactor = (VkBlendFactor)(blend >> 1 & 31); ba.dstColorBlendFactor = (VkBlendFactor)(blend >> 6 & 31);
    ba.colorBlendOp = (VkBlendOp)(blend >> 11 & 7);
    ba.srcAlphaBlendFactor = VK_BLEND_FACTOR_ONE; ba.dstAlphaBlendFactor = VK_BLEND_FACTOR_ZERO; ba.alphaBlendOp = VK_BLEND_OP_ADD;
    ba.colorWriteMask = blend >> 14 & 15;
    VkPipelineColorBlendStateCreateInfo bs = { VK_STRUCTURE_TYPE_PIPELINE_COLOR_BLEND_STATE_CREATE_INFO };
    bs.attachmentCount = shadow ? 0 : 1; bs.pAttachments = &ba;
    VkDynamicState dy[3] = { VK_DYNAMIC_STATE_VIEWPORT, VK_DYNAMIC_STATE_SCISSOR, VK_DYNAMIC_STATE_BLEND_CONSTANTS };
    VkPipelineDynamicStateCreateInfo di = { VK_STRUCTURE_TYPE_PIPELINE_DYNAMIC_STATE_CREATE_INFO };
    di.dynamicStateCount = 3; di.pDynamicStates = dy;
    VkGraphicsPipelineCreateInfo ci = { VK_STRUCTURE_TYPE_GRAPHICS_PIPELINE_CREATE_INFO };
    ci.stageCount = kind == RMP_PLSH && !(depth & 0x80) ? 1 : 2; ci.pStages = st; /* plain shapes need no shader to throw a shadow */ ci.pVertexInputState = &vi; ci.pInputAssemblyState = &ia; ci.pViewportState = &vs;
    ci.pRasterizationState = &rs; ci.pMultisampleState = &ms; ci.pDepthStencilState = &ds; ci.pColorBlendState = &bs; ci.pDynamicState = &di;
    ci.layout = rm_pl; ci.renderPass = pass;
    double t0 = vk_ms_now();
    rm_pipes[rm_npipes].k = k;
    int was = g_paused;
    g_paused = 1;  // the first time this takes seconds; the watchdog must not take it for a hang
    vk_check(p_vkCreateGraphicsPipelines(vkd, vk_pcache, 1, &ci, NULL, &rm_pipes[rm_npipes].p), "create pipeline");
    g_paused = was;
    vk_st.pipes++; vk_st.pipe_ms += vk_ms_now() - t0;
    return rm_pipes[rm_npipes++].p;
}

static VkRenderPass rm_shpass;
static int rm_shadow_make(void) {
    VkAttachmentDescription a = { 0 };
    // the lighter look: 16 bits are enough for the map (steps of 2 mm) and half as much to read and write
    VkFormat sf = vk_depth_fmt;
    VkFormatProperties fp;
    p_vkGetPhysicalDeviceFormatProperties(vkp, vk_depth_fmt, &fp);
    if (rm_lite()) {
        VkFormatProperties f16;
        const VkFormatFeatureFlags need = VK_FORMAT_FEATURE_DEPTH_STENCIL_ATTACHMENT_BIT | VK_FORMAT_FEATURE_SAMPLED_IMAGE_BIT;
        p_vkGetPhysicalDeviceFormatProperties(vkp, VK_FORMAT_D16_UNORM, &f16);
        if ((f16.optimalTilingFeatures & need) == need && (f16.optimalTilingFeatures & VK_FORMAT_FEATURE_SAMPLED_IMAGE_FILTER_LINEAR_BIT || !(fp.optimalTilingFeatures & VK_FORMAT_FEATURE_SAMPLED_IMAGE_FILTER_LINEAR_BIT))) sf = VK_FORMAT_D16_UNORM;
    }
    static VkRenderPass made[2];
    if (!made[rm_lite()]) {
        a.format = sf; a.samples = VK_SAMPLE_COUNT_1_BIT; a.loadOp = VK_ATTACHMENT_LOAD_OP_CLEAR; a.storeOp = VK_ATTACHMENT_STORE_OP_STORE;
        a.stencilLoadOp = VK_ATTACHMENT_LOAD_OP_DONT_CARE; a.stencilStoreOp = VK_ATTACHMENT_STORE_OP_DONT_CARE;
        a.initialLayout = a.finalLayout = VK_IMAGE_LAYOUT_DEPTH_STENCIL_ATTACHMENT_OPTIMAL;
        VkAttachmentReference dr = { 0, VK_IMAGE_LAYOUT_DEPTH_STENCIL_ATTACHMENT_OPTIMAL };
        VkSubpassDescription sd = { 0 };
        sd.pipelineBindPoint = VK_PIPELINE_BIND_POINT_GRAPHICS; sd.pDepthStencilAttachment = &dr;
        VkRenderPassCreateInfo rc = { VK_STRUCTURE_TYPE_RENDER_PASS_CREATE_INFO };
        rc.attachmentCount = 1; rc.pAttachments = &a; rc.subpassCount = 1; rc.pSubpasses = &sd;
        vk_check(p_vkCreateRenderPass(vkd, &rc, NULL, &made[rm_lite()]), "create pass");
    }
    rm_shpass = made[rm_lite()];
    for (int i = 0; i < RM_SETS; i++) rm_sets[i].map = 0;  // they still name the old one
    return vk_img_make(&rm_sh, RM_SHADOW, RM_SHADOW, sf, VK_IMAGE_USAGE_DEPTH_STENCIL_ATTACHMENT_BIT | VK_IMAGE_USAGE_SAMPLED_BIT, 1);
}
static int rm_init(void) {
    if (rm_ok) return rm_ok > 0;
    rm_ok = -1;
    VkFormatProperties fp;
    p_vkGetPhysicalDeviceFormatProperties(vkp, vk_depth_fmt, &fp);
    if (!(fp.optimalTilingFeatures & VK_FORMAT_FEATURE_SAMPLED_IMAGE_BIT) || vk_lim.maxImageDimension2D < RM_SHADOW) { log_msg("remaster: not possible with this graphics card"); return 0; }
    VkDescriptorSetLayoutBinding bd[8];
    memset(bd, 0, sizeof(bd));
    for (int i = 0; i < 8; i++) {
        bd[i].binding = (uint32_t)i; bd[i].descriptorCount = 1;
        bd[i].descriptorType = i ? VK_DESCRIPTOR_TYPE_COMBINED_IMAGE_SAMPLER : VK_DESCRIPTOR_TYPE_UNIFORM_BUFFER_DYNAMIC;
        bd[i].stageFlags = VK_SHADER_STAGE_VERTEX_BIT | VK_SHADER_STAGE_FRAGMENT_BIT;
    }
    VkDescriptorSetLayoutCreateInfo li = { VK_STRUCTURE_TYPE_DESCRIPTOR_SET_LAYOUT_CREATE_INFO };
    li.bindingCount = 8; li.pBindings = bd;
    vk_check(p_vkCreateDescriptorSetLayout(vkd, &li, NULL, &rm_dsl), "set layout");
    VkDescriptorSetLayout two[2] = { vk_dsl, rm_dsl };
    VkPushConstantRange pc = { VK_SHADER_STAGE_FRAGMENT_BIT, 0, 32 };
    VkPipelineLayoutCreateInfo pli = { VK_STRUCTURE_TYPE_PIPELINE_LAYOUT_CREATE_INFO };
    pli.setLayoutCount = 2; pli.pSetLayouts = two; pli.pushConstantRangeCount = 1; pli.pPushConstantRanges = &pc;
    vk_check(p_vkCreatePipelineLayout(vkd, &pli, NULL, &rm_pl), "pipeline layout");
    VkDescriptorPoolSize ps[2] = { { VK_DESCRIPTOR_TYPE_UNIFORM_BUFFER_DYNAMIC, RM_SETS }, { VK_DESCRIPTOR_TYPE_COMBINED_IMAGE_SAMPLER, 7 * RM_SETS } };
    VkDescriptorPoolCreateInfo dp = { VK_STRUCTURE_TYPE_DESCRIPTOR_POOL_CREATE_INFO };
    dp.maxSets = RM_SETS; dp.poolSizeCount = 2; dp.pPoolSizes = ps;
    vk_check(p_vkCreateDescriptorPool(vkd, &dp, NULL, &rm_pool), "create descriptor pool");
#define MOD(n) vk_module(spv_##n, sizeof(spv_##n))
    rm_v[0] = MOD(rm_vert); rm_v[1] = MOD(rm_shadow_vert); rm_v[2] = MOD(rm_full_vert); rm_v[3] = MOD(rm_plant_vert); rm_v[4] = MOD(rm_plant_vert_shadow); rm_v[5] = MOD(rm_plant_vert_floor); rm_v[6] = MOD(rm_mirror_vert); rm_v[7] = MOD(rm_plant_vert_mirror);
    rm_f[RMP_PLANT] = MOD(rm_frag_plant); rm_f[RMP_FLOOR] = MOD(rm_frag_floor);
    rm_f[RMP_MAIN] = MOD(rm_frag); rm_f[RMP_CLOTH] = MOD(rm_frag_cloth); rm_f[RMP_DUAL] = vk_dual ? MOD(rm_frag_dual) : rm_f[RMP_MAIN];
    rm_f[RMP_SHADOW] = MOD(rm_shadow_frag); rm_f[RMP_PRE] = MOD(rm_pre_frag); rm_f[RMP_AO] = MOD(rm_ao_frag); rm_f[RMP_BLUR] = MOD(rm_blur_frag); rm_f[RMP_MAT] = MOD(rm_mat_frag);
    rm_f[RMP_MIR] = rm_f[RMP_MIRPL] = MOD(rm_mirror_frag); rm_f[RMP_MIRSKY] = MOD(rm_mirror_frag_sky);
    rm_f[RMP_SS] = MOD(rm_ss_frag); rm_f[RMP_FLGEO] = MOD(rm_ss_frag_geo);
    rm_f[RMP_PLPRE] = rm_f[RMP_PRE]; rm_f[RMP_PLSH] = rm_f[RMP_SHADOW];
#undef MOD
    VkSamplerCreateInfo s = { VK_STRUCTURE_TYPE_SAMPLER_CREATE_INFO };
    s.magFilter = s.minFilter = fp.optimalTilingFeatures & VK_FORMAT_FEATURE_SAMPLED_IMAGE_FILTER_LINEAR_BIT ? VK_FILTER_LINEAR : VK_FILTER_NEAREST;
    s.addressModeU = s.addressModeV = s.addressModeW = VK_SAMPLER_ADDRESS_MODE_CLAMP_TO_EDGE;
    s.compareEnable = VK_TRUE; s.compareOp = VK_COMPARE_OP_GREATER_OR_EQUAL;
    vk_check(p_vkCreateSampler(vkd, &s, NULL, &rm_cmp), "sampler");
    if (!rm_shadow_make()) return 0;
    rm_ubstep = (sizeof(RmFrame) + vk_lim.minUniformBufferOffsetAlignment - 1) / vk_lim.minUniformBufferOffsetAlignment * vk_lim.minUniformBufferOffsetAlignment;
    VkBufferCreateInfo bi = { VK_STRUCTURE_TYPE_BUFFER_CREATE_INFO };
    bi.size = rm_ubstep * RM_SLICES; bi.usage = VK_BUFFER_USAGE_UNIFORM_BUFFER_BIT;
    vk_check(p_vkCreateBuffer(vkd, &bi, NULL, &rm_ub), "create buffer");
    VkMemoryRequirements mr;
    p_vkGetBufferMemoryRequirements(vkd, rm_ub, &mr);
    VkMemoryAllocateInfo ai = { VK_STRUCTURE_TYPE_MEMORY_ALLOCATE_INFO };
    ai.allocationSize = mr.size;
    ai.memoryTypeIndex = vk_memtype(mr.memoryTypeBits, VK_MEMORY_PROPERTY_HOST_VISIBLE_BIT | VK_MEMORY_PROPERTY_HOST_COHERENT_BIT);
    VkDeviceMemory mem;
    vk_check(p_vkAllocateMemory(vkd, &ai, NULL, &mem), "allocate memory");
    p_vkBindBufferMemory(vkd, rm_ub, mem, 0);
    vk_check(p_vkMapMemory(vkd, mem, 0, VK_WHOLE_SIZE, 0, (void **)&rm_ubmap), "map memory");
    rm_ok = 1;
    log_msg("remaster: ready");
    return 1;
}

static int rm_small(void) { int d = 256 * g_gpu_res; return d > 1536 ? 1536 : d; }
static int rm_targets(void) {
    int d = rm_small(), md = rm_lite() ? d * 3 / 4 : d * 3 / 2 > 1536 ? 1536 : d * 3 / 2;
    int sw = 482 * g_gpu_res, sh = 274 * g_gpu_res;  // the part the game shows
    if (rm_pre.img && (rm_pre.w != d || rm_mir.w != md || rm_ss.w != sw)) { vk_img_free(&rm_fln); vk_img_free(&rm_flz); vk_img_free(&rm_ss); vk_img_free(&rm_pre); vk_img_free(&rm_prez); vk_img_free(&rm_ao[0]); vk_img_free(&rm_ao[1]); vk_img_free(&rm_mir); vk_img_free(&rm_mirz); }
    if (rm_ss.img) return 1;
    const VkImageUsageFlags u = VK_IMAGE_USAGE_COLOR_ATTACHMENT_BIT | VK_IMAGE_USAGE_SAMPLED_BIT;
    for (int i = 0; i < RM_SETS; i++) rm_sets[i].map = 0;
    return vk_img_make(&rm_pre, d, d, VK_FORMAT_R16G16B16A16_SFLOAT, u, 1) && vk_img_make(&rm_prez, d, d, vk_depth_fmt, VK_IMAGE_USAGE_DEPTH_STENCIL_ATTACHMENT_BIT, 1) &&
           vk_img_make(&rm_ao[0], d, d, VK_RTF, u, 1) && vk_img_make(&rm_ao[1], d, d, VK_RTF, u, 1) &&
           vk_img_make(&rm_mir, md, md, VK_FORMAT_R16G16B16A16_SFLOAT, u, 1) && vk_img_make(&rm_mirz, md, md, vk_depth_fmt, VK_IMAGE_USAGE_DEPTH_STENCIL_ATTACHMENT_BIT, 1) &&
           vk_img_make(&rm_fln, sw, sh, VK_RTF, u, 1) && vk_img_make(&rm_flz, sw, sh, vk_depth_fmt, VK_IMAGE_USAGE_DEPTH_STENCIL_ATTACHMENT_BIT | VK_IMAGE_USAGE_SAMPLED_BIT, 1) &&
           vk_img_make(&rm_ss, sw, sh, VK_FORMAT_R16G16_SFLOAT, u, 1);
}

// set 1: the constants of the frame, the pictures made before, the surface map
static void rm_bind(VkImageView map, VkSampler smp, VkImageView ao) {
    static int last;
    RmSet *s = &rm_sets[last], *old = NULL;
    if (!s->set || s->map != map || s->smp != smp || s->ao != ao) {
        s = NULL;
        for (int i = 0; i < RM_SETS; i++) {
            RmSet *q = &rm_sets[i];
            if (q->set && q->map == map && q->smp == smp && q->ao == ao) { s = q; break; }
            if (!q->set || (q->used + VK_FRAMES + 1 < g_gpu_frame && (!old || (old->set && q->used < old->used)))) { if (!old || old->set) old = q; }
            if (!q->set) break;
        }
    }
    if (!s) {
        s = old;
        if (!s) fatal("Vulkan: too many descriptor sets");
        if (!s->set) {
            VkDescriptorSetAllocateInfo ai = { VK_STRUCTURE_TYPE_DESCRIPTOR_SET_ALLOCATE_INFO };
            ai.descriptorPool = rm_pool; ai.descriptorSetCount = 1; ai.pSetLayouts = &rm_dsl;
            vk_check(p_vkAllocateDescriptorSets(vkd, &ai, &s->set), "allocate descriptor set");
        }
        s->map = map; s->smp = smp; s->ao = ao;
        const VkImageLayout l = VK_IMAGE_LAYOUT_SHADER_READ_ONLY_OPTIMAL;
        VkDescriptorBufferInfo bi = { rm_ub, 0, sizeof(RmFrame) };
        VkDescriptorImageInfo ii[7] = { { vk_smp[6], rm_sh.view, l }, { rm_cmp, rm_sh.view, l }, { vk_smp[7], ao, l }, { vk_smp[6], rm_pre.view, l }, { smp, map, l }, { vk_smp[7], rm_mir.view, l }, { vk_smp[6], rm_ss.view, l } };
        VkWriteDescriptorSet w[8];
        memset(w, 0, sizeof(w));
        for (int i = 0; i < 8; i++) {
            w[i].sType = VK_STRUCTURE_TYPE_WRITE_DESCRIPTOR_SET; w[i].dstSet = s->set; w[i].dstBinding = (uint32_t)i; w[i].descriptorCount = 1;
            w[i].descriptorType = i ? VK_DESCRIPTOR_TYPE_COMBINED_IMAGE_SAMPLER : VK_DESCRIPTOR_TYPE_UNIFORM_BUFFER_DYNAMIC;
            if (i) w[i].pImageInfo = &ii[i - 1]; else w[i].pBufferInfo = &bi;
        }
        p_vkUpdateDescriptorSets(vkd, 8, w, 0, NULL);
    }
    s->used = g_gpu_frame;
    last = (int)(s - rm_sets);
    uint32_t off = (uint32_t)(rm_ubstep * (VkDeviceSize)rm_slice);
    p_vkCmdBindDescriptorSets(vk_f()->cmd, VK_PIPELINE_BIND_POINT_GRAPHICS, rm_pl, 1, 1, &s->set, 1, &off);
}
static void rm_push(const float *m) { p_vkCmdPushConstants(vk_f()->cmd, rm_pl, VK_SHADER_STAGE_FRAGMENT_BIT, 0, 32, m); }
static void rm_view(int w, int h) {
    VkViewport vp = { 0, 0, (float)w, (float)h, 0, 1 };
    VkRect2D sc = { { 0, 0 }, { (uint32_t)w, (uint32_t)h } };
    p_vkCmdSetViewport(vk_f()->cmd, 0, 1, &vp);
    p_vkCmdSetScissor(vk_f()->cmd, 0, 1, &sc);
}
// set 0 for the steps before the picture: only the texture and a few constants
static void rm_bind0(const MainCB *cb, VkImageView tex, VkSampler smp) {
    VkBuffer ub;
    VkDeviceSize uo;
    memcpy(vk_alloc(sizeof(*cb), vk_lim.minUniformBufferOffsetAlignment, &ub, &uo), cb, sizeof(*cb));
    vk_bind_pl = rm_pl;
    vk_bind(tex, smp, ub, (uint32_t)uo);
    vk_bind_pl = 0;
}
static void rm_pipe_bind(VkPipeline p) { if (p != vk_bound) { p_vkCmdBindPipeline(vk_f()->cmd, VK_PIPELINE_BIND_POINT_GRAPHICS, p); vk_bound = p; } }

// a picture goes away or gets another content: what was made from it must not be found again
static void rm_dropped(VkImageView v) {
    if (rm_ok <= 0) return;
    for (int i = 0; i < RM_SETS && rm_sets[i].set; i++) if (rm_sets[i].map == v || rm_sets[i].ao == v) rm_sets[i].map = 0;
    for (int i = 0; i < RM_MAPS; i++) if (rm_maps[i].src && rm_maps[i].src == v) {
        VImg m = rm_maps[i].map;
        memset(&rm_maps[i], 0, sizeof(rm_maps[i]));
        vk_img_free(&m);
    }
}

// the surface map of a texture (made once; again when the texture pack's picture arrives)
static VkImageView rm_map_of(VImg *src) {
    static uint64_t frame;
    static int made;
    RmMap *m = NULL, *old = NULL;
    for (int i = 0; i < RM_MAPS && !m; i++) {
        if (rm_maps[i].src == src->view) m = &rm_maps[i];
        else if (!old || rm_maps[i].used < old->used) old = &rm_maps[i];
    }
    if (m) { m->used = g_gpu_frame + 1; return m->map.view; }
    if (frame != g_gpu_frame) { frame = g_gpu_frame; made = 0; }
    if (made >= 6) return 0;  // the rest with the next pictures
    made++;
    m = old;
    vk_img_free(&m->map);
    memset(m, 0, sizeof(*m));
    int w = src->w, h = src->h, lv = 1;
    while (w > 2048 || h > 2048) { w >>= 1; h >>= 1; }
    while ((w >> lv) > 0 || (h >> lv) > 0) lv++;
    VImg tmp;
    if (!vk_img_make(&tmp, w, h, VK_RTF, VK_IMAGE_USAGE_COLOR_ATTACHMENT_BIT | VK_IMAGE_USAGE_TRANSFER_SRC_BIT, 1)) return 0;
    vk_mips = lv;
    int ok = vk_img_make(&m->map, w, h, VK_RTF, VK_IMAGE_USAGE_SAMPLED_BIT | VK_IMAGE_USAGE_TRANSFER_SRC_BIT | VK_IMAGE_USAGE_TRANSFER_DST_BIT, 1);
    vk_mips = 1;
    if (!ok) { vk_img_free(&tmp); return 0; }
    vk_to(src, VK_IMAGE_LAYOUT_SHADER_READ_ONLY_OPTIMAL);
    vk_to(&tmp, VK_IMAGE_LAYOUT_COLOR_ATTACHMENT_OPTIMAL);
    VkRenderPass p = vk_get_pass(VK_RTF, 1, 0, 0, 0);
    vk_begin_pass(p, vk_get_pass(VK_RTF, 1, 0, 0, 1), vk_get_fb(p, tmp.view, 0, w, h), w, h, 0);
    rm_pipe_bind(rm_pipe(p, RMP_MAT, 1, BL_OFF, 0));
    rm_view(w, h);
    MainCB cb;
    memset(&cb, 0, sizeof(cb));
    rm_bind0(&cb, src->view, vk_smp[1]);
    float pc[8] = { 1.f / w, 1.f / h };
    rm_push(pc);
    p_vkCmdDraw(vk_f()->cmd, 3, 1, 0, 0);
    vk_to(&tmp, VK_IMAGE_LAYOUT_TRANSFER_SRC_OPTIMAL);
    vk_to(&m->map, VK_IMAGE_LAYOUT_TRANSFER_DST_OPTIMAL);
    VkCommandBuffer cmd = vk_f()->cmd;
    for (int i = 0; i < lv; i++) {
        VkImageBlit b;
        memset(&b, 0, sizeof(b));
        b.srcSubresource.aspectMask = b.dstSubresource.aspectMask = VK_IMAGE_ASPECT_COLOR_BIT;
        b.srcSubresource.layerCount = b.dstSubresource.layerCount = 1;
        b.srcSubresource.mipLevel = i ? (uint32_t)i - 1 : 0; b.dstSubresource.mipLevel = (uint32_t)i;
        int pr = i ? i - 1 : 0;
        b.srcOffsets[1].x = w >> pr ? w >> pr : 1; b.srcOffsets[1].y = h >> pr ? h >> pr : 1; b.srcOffsets[1].z = 1;
        b.dstOffsets[1].x = w >> i ? w >> i : 1; b.dstOffsets[1].y = h >> i ? h >> i : 1; b.dstOffsets[1].z = 1;
        p_vkCmdBlitImage(cmd, i ? m->map.img : tmp.img, i ? VK_IMAGE_LAYOUT_TRANSFER_SRC_OPTIMAL : tmp.lay, m->map.img, VK_IMAGE_LAYOUT_TRANSFER_DST_OPTIMAL, 1, &b, VK_FILTER_LINEAR);
        VkImageMemoryBarrier q = { VK_STRUCTURE_TYPE_IMAGE_MEMORY_BARRIER };  // this level is what the next one is made from
        q.srcAccessMask = VK_ACCESS_TRANSFER_WRITE_BIT; q.dstAccessMask = VK_ACCESS_TRANSFER_READ_BIT;
        q.oldLayout = VK_IMAGE_LAYOUT_TRANSFER_DST_OPTIMAL; q.newLayout = VK_IMAGE_LAYOUT_TRANSFER_SRC_OPTIMAL;
        q.srcQueueFamilyIndex = q.dstQueueFamilyIndex = VK_QUEUE_FAMILY_IGNORED;
        q.image = m->map.img; q.subresourceRange.aspectMask = VK_IMAGE_ASPECT_COLOR_BIT; q.subresourceRange.baseMipLevel = (uint32_t)i;
        q.subresourceRange.levelCount = 1; q.subresourceRange.layerCount = 1;
        p_vkCmdPipelineBarrier(cmd, VK_PIPELINE_STAGE_TRANSFER_BIT, VK_PIPELINE_STAGE_TRANSFER_BIT, 0, 0, NULL, 0, NULL, 1, &q);
    }
    m->map.lay = VK_IMAGE_LAYOUT_TRANSFER_SRC_OPTIMAL;
    vk_to(&m->map, VK_IMAGE_LAYOUT_SHADER_READ_ONLY_OPTIMAL);
    vk_img_free(&tmp);
    m->src = src->view;
    m->used = g_gpu_frame + 1;
    return m->map.view;
}

#include "remaster_racket2.inc"

// ---------------------------------------------------------------- the steps before the picture

typedef struct { VTex *e; VImg *tex; const RmMat *mat; VkImageView map; float texs[4]; int linear, known; } RmTex;
static RmTex rm_st[MAX_STATES];     // of the states of the queue
static int rm_active;               // this queue is drawn in the new look
static int rm_plants;               // 1: with plants, 2: they are drawn already
static int rm_floor;                // 1: with the floor of planks; + 1 << rm_plank(): that part is drawn already
static RmTex rm_cg[MAX_CASTG];
static VkBuffer rm_vb;
static VkDeviceSize rm_gvo, rm_rvo;

static void rm_resolve(const DS *st, RmTex *o, int map) {
    memset(o, 0, sizeof(*o));
    o->known = 1;
    if (!st->P.tex || st->P.clear || vk_rt_containing(st->tex.addr & 0x1FFFFFFF)) return;
    VTex *e = vk_tex_lookup(st, o->texs);
    if (!e) return;
    if (!e->rm_known) { e->rm_known = 1; e->rm_mat = rm_mat_of(st); }
    o->e = e;
    o->mat = e->rm_mat;
    int hd = e->hd.img && g_cfg.texpack;
    o->tex = hd ? &e->hd : &e->tex;
    o->linear = hd || st->linear;
    VImg *own = rk_img(o->mat);
    if (own) { o->tex = own; o->linear = 1; }
    if (map && e->changed < 3 && (!o->mat || (o->mat->kind < 2 && o->mat->relief > 0))) o->map = rm_map_of(o->tex);
}
static VkSampler rm_sampler(const DS *st, int linear) { return vk_smp[(linear ? 1 : 0) | (st->wrap_u ? 0 : 2) | (st->wrap_v ? 0 : 4)]; }
static int rm_cloth;                // with the net and flags of remaster_cloth.inc
static int rm_wood, rm_palm, rm_seat;  // with the huts, posts and ropes of remaster_wood.inc, the crowns of remaster_palm.inc, chair and umbrellas of remaster_seats.inc
// what is drawn in place of this texture: 1 deck, 2 court, 3 walkways, 4 red flags, 5 yellow flags, 6 mesh of the net,
// 7 wood of the huts, 8 straw, 9 posts, 10 beams, 11 chair and benches, 12 yellow umbrellas, 13 the white one; from RM_GONE on nothing: it is drawn with the plants or the huts (house fronts, ropes, leaves of the palms)
#define RM_GONE 14
static int rm_plank(const RmTex *t) {
    static const uint64_t id[17] = { 0x630e2f5eb5d04832ull, 0xed1b3923e70c3ca8ull, 0x44fee57f54dbe213ull, 0x1706e8d5061a9409ull, 0x1804843523ed248cull, 0x7cd3f0167ea34e86ull,
        0xa379f17bf32e611dull, 0x5509a906453225f7ull, 0x033b530e7f344c7full, 0xa154a231ba8cec7full, 0xebcdbc566ccc086aull, 0x6f114ccf4e07ef7cull, 0x796db9c60c678a42ull, 0x677e5c0f9f742701ull, 0xadde0b424d9d2fbeull, 0x488e745bde896e46ull, 0x4906132419d60043ull };
    for (int i = 0; t->mat && i < 17; i++) if (t->mat->id == id[i]) return i < 3 || (i < 6 ? rm_cloth : i < 10 ? rm_wood : i < 13 ? rm_seat : i < 15 ? rm_wood : rm_palm) ? i + 1 : 0;
    return 0;
}
static int rm_kind(const RmTex *t) { return t->mat ? t->mat->kind : 0; }

static double rm_now(void) { return (double)kernel_time_us() / 1e6; }
// letters switch parts off (tests)
static const char *rm_opt(void) {
    static const char *o;
    if (!o) { o = getenv("TENNIS_RM_OFF"); if (!o) o = ""; }
    return o;
}

static void rm_constants(void) {
    RmFrame *c = &rm_c;
    memset(c, 0, sizeof(*c));
    const float *V = rm_view_m, *P = rm_proj_m;
    float t[3] = { V[9], V[10], V[11] };
    for (int k = 0; k < 3; k++) c->cam[k] = -(t[0] * V[k * 3] + t[1] * V[k * 3 + 1] + t[2] * V[k * 3 + 2]);
    c->cam[3] = (float)fmod(rm_now(), 3600.0);
    // x on the screen (PSP pixels) = xs * clip.x / w + xc and w = -z of the eye
    float xs = rm_vp_m[0], xc = rm_vp_m[1], ys = rm_vp_m[2], yc = rm_vp_m[3];
    for (int k = 0; k < 3; k++) {
        c->rayx[k] = V[k * 3] / (xs * P[0]);
        c->rayy[k] = V[k * 3 + 1] / (ys * P[5]);
        c->ray0[k] = (-xc / xs + P[8]) / P[0] * V[k * 3] + (-yc / ys + P[9]) / P[5] * V[k * 3 + 1] - V[k * 3 + 2];
    }
    for (int k = 0; k < 4; k++) {
        float e[3];
        for (int j = 0; j < 3; j++) e[j] = k < 3 ? V[k * 3 + j] : t[j];
        float cx = e[0] * P[0] + e[2] * P[8] + (k == 3 ? P[12] : 0), cy = e[1] * P[5] + e[2] * P[9] + (k == 3 ? P[13] : 0), cw = -e[2];
        c->px0[k] = xs * cx + xc * cw; c->px1[k] = ys * cy + yc * cw; c->px2[k] = cw;
        c->pz[k] = (rm_vp_m[4] * (e[2] * P[10] + (k == 3 ? P[14] : 0)) + rm_vp_m[5] * cw) / 65535.f;
    }
    // A lower sun than the game's, from the right and a little from behind the scene: longer shadows, and wood and
    // water shine towards the eye. Its height stays above the flags and houses.
    float s[3] = { 0.74f, -0.60f, 0.30f }, l = sqrtf(s[0] * s[0] + s[1] * s[1] + s[2] * s[2]);
    for (int k = 0; k < 3; k++) c->sun[k] = s[k] / l;
    c->sun[3] = 1.f;
    float a[3] = { c->sun[2], 0, -c->sun[0] }, al = sqrtf(a[0] * a[0] + a[2] * a[2]), b[3];
    if (al < 1e-3f) { a[0] = 1; a[2] = 0; al = 1; }
    a[0] /= al; a[2] /= al;
    b[0] = c->sun[1] * a[2] - c->sun[2] * a[1]; b[1] = c->sun[2] * a[0] - c->sun[0] * a[2]; b[2] = c->sun[0] * a[1] - c->sun[1] * a[0];
    for (int k = 0; k < 3; k++) { c->sx[k] = a[k] / (2 * RM_REACH); c->sy[k] = b[k] / (2 * RM_REACH); c->sz[k] = c->sun[k] / 120.f; }
    c->sx[3] = c->sy[3] = c->sz[3] = 0.5f;
    static const float sun[3] = { 1.00f, 0.83f, 0.58f }, sky[3] = { 0.20f, 0.29f, 0.44f }, bo[3] = { 0.17f, 0.12f, 0.075f };
    for (int k = 0; k < 3; k++) { c->suncol[k] = sun[k] * 1.5f; c->sky[k] = sky[k]; c->bounce[k] = bo[k]; }
    c->res[0] = 512.f * g_gpu_res; c->res[1] = (float)rm_small(); c->res[2] = 2 * RM_REACH / RM_SHADOW; c->res[3] = 1.f / RM_SHADOW;
    const char *off = rm_opt();
    c->opt[0] = !strchr(off, 's'); c->opt[1] = !strchr(off, 'o'); c->opt[2] = !strchr(off, 'm'); c->opt[3] = !strchr(off, 'g');
}

static void rm_shapes_cast(void) {
    pl_draw(1);
    if (rm_floor) fl_draw(4);
    if (rm_cloth) { cl_draw(0, 3); cl_draw(4, 5); }
    if (rm_wood) wd_draw(0, 5);
    if (rm_seat) se_draw(0, 4);
    if (rm_palm) pa_draw();
}
static void rm_shpass_begin(void) {
    vk_to(&rm_sh, VK_IMAGE_LAYOUT_DEPTH_STENCIL_ATTACHMENT_OPTIMAL);
    vk_end_pass();
    VkClearValue z = { { { 0 } } };
    VkRenderPassBeginInfo bi = { VK_STRUCTURE_TYPE_RENDER_PASS_BEGIN_INFO };
    bi.renderPass = rm_shpass; bi.framebuffer = vk_get_fb1(rm_shpass, rm_sh.view, RM_SHADOW); bi.renderArea.extent.width = bi.renderArea.extent.height = RM_SHADOW;
    bi.clearValueCount = 1; bi.pClearValues = &z;
    p_vkCmdBeginRenderPass(vk_f()->cmd, &bi, VK_SUBPASS_CONTENTS_INLINE);
    vk_pass = rm_shpass; vk_pass_fb = bi.framebuffer; vk_pass_w = vk_pass_h = RM_SHADOW;
    vk_st.passes++;
    rm_view(RM_SHADOW, RM_SHADOW);
}
static VkPipeline rm_pipe_cast(void) { return rm_pipe(rm_shpass, RMP_PLSH, 1, 0, 1 | VK_COMPARE_OP_GREATER << 1 | 1 << 4 | (strchr(rm_opt(), 'x') ? 0x80 : 0)); }
static VkBuffer rm_cvb, rm_kvb;     // the lists of what throws shadows, on the graphics card
static VkDeviceSize rm_cvo, rm_kvo;
static int rm_missing(const RmKeep *e) {
    if (!e->key || e->off || e->moved || e->seen < 5 || e->last == rm_serial) return 0;
    const VTex *t = (const VTex *)e->tex;
    return !t || (t->used && t->key == e->texkey);
}
static CastV *rm_to_cast;
static void rm_job_cast(int k) {
    (void)k;
    enum { N = 2048 };
    for (int p; (p = next_part()) * N < g_ncast;) memcpy(rm_to_cast + p * N, g_cast + p * N, sizeof(CastV) * (size_t)(g_ncast - p * N < N ? g_ncast - p * N : N));
}
static void rm_shadow_map(void) {
    VFrame *f = vk_f();
    int nk = 0;
    for (int i = 0; rm_keep && i < RM_KEEPS; i++) {
        RmKeep *e = &rm_keep[i];
        e->off = e->key && !pl_shades(e->mid, e->r);
        if (e->key && e->last == rm_serial) {  // its texture, for later
            const RmTex *t = &rm_cg[e->group];
            e->tex = t->e; e->texkey = t->e ? t->e->key : 0; e->linear = t->linear;
            if (rm_kind(t) >= 2 || (rm_floor && rm_plank(t))) e->moved = 1;
        } else if (rm_missing(e)) {
            VTex *t = (VTex *)e->tex;
            if (t) { t->used_frame = g_gpu_frame; vk_to(t->hd.img && g_cfg.texpack ? &t->hd : &t->tex, VK_IMAGE_LAYOUT_SHADER_READ_ONLY_OPTIMAL); }
            nk += e->count;
        }
    }
    rm_shpass_begin();
    rm_pipe_bind(rm_pipe(rm_shpass, RMP_SHADOW, 1, 0, 1 | VK_COMPARE_OP_GREATER << 1 | 1 << 4));
    VkBuffer vb;
    VkDeviceSize vo;
    rm_to_cast = vk_alloc(sizeof(CastV) * (size_t)g_ncast, 16, &vb, &vo);
    run_job(rm_job_cast);
    rm_cvb = vb; rm_cvo = vo; rm_kvb = 0;
    p_vkCmdBindVertexBuffers(f->cmd, 0, 1, &vb, &vo);
    vk_vb_bound = 0;
    rm_bind(vk_white.view, vk_smp[1], vk_white.view);
    MainCB cb;
    memset(&cb, 0, sizeof(cb));
    for (int i = 0; i < g_ncastg; i++) {
        CastG *g = &g_castg[i];
        RmTex *t = &rm_cg[i];
        int kind = rm_kind(t);
        if (kind >= 2 || !g->count || (rm_floor && rm_plank(t)) || strchr(rm_opt(), 'E')) continue;
        rm_bind0(&cb, t->tex ? t->tex->view : vk_white.view, rm_sampler(&g->st, t->linear));
        p_vkCmdDraw(f->cmd, (uint32_t)g->count, 1, (uint32_t)g->first, 0);
        vk_st.draws++;
    }
    if (rm_plants && !strchr(rm_opt(), 'E')) {
        rm_pipe_bind(rm_pipe_cast());
        rm_bind0(&cb, vk_white.view, vk_smp[1]);
        rm_shapes_cast();
        rm_pipe_bind(rm_pipe(rm_shpass, RMP_SHADOW, 1, 0, 1 | VK_COMPARE_OP_GREATER << 1 | 1 << 4));
    }
    // what stands still and was not drawn this time
    if (nk) {
        VkBuffer kb;
        VkDeviceSize ko;
        CastV *d = vk_alloc(sizeof(CastV) * (size_t)nk, 16, &kb, &ko);
        rm_kvb = kb; rm_kvo = ko;
        p_vkCmdBindVertexBuffers(f->cmd, 0, 1, &kb, &ko);
        int at = 0;
        for (int i = 0; i < RM_KEEPS; i++) {
            const RmKeep *e = &rm_keep[i];
            if (!rm_missing(e)) continue;
            memcpy(d + at, rm_keepv + e->first, sizeof(CastV) * (size_t)e->count);
            VTex *t = (VTex *)e->tex;
            int hd = t && t->hd.img && g_cfg.texpack;
            VImg *m = t ? hd ? &t->hd : &t->tex : &vk_white;
            rm_bind0(&cb, m->view, vk_smp[(e->linear ? 1 : 0) | (e->wrap_u ? 0 : 2) | (e->wrap_v ? 0 : 4)]);
            p_vkCmdDraw(f->cmd, (uint32_t)e->count, 1, (uint32_t)at, 0);
            vk_st.draws++;
            at += e->count;
        }
    }
    vk_to(&rm_sh, VK_IMAGE_LAYOUT_SHADER_READ_ONLY_OPTIMAL);
}

static void rm_full(VImg *dst, int kind, VkImageView ao, float dx, float dy) {
    vk_to(dst, VK_IMAGE_LAYOUT_COLOR_ATTACHMENT_OPTIMAL);
    VkRenderPass p = vk_get_pass(dst->fmt, 1, 0, 0, 0);
    vk_begin_pass(p, vk_get_pass(dst->fmt, 1, 0, 0, 1), vk_get_fb(p, dst->view, 0, dst->w, dst->h), dst->w, dst->h, 0);
    rm_pipe_bind(rm_pipe(p, kind, 1, BL_OFF, 0));
    rm_view(dst->w, dst->h);
    VkRect2D sc = { { 0, 0 }, { (uint32_t)dst->w * 482 / 512, (uint32_t)dst->h * 274 / 512 } };  // the part the game shows
    p_vkCmdSetScissor(vk_f()->cmd, 0, 1, &sc);
    MainCB cb;
    memset(&cb, 0, sizeof(cb));
    rm_bind0(&cb, vk_white.view, vk_smp[1]);
    rm_bind(vk_white.view, vk_smp[1], ao);
    float pc[8] = { dx, dy };
    rm_push(pc);
    p_vkCmdDraw(vk_f()->cmd, 3, 1, 0, 0);
    vk_to(dst, VK_IMAGE_LAYOUT_SHADER_READ_ONLY_OPTIMAL);
}

static int rm_solid(const DS *st, const CmdR *r, const RmTex *t) {  // gets light from rm.frag and hides what is behind it
    return r->kind == 2 && st->P.ztest && st->P.zwrite && !st->P.clear && st->P.beq == 0 && rm_kind(t) < 2;
}

static void rm_pre_pass(void) {
    VFrame *f = vk_f();
    vk_to(&rm_pre, VK_IMAGE_LAYOUT_COLOR_ATTACHMENT_OPTIMAL);
    vk_to(&rm_prez, VK_IMAGE_LAYOUT_DEPTH_STENCIL_ATTACHMENT_OPTIMAL);
    VkRenderPass p = vk_get_pass(rm_pre.fmt, 1, 1, 0, 0);
    vk_begin_pass(p, vk_get_pass(rm_pre.fmt, 1, 1, 0, 3), vk_get_fb(p, rm_pre.view, rm_prez.view, rm_pre.w, rm_pre.h), rm_pre.w, rm_pre.h, 2);
    rm_pipe_bind(rm_pipe(p, RMP_PRE, 1, BL_OFF, 1 | VK_COMPARE_OP_GREATER_OR_EQUAL << 1 | 1 << 4));
    rm_view(rm_pre.w, rm_pre.h);
    VkBuffer b[2] = { rm_vb, rm_vb };
    VkDeviceSize o[2] = { rm_gvo, rm_rvo };
    p_vkCmdBindVertexBuffers(f->cmd, 0, 2, b, o);
    vk_vb_bound = 0;
    for (int i = 0; i < g_ncmds;) {
        int s = g_cmds[i].state, j = i, cnt = 0, k = g_cmdr[i].kind;
        while (j < g_ncmds && g_cmds[j].state == s && g_cmdr[j].kind == k) cnt += g_cmd_count[j++];
        const DS *st = &g_states[s];
        RmTex *t = &rm_st[s];
        if (rm_solid(st, &g_cmdr[i], t) && rm_plank(t) < 4) {
            MainCB cb;
            memset(&cb, 0, sizeof(cb));
            memcpy(cb.texs, t->texs, sizeof(cb.texs));
            cb.f0[0] = t->tex != NULL;
            cb.vp[0] = cb.vp[1] = 2.f / 512.f;
            rm_bind0(&cb, t->tex ? t->tex->view : vk_white.view, rm_sampler(st, t->linear));
            p_vkCmdDraw(f->cmd, (uint32_t)cnt, 1, (uint32_t)g_cmd_first[i], 0);
            vk_st.draws++;
        }
        i = j;
    }
    if (rm_plants) {
        MainCB cb;
        memset(&cb, 0, sizeof(cb));
        rm_pipe_bind(rm_pipe(p, RMP_PLPRE, 1, BL_OFF, 1 | VK_COMPARE_OP_GREATER_OR_EQUAL << 1 | 1 << 4));
        rm_bind0(&cb, vk_white.view, vk_smp[1]);
        pl_draw(0);
        if (rm_cloth) cl_draw(0, 3);
        if (rm_wood) wd_draw(0, 5);
        if (rm_seat) { se_draw(0, 2); se_draw(3, 4); }
        if (rm_rock) rc_draw();
        if (rm_palm) pa_draw();
    }
    vk_to(&rm_pre, VK_IMAGE_LAYOUT_SHADER_READ_ONLY_OPTIMAL);
}

// The shadows on everything made of boards (what RMP_FLOOR draws), before the picture: rm_ss.frag
static void rm_board_shadows(void) {
    if (!rm_floor) return;
    int all = 512 * g_gpu_res;
    vk_to(&rm_fln, VK_IMAGE_LAYOUT_COLOR_ATTACHMENT_OPTIMAL);
    vk_to(&rm_flz, VK_IMAGE_LAYOUT_DEPTH_STENCIL_ATTACHMENT_OPTIMAL);
    VkRenderPass p = vk_get_pass(rm_fln.fmt, 1, 1, 0, 0);
    vk_begin_pass(p, vk_get_pass(rm_fln.fmt, 1, 1, 0, 3), vk_get_fb(p, rm_fln.view, rm_flz.view, rm_fln.w, rm_fln.h), rm_fln.w, rm_fln.h, 2);
    MainCB cb;
    memset(&cb, 0, sizeof(cb));
    rm_pipe_bind(rm_pipe(p, RMP_FLGEO, 1, BL_OFF, 1 | VK_COMPARE_OP_GREATER_OR_EQUAL << 1 | 1 << 4));
    rm_view(all, all);
    VkRect2D sc = { { 0, 0 }, { (uint32_t)rm_fln.w, (uint32_t)rm_fln.h } };
    p_vkCmdSetScissor(vk_f()->cmd, 0, 1, &sc);
    rm_bind(vk_white.view, vk_smp[1], vk_white.view);
    rm_bind0(&cb, vk_white.view, vk_smp[1]);
    for (int i = 0; i < 3; i++) fl_draw(i);
    if (rm_wood) { wd_draw(0, 1); wd_draw(2, 4); }
    if (rm_seat) se_draw(0, 1);
    vk_to(&rm_fln, VK_IMAGE_LAYOUT_SHADER_READ_ONLY_OPTIMAL);
    vk_to(&rm_flz, VK_IMAGE_LAYOUT_SHADER_READ_ONLY_OPTIMAL);
    vk_to(&rm_ss, VK_IMAGE_LAYOUT_COLOR_ATTACHMENT_OPTIMAL);
    p = vk_get_pass(rm_ss.fmt, 1, 0, 0, 0);
    vk_begin_pass(p, vk_get_pass(rm_ss.fmt, 1, 0, 0, 1), vk_get_fb(p, rm_ss.view, 0, rm_ss.w, rm_ss.h), rm_ss.w, rm_ss.h, 0);
    rm_pipe_bind(rm_pipe(p, RMP_SS, 1, BL_OFF, 0));
    rm_view(rm_ss.w, rm_ss.h);
    rm_bind0(&cb, rm_fln.view, vk_smp[6]);
    rm_bind(rm_flz.view, vk_smp[6], vk_white.view);
    float pc[8] = { 0 };
    rm_push(pc);
    p_vkCmdDraw(vk_f()->cmd, 3, 1, 0, 0);
    vk_to(&rm_ss, VK_IMAGE_LAYOUT_SHADER_READ_ONLY_OPTIMAL);
}

// What the water shows: the surroundings once more, upside down. From the list of what throws shadows, so that things
// beside and above the picture are in it as well, and from the shapes of the new look.
#define RM_SEA 1.31f
static struct { VTex *e; uint64_t key; } rm_part[RM_GONE];  // textures of the parts drawn in place of the game's, by rm_plank()
static void rm_mirror_part(int plank, float light) {
    MainCB cb;
    memset(&cb, 0, sizeof(cb));
    VTex *e = plank ? rm_part[plank].e : NULL;
    if (e && !(e->used && e->key == rm_part[plank].key)) e = NULL;
    VImg *m = e ? e->hd.img && g_cfg.texpack ? &e->hd : &e->tex : &vk_white;
    cb.f0[0] = e != NULL; cb.f1[0] = 1;
    cb.vp[0] = plank && !e ? 0.35f : light;
    rm_bind0(&cb, m->view, vk_smp[1]);
}
static void rm_mirror_cast(const RmTex *t, int blend, int dbl, VImg *m, VkSampler s) {
    MainCB cb;
    memset(&cb, 0, sizeof(cb));
    cb.f0[0] = m != &vk_white; cb.f0[3] = dbl; cb.f1[0] = rm_kind(t) == 1; cb.f1[1] = blend;
    cb.vp[0] = rm_kind(t) == 8 ? 1.0f : 1.35f;
    rm_bind0(&cb, m->view, s);
}
// Where the picture has water: only there something is mirrored. The waves bend the light, so the places around it count too.
static void rm_water(void) {
    float *b = rm_wat, m = 60;
    b[0] = b[1] = 1e9f; b[2] = b[3] = -1e9f;
    for (int i = 0; i < g_ncmds; i++) {
        if (rm_kind(&rm_st[g_cmds[i].state]) != 2) continue;
        const GV *v = vk_gv + g_cmd_first[i];
        for (int k = 0; k < g_cmd_count[i]; k++) { b[0] = fminf(b[0], v[k].x); b[1] = fminf(b[1], v[k].y); b[2] = fmaxf(b[2], v[k].x); b[3] = fmaxf(b[3], v[k].y); }
    }
    if (b[0] > 484 || b[1] > 276 || b[2] < -4 || b[3] < -4) { b[0] = b[1] = 0; b[2] = b[3] = -1; return; }
    const float x0 = 240 - 256 / 0.92f - 1, x1 = 240 + 256 / 0.92f + 1, y0 = 136 - 256 / 0.92f - 1, y1 = 136 + 256 / 0.92f + 1;
    if (strchr(rm_opt(), 'W')) { b[0] = x0; b[1] = y0; b[2] = x1; b[3] = y1; return; }
    b[0] = fmaxf(fmaxf(b[0], 0) - m, x0); b[1] = fmaxf(fmaxf(b[1], 0) - m, y0); b[2] = fminf(fminf(b[2], 480) + m, x1); b[3] = fminf(fminf(b[3], 272) + m, y1);
}
static void rm_mirror(void) {
    VFrame *f = vk_f();
    int sea = rm_wat[2] > rm_wat[0];
    for (int i = 0; i < g_nstates; i++) {
        int k = rm_floor ? rm_plank(&rm_st[i]) : 0;
        if (k && k < RM_GONE && rm_st[i].e) { rm_part[k].e = rm_st[i].e; rm_part[k].key = rm_st[i].e->key; }
    }
    if (!sea) { vk_to(&rm_mir, VK_IMAGE_LAYOUT_SHADER_READ_ONLY_OPTIMAL); return; }
    for (int k = 1; k < RM_GONE; k++) {
        VTex *e = rm_part[k].e;
        if (e && e->used && e->key == rm_part[k].key) { e->used_frame = g_gpu_frame; vk_to(e->hd.img && g_cfg.texpack ? &e->hd : &e->tex, VK_IMAGE_LAYOUT_SHADER_READ_ONLY_OPTIMAL); }
    }
    vk_to(&rm_mir, VK_IMAGE_LAYOUT_COLOR_ATTACHMENT_OPTIMAL);
    vk_to(&rm_mirz, VK_IMAGE_LAYOUT_DEPTH_STENCIL_ATTACHMENT_OPTIMAL);
    VkRenderPass p = vk_get_pass(rm_mir.fmt, 1, 1, 0, 0);
    float q[4];
    for (int k = 0; k < 4; k++) { q[k] = ((rm_wat[k] - (k & 1 ? 136 : 240)) * 0.92f + 256) / 512 * rm_mir.w; if (q[k] < 0) q[k] = 0; if (q[k] > rm_mir.w) q[k] = (float)rm_mir.w; }
    VkRect2D part = { { (int)q[0], (int)q[1] }, { 0, 0 } };
    part.extent.width = (uint32_t)(ceilf(q[2]) - part.offset.x); part.extent.height = (uint32_t)(ceilf(q[3]) - part.offset.y);
    vk_part = part;
    vk_begin_pass(p, vk_get_pass(rm_mir.fmt, 1, 1, 0, 3), vk_get_fb(p, rm_mir.view, rm_mirz.view, rm_mir.w, rm_mir.h), rm_mir.w, rm_mir.h, 2);
    memset(&vk_part, 0, sizeof(vk_part));
    rm_view(rm_mir.w, rm_mir.h);
    p_vkCmdSetScissor(f->cmd, 0, 1, &part);
    MainCB cb;
    memset(&cb, 0, sizeof(cb));
    cb.f0[0] = rm_mir.w;
    rm_pipe_bind(rm_pipe(p, RMP_MIRSKY, 1, BL_OFF, 0));
    rm_bind(vk_white.view, vk_smp[1], vk_white.view);
    rm_bind0(&cb, vk_white.view, vk_smp[1]);
    p_vkCmdDraw(f->cmd, 3, 1, 0, 0);
    const int z = 1 | VK_COMPARE_OP_GREATER_OR_EQUAL << 1 | 1 << 4;
    rm_pipe_bind(rm_pipe(p, RMP_MIR, 1, BL_OFF, z));
    p_vkCmdBindVertexBuffers(f->cmd, 0, 1, &rm_cvb, &rm_cvo);
    vk_vb_bound = 0;
    for (int i = 0; i < g_ncastg; i++) {
        const CastG *g = &g_castg[i];
        const RmTex *t = &rm_cg[i];
        int kind = rm_kind(t);
        if (!g->count || (kind >= 2 && kind != 8) || (t->mat && t->mat->id >> 32 == 0x717fc902u) || (rm_floor && rm_plank(t))) continue;
        rm_mirror_cast(t, g->st.P.atest || g->st.P.blend, g->st.P.dbl, t->tex ? t->tex : &vk_white, rm_sampler(&g->st, t->linear));
        p_vkCmdDraw(f->cmd, (uint32_t)g->count, 1, (uint32_t)g->first, 0);
        vk_st.draws++;
    }
    if (rm_kvb) {
        p_vkCmdBindVertexBuffers(f->cmd, 0, 1, &rm_kvb, &rm_kvo);
        for (int i = 0, at = 0; i < RM_KEEPS; i++) {
            const RmKeep *e = &rm_keep[i];
            if (!rm_missing(e)) continue;
            VTex *t = (VTex *)e->tex;
            RmTex q = { 0 };
            if (t) q.mat = t->rm_mat;
            rm_mirror_cast(&q, 1, 0, t ? t->hd.img && g_cfg.texpack ? &t->hd : &t->tex : &vk_white, vk_smp[(e->linear ? 1 : 0) | (e->wrap_u ? 0 : 2) | (e->wrap_v ? 0 : 4)]);
            p_vkCmdDraw(f->cmd, (uint32_t)e->count, 1, (uint32_t)at, 0);
            vk_st.draws++;
            at += e->count;
        }
    }
    if (rm_plants) {
        rm_pipe_bind(rm_pipe(p, RMP_MIRPL, 1, BL_OFF, z));
        rm_mirror_part(0, 1.1f);
        pl_draw(2);
        if (rm_palm) pa_draw();
        if (rm_floor) fl_draw(3);
        if (rm_cloth) cl_draw(2, 3);
        if (rm_wood) wd_draw(4, 5);
        if (rm_floor) { rm_mirror_part(1, 1.0f); fl_draw(0); rm_mirror_part(3, 1.0f); fl_draw(2); }
        for (int k = 0; k < 2 && rm_cloth; k++) { rm_mirror_part(4 + k, 1.3f); cl_draw(k, k + 1); }
        for (int k = 0; k < 4 && rm_wood; k++) { rm_mirror_part(7 + k, k == 1 ? 1.7f : 1.2f); wd_draw(k, k + 1); }
        for (int k = 0; k < 3 && rm_seat; k++) { rm_mirror_part(11 + k, 1.3f); se_draw(k ? k * 2 - 1 : 0, k ? k * 2 : 1); }
    }
    vk_to(&rm_mir, VK_IMAGE_LAYOUT_SHADER_READ_ONLY_OPTIMAL);
}

static GV *rm_to_gv;  // where the corners are copied to
static RV *rm_to_rv;
static int rm_ngv;
static void rm_job_copy(int k) {
    (void)k;
    for (int p; (p = next_part()) * JOB_CMDS < g_ncmds;) {
        int a = p * JOB_CMDS, b = a + JOB_CMDS < g_ncmds ? a + JOB_CMDS : g_ncmds, from = g_cmd_first[a], to = b < g_ncmds ? g_cmd_first[b] : rm_ngv;
        memcpy(rm_to_gv + from, vk_gv + from, sizeof(GV) * (size_t)(to - from));
        for (int i = a; i < b; i++) if (g_cmdr[i].kind) memcpy(rm_to_rv + g_cmd_first[i], g_cmdr[i].v, sizeof(RV) * 3);
    }
}
// called by vk_flush before it draws; nv: corners in vk_gv
static void rm_prepare(int nv) {
    rm_active = rm_plants = rm_floor = rm_cloth = rm_wood = rm_palm = rm_seat = rm_rock = cl_on = 0;
    if (!g_rm_on) return;
#ifndef __ANDROID__
    if (rm_lite_on != g_cfg.remaster_light) {
        rm_lite_on = g_cfg.remaster_light;
        if (rm_ok > 0) { vk_img_free(&rm_sh); if (!rm_shadow_make()) rm_ok = -1; }
    }
#endif
    int solid = 0;
    for (int i = 0; i < g_ncmds; i++) solid += g_cmdr[i].kind == 2;
    if (solid < 200 || !rm_cam_set || !rm_init() || !rm_targets()) return;
    rk_upload();
    for (int i = 0; i < g_nstates; i++) {
        rm_resolve(&g_states[i], &rm_st[i], 1);
        if (rm_st[i].mat && !rm_st[i].mat->shared) rm_seen = g_flush_id;
        if (rm_st[i].tex) vk_to(rm_st[i].tex, VK_IMAGE_LAYOUT_SHADER_READ_ONLY_OPTIMAL);
    }
    for (int i = 0; i < g_ncastg; i++) {
        rm_resolve(&g_castg[i].st, &rm_cg[i], 0);
        rb_learn(g_castg[i].st.tex.addr, rm_cg[i].mat != NULL, rm_cg[i].mat ? rm_cg[i].mat->round : 0);
        if (rm_cg[i].tex) vk_to(rm_cg[i].tex, VK_IMAGE_LAYOUT_SHADER_READ_ONLY_OPTIMAL);
    }
    vk_to(&vk_white, VK_IMAGE_LAYOUT_SHADER_READ_ONLY_OPTIMAL);
    rm_constants();
    rm_plants = rm_seen == g_flush_id && !strchr(rm_opt(), 'p') && pl_ready();
    if (rm_plants) vk_ms4_until = g_flush_id + 900;  // also through the pauses between two pictures of the place
    rm_floor = rm_plants && !strchr(rm_opt(), 'f') && fl_ready();
    rm_cloth = cl_on = rm_floor && !strchr(rm_opt(), 'n') && cl_ready();
    rm_wood = rm_floor && !strchr(rm_opt(), 'h') && wd_ready();
    rm_palm = rm_floor && !strchr(rm_opt(), 'b') && pa_ready();
    rm_seat = rm_floor && !strchr(rm_opt(), 'c') && se_ready();
    rm_rock = 0;
    for (int i = 0; i < g_nstates; i++) if (rm_st[i].mat && rm_st[i].mat->id == RC_ID) rm_rock = rm_floor && !strchr(rm_opt(), 'i') && rc_ready();
    rm_c.sky[3] = RM_SEA;
    rm_c.bounce[3] = !strchr(rm_opt(), 'w');
    vk_to(&rm_mir, VK_IMAGE_LAYOUT_SHADER_READ_ONLY_OPTIMAL);
    vk_to(&rm_ss, VK_IMAGE_LAYOUT_SHADER_READ_ONLY_OPTIMAL);
    rm_slice = (rm_slice + 1) % RM_SLICES;
    memcpy(rm_ubmap + rm_ubstep * (VkDeviceSize)rm_slice, &rm_c, sizeof(rm_c));
    // the corners once more in one piece, with their places in the world
    uint8_t *d = vk_alloc((sizeof(GV) + sizeof(RV)) * (size_t)nv, 16, &rm_vb, &rm_gvo);
    rm_rvo = rm_gvo + sizeof(GV) * (VkDeviceSize)nv;
    rm_to_gv = (GV *)d; rm_to_rv = (RV *)(d + sizeof(GV) * (size_t)nv); rm_ngv = nv;
    run_job(rm_job_copy);
    vk_mark("before");
    rm_water();
    pl_look(PLW_EYE);
    if (rm_c.bounce[3] > 0 && rm_wat[2] > rm_wat[0]) pl_look(PLW_MIRROR);
    if (strchr(rm_opt(), 'S')) pl_neye = 0;
    pl_look(PLW_SUN);
    rm_shadow_map();
    pl_look(PLW_EYE);
    vk_mark("shadows");
    pl_look(PLW_SMALL);
    rm_pre_pass();
    pl_look(PLW_EYE);
    vk_mark("depth");
    rm_board_shadows();
    vk_mark("boards");
    pl_look(PLW_MIRROR);
    if (rm_c.bounce[3] > 0) rm_mirror();
    pl_look(PLW_EYE);
    vk_mark("mirror");
    // rm_ao[1] is read by the first step's set but not used there
    rm_full(&rm_ao[0], RMP_AO, vk_white.view, 0, 0);
    vk_mark("ao");
    rm_full(&rm_ao[1], RMP_BLUR, rm_ao[0].view, 1, 0);
    rm_full(&rm_ao[0], RMP_BLUR, rm_ao[1].view, 0, 1);
    vk_mark("blur");
    vk_bound = 0;
    rm_active = 1;
}
// after the queue: does the next picture need the data?
static void rm_after(void) {
    g_rm_on = g_cfg.remaster == 2 || (g_cfg.remaster && rm_seen && g_flush_id - rm_seen < 8);
    rm_cam_set = 0;
    rm_serial++;
    rk_drawn = 0;
    if (!g_rm_on) rm_forget();
}
