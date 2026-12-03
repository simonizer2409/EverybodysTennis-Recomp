// Vulkan backend (Android and Windows), same structure as render_gpu.inc: the CPU side of render.c prepares
// screen-space primitives, this draws them into render targets of 512N x 512N pixels, kept in step with VRAM
// (see the comment at the top of render_gpu.inc).
//
// Per frame there are two command buffers: "up" (texture uploads, runs first) and "cmd" (drawing). Vertices,
// constants and upload data come from memory blocks of the frame, which are reused when the frame is done.

#define VK_NO_PROTOTYPES
#ifdef __ANDROID__
#define VK_USE_PLATFORM_ANDROID_KHR
#include <android/native_window.h>
#else
#define VK_USE_PLATFORM_WIN32_KHR
#endif
#include <vulkan/vulkan.h>
#include "vk/shaders.h"

#define VK_FUNCS_I(X) X(vkEnumeratePhysicalDevices) X(vkGetPhysicalDeviceProperties) X(vkGetPhysicalDeviceFeatures) \
    X(vkGetPhysicalDeviceQueueFamilyProperties) X(vkGetPhysicalDeviceMemoryProperties) X(vkGetPhysicalDeviceFormatProperties) \
    X(vkEnumerateDeviceExtensionProperties) X(vkCreateDevice) X(vkGetDeviceProcAddr) X(vkDestroySurfaceKHR) X(vkDestroyInstance) \
    X(vkGetPhysicalDeviceSurfaceSupportKHR) X(vkGetPhysicalDeviceSurfaceCapabilitiesKHR) X(vkGetPhysicalDeviceSurfaceFormatsKHR) \
    X(vkGetPhysicalDeviceSurfacePresentModesKHR)
#define VK_FUNCS_D(X) X(vkGetDeviceQueue) X(vkDeviceWaitIdle) X(vkQueueSubmit) X(vkCreateFence) X(vkResetFences) X(vkWaitForFences) \
    X(vkCreateSemaphore) X(vkDestroySemaphore) X(vkCreateCommandPool) X(vkAllocateCommandBuffers) X(vkResetCommandBuffer) X(vkBeginCommandBuffer) \
    X(vkEndCommandBuffer) X(vkAllocateMemory) X(vkFreeMemory) X(vkMapMemory) X(vkCreateBuffer) X(vkGetBufferMemoryRequirements) \
    X(vkBindBufferMemory) X(vkCreateImage) X(vkDestroyImage) X(vkGetImageMemoryRequirements) X(vkBindImageMemory) X(vkCreateImageView) \
    X(vkDestroyImageView) X(vkCreateSampler) X(vkCreateShaderModule) X(vkCreateDescriptorSetLayout) X(vkCreatePipelineLayout) \
    X(vkCreateDescriptorPool) X(vkResetDescriptorPool) X(vkAllocateDescriptorSets) X(vkUpdateDescriptorSets) X(vkCreateRenderPass) \
    X(vkCreateFramebuffer) X(vkDestroyFramebuffer) X(vkCreateGraphicsPipelines) X(vkCreatePipelineCache) X(vkCmdPipelineBarrier) \
    X(vkCmdBeginRenderPass) X(vkCmdEndRenderPass) X(vkCmdBindPipeline) X(vkCmdBindDescriptorSets) X(vkCmdBindVertexBuffers) \
    X(vkCmdSetViewport) X(vkCmdSetScissor) X(vkCmdSetBlendConstants) X(vkCmdDraw) X(vkCmdCopyBufferToImage) X(vkCmdCopyImageToBuffer) \
    X(vkCmdCopyImage) X(vkCmdResolveImage) X(vkCmdClearColorImage) X(vkCmdClearDepthStencilImage) X(vkCreateSwapchainKHR) \
    X(vkDestroySwapchainKHR) X(vkGetSwapchainImagesKHR) X(vkAcquireNextImageKHR) X(vkQueuePresentKHR)
#define X(n) static PFN_##n p_##n;
VK_FUNCS_I(X) VK_FUNCS_D(X)
#undef X

typedef struct {
    VkImage img;
    VkImageView view;
    VkDeviceMemory mem;
    int w, h;
    VkFormat fmt;
    VkImageLayout lay;
    VkImageAspectFlags asp;
} VImg;

typedef struct { VkBuffer buf; VkDeviceMemory mem; uint8_t *map; VkDeviceSize size, pos; } VChunk;
typedef struct { VImg img; VkFramebuffer fb; } VTrash;
typedef struct { VkImageView view; VkSampler smp; VkBuffer buf; VkDescriptorSet set; } VSet;
#define VK_FRAMES 3
#define MAX_CHUNKS 64
#define MAX_POOLS 32
#define SETS_PER_POOL 1024
#define SET_HASH 4096
typedef struct {
    VkCommandBuffer cmd, up;
    VkFence fence;
    VkSemaphore acq;
    int pending;
    VChunk ch[MAX_CHUNKS];
    int nch, curch;
    VkDescriptorPool pool[MAX_POOLS];
    int npool, curpool, poolused;
    VSet set[SET_HASH];
    VTrash *trash;
    int ntrash, captrash;
} VFrame;

static VkInstance vki;
static VkPhysicalDevice vkp;
static VkDevice vkd;
static VkQueue vkq;
static uint32_t vkqf;
static VkPhysicalDeviceMemoryProperties vk_memp;
static VkPhysicalDeviceLimits vk_lim;
static int vk_dual, vk_aniso_ok;
static VkFormat vk_depth_fmt;
static VkCommandPool vk_cpool;
static VkDescriptorSetLayout vk_dsl;
static VkPipelineLayout vk_pl;
static VkPipelineCache vk_pcache;
static VkSampler vk_smp[2][8];  // plain, anisotropic; bit0 linear, bit1 clamp u, bit2 clamp v
static VFrame vk_fr[VK_FRAMES];
static int vk_fi, vk_rec, vk_lost;
static VkRenderPass vk_pass;       // the pass being recorded (0: none)
static VkFramebuffer vk_pass_fb;
static VkPipeline vk_bound;
static VkSurfaceKHR vk_surf;
static VkSwapchainKHR vk_sc;
static VkFormat vk_sc_fmt;
static VkExtent2D vk_ext;
static VkImage vk_sc_img[8];
static VkImageView vk_sc_view[8];
static VkFramebuffer vk_sc_fb[8];
static VkSemaphore vk_sc_done[8];
static uint32_t vk_sc_n;
static int vk_sc_old;              // make a new swap chain at the next picture

static void vk_check(VkResult r, const char *what) {
    if (r == VK_SUCCESS || r == VK_SUBOPTIMAL_KHR) return;
    if (r == VK_ERROR_DEVICE_LOST) { vk_lost = 1; fatal("Vulkan: the graphics driver stopped (%s)", what); }
    fatal("Vulkan: %s failed (%d)", what, (int)r);
}

static uint32_t vk_memtype(uint32_t bits, VkMemoryPropertyFlags want) {
    for (uint32_t i = 0; i < vk_memp.memoryTypeCount; i++)
        if ((bits >> i & 1) && (vk_memp.memoryTypes[i].propertyFlags & want) == want) return i;
    return ~0u;
}

// ---------------------------------------------------------------- frames

static VFrame *vk_f(void) { return &vk_fr[vk_fi]; }

static void vk_img_destroy(VImg *m) {
    if (m->view) p_vkDestroyImageView(vkd, m->view, NULL);
    if (m->img) p_vkDestroyImage(vkd, m->img, NULL);
    if (m->mem) p_vkFreeMemory(vkd, m->mem, NULL);
}
static void vk_trash(const VImg *m, VkFramebuffer fb) {
    VFrame *f = vk_f();
    if (f->ntrash == f->captrash) { f->captrash = f->captrash ? f->captrash * 2 : 64; f->trash = realloc(f->trash, sizeof(VTrash) * (size_t)f->captrash); }
    VTrash *t = &f->trash[f->ntrash++];
    memset(t, 0, sizeof(*t));
    if (m) t->img = *m;
    t->fb = fb;
}

static void vk_begin(void) {
    if (vk_rec) return;
    VFrame *f = vk_f();
    if (f->pending) { vk_check(p_vkWaitForFences(vkd, 1, &f->fence, VK_TRUE, 5000000000ull), "waiting for a frame"); f->pending = 0; }
    p_vkResetFences(vkd, 1, &f->fence);
    for (int i = 0; i < f->ntrash; i++) {
        if (f->trash[i].fb) p_vkDestroyFramebuffer(vkd, f->trash[i].fb, NULL);
        vk_img_destroy(&f->trash[i].img);
    }
    f->ntrash = 0;
    for (int i = 0; i < f->nch; i++) f->ch[i].pos = 0;
    f->curch = 0;
    for (int i = 0; i < f->npool; i++) p_vkResetDescriptorPool(vkd, f->pool[i], 0);
    f->curpool = f->poolused = 0;
    memset(f->set, 0, sizeof(f->set));
    VkCommandBufferBeginInfo bi = { VK_STRUCTURE_TYPE_COMMAND_BUFFER_BEGIN_INFO };
    bi.flags = VK_COMMAND_BUFFER_USAGE_ONE_TIME_SUBMIT_BIT;
    p_vkBeginCommandBuffer(f->cmd, &bi);
    p_vkBeginCommandBuffer(f->up, &bi);
    vk_rec = 1;
    vk_bound = 0;
}

static void vk_end_pass(void) {
    if (!vk_pass) return;
    p_vkCmdEndRenderPass(vk_f()->cmd);
    vk_pass = 0;
    vk_pass_fb = 0;
}

static void vk_submit(VkSemaphore wait, VkSemaphore done, int wait_idle) {
    if (!vk_rec) return;
    VFrame *f = vk_f();
    vk_end_pass();
    p_vkEndCommandBuffer(f->up);
    p_vkEndCommandBuffer(f->cmd);
    VkCommandBuffer cb[2] = { f->up, f->cmd };
    VkPipelineStageFlags st = VK_PIPELINE_STAGE_COLOR_ATTACHMENT_OUTPUT_BIT;
    VkSubmitInfo si = { VK_STRUCTURE_TYPE_SUBMIT_INFO };
    si.commandBufferCount = 2; si.pCommandBuffers = cb;
    if (wait) { si.waitSemaphoreCount = 1; si.pWaitSemaphores = &wait; si.pWaitDstStageMask = &st; }
    if (done) { si.signalSemaphoreCount = 1; si.pSignalSemaphores = &done; }
    vk_check(p_vkQueueSubmit(vkq, 1, &si, f->fence), "submit");
    f->pending = 1;
    vk_rec = 0;
    if (wait_idle) { vk_check(p_vkWaitForFences(vkd, 1, &f->fence, VK_TRUE, 5000000000ull), "waiting"); f->pending = 0; }
    else vk_fi = (vk_fi + 1) % VK_FRAMES;
}

// memory of the frame for vertices, constants and uploads
static void *vk_alloc(VkDeviceSize size, VkDeviceSize align, VkBuffer *buf, VkDeviceSize *off) {
    VFrame *f = vk_f();
    for (;; f->curch++) {
        if (f->curch >= MAX_CHUNKS) fatal("Vulkan: out of upload memory");
        VChunk *c = &f->ch[f->curch];
        if (f->curch >= f->nch) {
            VkBufferCreateInfo bi = { VK_STRUCTURE_TYPE_BUFFER_CREATE_INFO };
            bi.size = size > (4u << 20) ? size : (4u << 20);
            bi.usage = VK_BUFFER_USAGE_VERTEX_BUFFER_BIT | VK_BUFFER_USAGE_UNIFORM_BUFFER_BIT | VK_BUFFER_USAGE_TRANSFER_SRC_BIT | VK_BUFFER_USAGE_TRANSFER_DST_BIT;
            vk_check(p_vkCreateBuffer(vkd, &bi, NULL, &c->buf), "create buffer");
            VkMemoryRequirements mr;
            p_vkGetBufferMemoryRequirements(vkd, c->buf, &mr);
            VkMemoryAllocateInfo ai = { VK_STRUCTURE_TYPE_MEMORY_ALLOCATE_INFO };
            ai.allocationSize = mr.size;
            ai.memoryTypeIndex = vk_memtype(mr.memoryTypeBits, VK_MEMORY_PROPERTY_HOST_VISIBLE_BIT | VK_MEMORY_PROPERTY_HOST_COHERENT_BIT);
            vk_check(p_vkAllocateMemory(vkd, &ai, NULL, &c->mem), "allocate memory");
            p_vkBindBufferMemory(vkd, c->buf, c->mem, 0);
            vk_check(p_vkMapMemory(vkd, c->mem, 0, VK_WHOLE_SIZE, 0, (void **)&c->map), "map memory");
            c->size = bi.size;
            c->pos = 0;
            f->nch++;
        }
        VkDeviceSize p = (c->pos + align - 1) / align * align;
        if (p + size <= c->size) { c->pos = p + size; *buf = c->buf; *off = p; return c->map + p; }
    }
}

// ---------------------------------------------------------------- images

static int vk_img_make(VImg *m, int w, int h, VkFormat fmt, VkImageUsageFlags use, int samples) {
    memset(m, 0, sizeof(*m));
    m->w = w; m->h = h; m->fmt = fmt;
    m->asp = use & VK_IMAGE_USAGE_DEPTH_STENCIL_ATTACHMENT_BIT ? VK_IMAGE_ASPECT_DEPTH_BIT : VK_IMAGE_ASPECT_COLOR_BIT;
    VkImageCreateInfo ci = { VK_STRUCTURE_TYPE_IMAGE_CREATE_INFO };
    ci.imageType = VK_IMAGE_TYPE_2D; ci.format = fmt;
    ci.extent.width = (uint32_t)w; ci.extent.height = (uint32_t)h; ci.extent.depth = 1;
    ci.mipLevels = ci.arrayLayers = 1; ci.samples = (VkSampleCountFlagBits)samples; ci.tiling = VK_IMAGE_TILING_OPTIMAL; ci.usage = use;
    if (p_vkCreateImage(vkd, &ci, NULL, &m->img) != VK_SUCCESS) return 0;
    VkMemoryRequirements mr;
    p_vkGetImageMemoryRequirements(vkd, m->img, &mr);
    VkMemoryAllocateInfo ai = { VK_STRUCTURE_TYPE_MEMORY_ALLOCATE_INFO };
    ai.allocationSize = mr.size;
    ai.memoryTypeIndex = vk_memtype(mr.memoryTypeBits, VK_MEMORY_PROPERTY_DEVICE_LOCAL_BIT);
    if (ai.memoryTypeIndex == ~0u) ai.memoryTypeIndex = vk_memtype(mr.memoryTypeBits, 0);
    if (p_vkAllocateMemory(vkd, &ai, NULL, &m->mem) != VK_SUCCESS) { vk_img_destroy(m); memset(m, 0, sizeof(*m)); return 0; }
    p_vkBindImageMemory(vkd, m->img, m->mem, 0);
    VkImageViewCreateInfo vi = { VK_STRUCTURE_TYPE_IMAGE_VIEW_CREATE_INFO };
    vi.image = m->img; vi.viewType = VK_IMAGE_VIEW_TYPE_2D; vi.format = fmt;
    vi.subresourceRange.aspectMask = m->asp; vi.subresourceRange.levelCount = vi.subresourceRange.layerCount = 1;
    if (p_vkCreateImageView(vkd, &vi, NULL, &m->view) != VK_SUCCESS) { vk_img_destroy(m); memset(m, 0, sizeof(*m)); return 0; }
    return 1;
}

static void vk_barrier(VkCommandBuffer cb, VkImage img, VkImageAspectFlags asp, VkImageLayout from, VkImageLayout to) {
    VkImageMemoryBarrier b = { VK_STRUCTURE_TYPE_IMAGE_MEMORY_BARRIER };
    b.srcAccessMask = VK_ACCESS_MEMORY_READ_BIT | VK_ACCESS_MEMORY_WRITE_BIT;
    b.dstAccessMask = VK_ACCESS_MEMORY_READ_BIT | VK_ACCESS_MEMORY_WRITE_BIT;
    b.oldLayout = from; b.newLayout = to;
    b.srcQueueFamilyIndex = b.dstQueueFamilyIndex = VK_QUEUE_FAMILY_IGNORED;
    b.image = img;
    b.subresourceRange.aspectMask = asp; b.subresourceRange.levelCount = b.subresourceRange.layerCount = 1;
    p_vkCmdPipelineBarrier(cb, VK_PIPELINE_STAGE_ALL_COMMANDS_BIT, VK_PIPELINE_STAGE_ALL_COMMANDS_BIT, 0, 0, NULL, 0, NULL, 1, &b);
}

// brings an image into a layout (ends the pass being recorded if something has to be done)
static void vk_to(VImg *m, VkImageLayout l) {
    if (m->lay == l && (l == VK_IMAGE_LAYOUT_SHADER_READ_ONLY_OPTIMAL || l == VK_IMAGE_LAYOUT_COLOR_ATTACHMENT_OPTIMAL ||
                        l == VK_IMAGE_LAYOUT_DEPTH_STENCIL_ATTACHMENT_OPTIMAL)) return;
    vk_end_pass();
    vk_barrier(vk_f()->cmd, m->img, m->asp, m->lay, l);
    m->lay = l;
}
static void vk_clear(VImg *m) {
    vk_to(m, VK_IMAGE_LAYOUT_TRANSFER_DST_OPTIMAL);
    VkImageSubresourceRange r = { m->asp, 0, 1, 0, 1 };
    if (m->asp == VK_IMAGE_ASPECT_COLOR_BIT) {
        VkClearColorValue z = { { 0, 0, 0, 0 } };
        p_vkCmdClearColorImage(vk_f()->cmd, m->img, m->lay, &z, 1, &r);
    } else {
        VkClearDepthStencilValue z = { 0.f, 0 };
        p_vkCmdClearDepthStencilImage(vk_f()->cmd, m->img, m->lay, &z, 1, &r);
    }
}
// rows y0.. of an image from memory; early: in the command buffer that runs before all drawing of the frame
static void vk_upload(VImg *m, const uint32_t *px, int stride, int y0, int rows, int early) {
    VkBuffer b;
    VkDeviceSize off;
    uint8_t *d = vk_alloc((VkDeviceSize)m->w * 4 * rows, 16, &b, &off);
    for (int y = 0; y < rows; y++) memcpy(d + (size_t)y * m->w * 4, px + (size_t)(y0 + y) * stride, (size_t)m->w * 4);
    VkBufferImageCopy c = { 0 };
    c.bufferOffset = off;
    c.imageSubresource.aspectMask = VK_IMAGE_ASPECT_COLOR_BIT; c.imageSubresource.layerCount = 1;
    c.imageOffset.y = y0;
    c.imageExtent.width = (uint32_t)m->w; c.imageExtent.height = (uint32_t)rows; c.imageExtent.depth = 1;
    if (early) {
        VkCommandBuffer cb = vk_f()->up;
        vk_barrier(cb, m->img, m->asp, m->lay, VK_IMAGE_LAYOUT_TRANSFER_DST_OPTIMAL);
        p_vkCmdCopyBufferToImage(cb, b, m->img, VK_IMAGE_LAYOUT_TRANSFER_DST_OPTIMAL, 1, &c);
        vk_barrier(cb, m->img, m->asp, VK_IMAGE_LAYOUT_TRANSFER_DST_OPTIMAL, VK_IMAGE_LAYOUT_SHADER_READ_ONLY_OPTIMAL);
        m->lay = VK_IMAGE_LAYOUT_SHADER_READ_ONLY_OPTIMAL;
        return;
    }
    vk_to(m, VK_IMAGE_LAYOUT_TRANSFER_DST_OPTIMAL);
    p_vkCmdCopyBufferToImage(vk_f()->cmd, b, m->img, m->lay, 1, &c);
}

// ---------------------------------------------------------------- passes, framebuffers, pipelines

typedef struct { VkFormat fmt; int samples, depth, present; VkRenderPass p; } VPass;
static VPass vk_passes[16];
static int vk_npasses;
static VkRenderPass vk_get_pass(VkFormat fmt, int samples, int depth, int present) {
    for (int i = 0; i < vk_npasses; i++) {
        VPass *q = &vk_passes[i];
        if (q->fmt == fmt && q->samples == samples && q->depth == depth && q->present == present) return q->p;
    }
    if (vk_npasses == 16) fatal("Vulkan: too many passes");
    VkAttachmentDescription a[2] = { { 0 } };
    a[0].format = fmt; a[0].samples = (VkSampleCountFlagBits)samples;
    a[0].loadOp = present ? VK_ATTACHMENT_LOAD_OP_CLEAR : VK_ATTACHMENT_LOAD_OP_LOAD; a[0].storeOp = VK_ATTACHMENT_STORE_OP_STORE;
    a[0].stencilLoadOp = VK_ATTACHMENT_LOAD_OP_DONT_CARE; a[0].stencilStoreOp = VK_ATTACHMENT_STORE_OP_DONT_CARE;
    a[0].initialLayout = present ? VK_IMAGE_LAYOUT_UNDEFINED : VK_IMAGE_LAYOUT_COLOR_ATTACHMENT_OPTIMAL;
    a[0].finalLayout = present ? VK_IMAGE_LAYOUT_PRESENT_SRC_KHR : VK_IMAGE_LAYOUT_COLOR_ATTACHMENT_OPTIMAL;
    a[1] = a[0];
    a[1].format = vk_depth_fmt;
    a[1].initialLayout = a[1].finalLayout = VK_IMAGE_LAYOUT_DEPTH_STENCIL_ATTACHMENT_OPTIMAL;
    VkAttachmentReference cr = { 0, VK_IMAGE_LAYOUT_COLOR_ATTACHMENT_OPTIMAL }, dr = { 1, VK_IMAGE_LAYOUT_DEPTH_STENCIL_ATTACHMENT_OPTIMAL };
    VkSubpassDescription s = { 0 };
    s.pipelineBindPoint = VK_PIPELINE_BIND_POINT_GRAPHICS; s.colorAttachmentCount = 1; s.pColorAttachments = &cr;
    if (depth) s.pDepthStencilAttachment = &dr;
    VkSubpassDependency d = { VK_SUBPASS_EXTERNAL, 0, VK_PIPELINE_STAGE_ALL_COMMANDS_BIT, VK_PIPELINE_STAGE_ALL_COMMANDS_BIT,
                              VK_ACCESS_MEMORY_READ_BIT | VK_ACCESS_MEMORY_WRITE_BIT, VK_ACCESS_MEMORY_READ_BIT | VK_ACCESS_MEMORY_WRITE_BIT, 0 };
    VkRenderPassCreateInfo ci = { VK_STRUCTURE_TYPE_RENDER_PASS_CREATE_INFO };
    ci.attachmentCount = depth ? 2 : 1; ci.pAttachments = a; ci.subpassCount = 1; ci.pSubpasses = &s; ci.dependencyCount = 1; ci.pDependencies = &d;
    VPass *q = &vk_passes[vk_npasses++];
    q->fmt = fmt; q->samples = samples; q->depth = depth; q->present = present;
    vk_check(p_vkCreateRenderPass(vkd, &ci, NULL, &q->p), "create pass");
    return q->p;
}

typedef struct { VkImageView c, d; VkRenderPass p; VkFramebuffer fb; } VFb;
static VFb vk_fbs[128];
static int vk_nfbs;
static VkFramebuffer vk_get_fb(VkRenderPass p, VkImageView c, VkImageView d, int w, int h) {
    for (int i = 0; i < vk_nfbs; i++) if (vk_fbs[i].p == p && vk_fbs[i].c == c && vk_fbs[i].d == d) return vk_fbs[i].fb;
    if (vk_nfbs == 128) { vk_trash(NULL, vk_fbs[0].fb); memmove(vk_fbs, vk_fbs + 1, sizeof(VFb) * 127); vk_nfbs--; }
    VkImageView v[2] = { c, d };
    VkFramebufferCreateInfo ci = { VK_STRUCTURE_TYPE_FRAMEBUFFER_CREATE_INFO };
    ci.renderPass = p; ci.attachmentCount = d ? 2 : 1; ci.pAttachments = v; ci.width = (uint32_t)w; ci.height = (uint32_t)h; ci.layers = 1;
    VFb *f = &vk_fbs[vk_nfbs++];
    f->p = p; f->c = c; f->d = d;
    vk_check(p_vkCreateFramebuffer(vkd, &ci, NULL, &f->fb), "create framebuffer");
    return f->fb;
}
static void vk_img_free(VImg *m) {
    if (!m->img) return;
    for (int i = 0; i < vk_nfbs;) {
        if (vk_fbs[i].c == m->view || vk_fbs[i].d == m->view) { vk_trash(NULL, vk_fbs[i].fb); vk_fbs[i] = vk_fbs[--vk_nfbs]; }
        else i++;
    }
    vk_trash(m, 0);
    memset(m, 0, sizeof(*m));
}
static void vk_begin_pass(VkRenderPass p, VkFramebuffer fb, int w, int h, int clear) {
    if (vk_pass == p && vk_pass_fb == fb) return;
    vk_end_pass();
    VkClearValue z = { 0 };
    z.color.float32[3] = 1.f;
    VkRenderPassBeginInfo bi = { VK_STRUCTURE_TYPE_RENDER_PASS_BEGIN_INFO };
    bi.renderPass = p; bi.framebuffer = fb; bi.renderArea.extent.width = (uint32_t)w; bi.renderArea.extent.height = (uint32_t)h;
    if (clear) { bi.clearValueCount = 1; bi.pClearValues = &z; }
    p_vkCmdBeginRenderPass(vk_f()->cmd, &bi, VK_SUBPASS_CONTENTS_INLINE);
    vk_pass = p;
    vk_pass_fb = fb;
}

enum { VS_MAIN, VS_DUAL, VS_QUAD, VS_DOWN, VS_UP, VS_FXAA, VS_UP2, VS_COUNT };
static VkShaderModule vk_mod_vmain, vk_mod_vquad, vk_mod_f[VS_COUNT];
typedef struct { VkRenderPass pass; uint32_t blend; uint16_t samples; uint8_t shader, depth; } VPipeKey;  // blend: en 1, src 5, dst 5, op 3, mask 4; depth: test 1, func 3, write 1
typedef struct { VPipeKey k; VkPipeline p; } VPipe;
#define MAX_VPIPE 1024
static VPipe vk_pipes[MAX_VPIPE];
static int vk_npipes;

static VkPipeline vk_get_pipe(const VPipeKey *k) {
    static int last;
    if (last < vk_npipes && !memcmp(&vk_pipes[last].k, k, sizeof(*k))) return vk_pipes[last].p;
    for (int i = 0; i < vk_npipes; i++) if (!memcmp(&vk_pipes[i].k, k, sizeof(*k))) { last = i; return vk_pipes[i].p; }
    if (vk_npipes == MAX_VPIPE) fatal("Vulkan: too many pipelines");
    int quad = k->shader >= VS_QUAD;
    VkPipelineShaderStageCreateInfo st[2] = { { VK_STRUCTURE_TYPE_PIPELINE_SHADER_STAGE_CREATE_INFO }, { VK_STRUCTURE_TYPE_PIPELINE_SHADER_STAGE_CREATE_INFO } };
    st[0].stage = VK_SHADER_STAGE_VERTEX_BIT; st[0].module = quad ? vk_mod_vquad : vk_mod_vmain; st[0].pName = "main";
    st[1].stage = VK_SHADER_STAGE_FRAGMENT_BIT; st[1].module = vk_mod_f[k->shader]; st[1].pName = "main";
    VkVertexInputBindingDescription vb = { 0, quad ? sizeof(QV) : sizeof(GV), VK_VERTEX_INPUT_RATE_VERTEX };
    VkVertexInputAttributeDescription va_m[4] = { { 0, 0, VK_FORMAT_R32G32B32A32_SFLOAT, 0 }, { 1, 0, VK_FORMAT_R32G32_SFLOAT, 16 },
                                                  { 2, 0, VK_FORMAT_R32G32B32A32_SFLOAT, 24 }, { 3, 0, VK_FORMAT_R32_SFLOAT, 40 } };
    VkVertexInputAttributeDescription va_q[2] = { { 0, 0, VK_FORMAT_R32G32_SFLOAT, 0 }, { 1, 0, VK_FORMAT_R32G32_SFLOAT, 8 } };
    VkPipelineVertexInputStateCreateInfo vi = { VK_STRUCTURE_TYPE_PIPELINE_VERTEX_INPUT_STATE_CREATE_INFO };
    vi.vertexBindingDescriptionCount = 1; vi.pVertexBindingDescriptions = &vb;
    vi.vertexAttributeDescriptionCount = quad ? 2 : 4; vi.pVertexAttributeDescriptions = quad ? va_q : va_m;
    VkPipelineInputAssemblyStateCreateInfo ia = { VK_STRUCTURE_TYPE_PIPELINE_INPUT_ASSEMBLY_STATE_CREATE_INFO };
    ia.topology = quad ? VK_PRIMITIVE_TOPOLOGY_TRIANGLE_STRIP : VK_PRIMITIVE_TOPOLOGY_TRIANGLE_LIST;
    VkPipelineViewportStateCreateInfo vs = { VK_STRUCTURE_TYPE_PIPELINE_VIEWPORT_STATE_CREATE_INFO };
    vs.viewportCount = vs.scissorCount = 1;
    VkPipelineRasterizationStateCreateInfo rs = { VK_STRUCTURE_TYPE_PIPELINE_RASTERIZATION_STATE_CREATE_INFO };
    rs.polygonMode = VK_POLYGON_MODE_FILL; rs.cullMode = VK_CULL_MODE_NONE; rs.lineWidth = 1.f;
    VkPipelineMultisampleStateCreateInfo ms = { VK_STRUCTURE_TYPE_PIPELINE_MULTISAMPLE_STATE_CREATE_INFO };
    ms.rasterizationSamples = (VkSampleCountFlagBits)k->samples;
    VkPipelineDepthStencilStateCreateInfo ds = { VK_STRUCTURE_TYPE_PIPELINE_DEPTH_STENCIL_STATE_CREATE_INFO };
    ds.depthTestEnable = k->depth & 1; ds.depthCompareOp = (VkCompareOp)(k->depth >> 1 & 7); ds.depthWriteEnable = k->depth >> 4 & 1;
    VkPipelineColorBlendAttachmentState ba = { 0 };
    ba.blendEnable = k->blend & 1;
    ba.srcColorBlendFactor = (VkBlendFactor)(k->blend >> 1 & 31); ba.dstColorBlendFactor = (VkBlendFactor)(k->blend >> 6 & 31);
    ba.colorBlendOp = (VkBlendOp)(k->blend >> 11 & 7);
    ba.srcAlphaBlendFactor = VK_BLEND_FACTOR_ONE; ba.dstAlphaBlendFactor = VK_BLEND_FACTOR_ZERO; ba.alphaBlendOp = VK_BLEND_OP_ADD;
    ba.colorWriteMask = k->blend >> 14 & 15;
    VkPipelineColorBlendStateCreateInfo bs = { VK_STRUCTURE_TYPE_PIPELINE_COLOR_BLEND_STATE_CREATE_INFO };
    bs.attachmentCount = 1; bs.pAttachments = &ba;
    VkDynamicState dy[3] = { VK_DYNAMIC_STATE_VIEWPORT, VK_DYNAMIC_STATE_SCISSOR, VK_DYNAMIC_STATE_BLEND_CONSTANTS };
    VkPipelineDynamicStateCreateInfo di = { VK_STRUCTURE_TYPE_PIPELINE_DYNAMIC_STATE_CREATE_INFO };
    di.dynamicStateCount = 3; di.pDynamicStates = dy;
    VkGraphicsPipelineCreateInfo ci = { VK_STRUCTURE_TYPE_GRAPHICS_PIPELINE_CREATE_INFO };
    ci.stageCount = 2; ci.pStages = st; ci.pVertexInputState = &vi; ci.pInputAssemblyState = &ia; ci.pViewportState = &vs;
    ci.pRasterizationState = &rs; ci.pMultisampleState = &ms; ci.pDepthStencilState = &ds; ci.pColorBlendState = &bs; ci.pDynamicState = &di;
    ci.layout = vk_pl; ci.renderPass = k->pass;
    VPipe *q = &vk_pipes[vk_npipes];
    q->k = *k;
    vk_check(p_vkCreateGraphicsPipelines(vkd, vk_pcache, 1, &ci, NULL, &q->p), "create pipeline");
    last = vk_npipes++;
    return q->p;
}

static void vk_bind(VkImageView view, VkSampler smp, VkBuffer ub, uint32_t uoff) {
    VFrame *f = vk_f();
    uint32_t h = (uint32_t)(((uintptr_t)view >> 4) * 31 ^ ((uintptr_t)smp >> 4) * 17 ^ ((uintptr_t)ub >> 4)) & (SET_HASH - 1);
    VSet *s = NULL;
    for (int i = 0; i < SET_HASH; i++) {
        s = &f->set[(h + (uint32_t)i) & (SET_HASH - 1)];
        if (!s->set) break;
        if (s->view == view && s->smp == smp && s->buf == ub) goto bind;
    }
    if (s->set) fatal("Vulkan: too many descriptor sets");
    if (f->curpool >= f->npool || f->poolused >= SETS_PER_POOL) {
        if (f->curpool < f->npool) f->curpool++;
        f->poolused = 0;
        if (f->curpool >= f->npool) {
            if (f->npool == MAX_POOLS) fatal("Vulkan: too many descriptor pools");
            VkDescriptorPoolSize ps[2] = { { VK_DESCRIPTOR_TYPE_UNIFORM_BUFFER_DYNAMIC, SETS_PER_POOL }, { VK_DESCRIPTOR_TYPE_COMBINED_IMAGE_SAMPLER, SETS_PER_POOL } };
            VkDescriptorPoolCreateInfo ci = { VK_STRUCTURE_TYPE_DESCRIPTOR_POOL_CREATE_INFO };
            ci.maxSets = SETS_PER_POOL; ci.poolSizeCount = 2; ci.pPoolSizes = ps;
            vk_check(p_vkCreateDescriptorPool(vkd, &ci, NULL, &f->pool[f->npool++]), "create descriptor pool");
        }
    }
    VkDescriptorSetAllocateInfo ai = { VK_STRUCTURE_TYPE_DESCRIPTOR_SET_ALLOCATE_INFO };
    ai.descriptorPool = f->pool[f->curpool]; ai.descriptorSetCount = 1; ai.pSetLayouts = &vk_dsl;
    vk_check(p_vkAllocateDescriptorSets(vkd, &ai, &s->set), "allocate descriptor set");
    f->poolused++;
    s->view = view; s->smp = smp; s->buf = ub;
    VkDescriptorBufferInfo bi = { ub, 0, sizeof(MainCB) };
    VkDescriptorImageInfo ii = { smp, view, VK_IMAGE_LAYOUT_SHADER_READ_ONLY_OPTIMAL };
    VkWriteDescriptorSet w[2] = { { VK_STRUCTURE_TYPE_WRITE_DESCRIPTOR_SET }, { VK_STRUCTURE_TYPE_WRITE_DESCRIPTOR_SET } };
    w[0].dstSet = s->set; w[0].descriptorCount = 1; w[0].descriptorType = VK_DESCRIPTOR_TYPE_UNIFORM_BUFFER_DYNAMIC; w[0].pBufferInfo = &bi;
    w[1].dstSet = s->set; w[1].dstBinding = 1; w[1].descriptorCount = 1; w[1].descriptorType = VK_DESCRIPTOR_TYPE_COMBINED_IMAGE_SAMPLER; w[1].pImageInfo = &ii;
    p_vkUpdateDescriptorSets(vkd, 2, w, 0, NULL);
bind:
    p_vkCmdBindDescriptorSets(f->cmd, VK_PIPELINE_BIND_POINT_GRAPHICS, vk_pl, 0, 1, &s->set, 1, &uoff);
}

#define BL_OFF (15u << 14)                                                     // no blending, all channels
#define BL_OF(src, dst, op, mask) (1u | (uint32_t)(src) << 1 | (uint32_t)(dst) << 6 | (uint32_t)(op) << 11 | (uint32_t)(mask) << 14)

static uint32_t vk_quad_blend;
// a rectangle (Vulkan's y points down) into the current pass
static void vk_quad(VkRenderPass pass, int samples, int shader, VkImageView src, int linear, int vw, int vh,
                    float x0, float y0, float x1, float y1, float u0, float v0, float u1, float v1, const float *qb) {
    VFrame *f = vk_f();
    VkBuffer vb, ub;
    VkDeviceSize vo, uo;
    QV v[4] = { { x0, y0, u0, v0 }, { x1, y0, u1, v0 }, { x0, y1, u0, v1 }, { x1, y1, u1, v1 } };
    memcpy(vk_alloc(sizeof(v), 16, &vb, &vo), v, sizeof(v));
    uint8_t *u = vk_alloc(sizeof(MainCB), vk_lim.minUniformBufferOffsetAlignment, &ub, &uo);
    memset(u, 0, sizeof(MainCB));
    memcpy(u, qb, 48);
    VPipeKey k;
    memset(&k, 0, sizeof(k));
    k.pass = pass; k.samples = (uint16_t)samples; k.shader = (uint8_t)shader; k.blend = vk_quad_blend ? vk_quad_blend : BL_OFF;
    VkPipeline p = vk_get_pipe(&k);
    p_vkCmdBindPipeline(f->cmd, VK_PIPELINE_BIND_POINT_GRAPHICS, p);
    vk_bound = p;
    VkViewport vp = { 0, 0, (float)vw, (float)vh, 0, 1 };
    VkRect2D sc = { { 0, 0 }, { (uint32_t)vw, (uint32_t)vh } };
    p_vkCmdSetViewport(f->cmd, 0, 1, &vp);
    p_vkCmdSetScissor(f->cmd, 0, 1, &sc);
    float bf[4] = { 0, 0, 0, 0 };
    p_vkCmdSetBlendConstants(f->cmd, bf);
    p_vkCmdBindVertexBuffers(f->cmd, 0, 1, &vb, &vo);
    vk_bind(src, vk_smp[0][(linear ? 1 : 0) | 6], ub, (uint32_t)uo);
    p_vkCmdDraw(f->cmd, 4, 1, 0, 0);
}
// whole-image step into an image
static void vk_blit(VImg *dst, int samples, int shader, VImg *src, int linear, float y0, float y1, float v0, float v1, float p0, float p1) {
    vk_to(src, VK_IMAGE_LAYOUT_SHADER_READ_ONLY_OPTIMAL);
    vk_to(dst, VK_IMAGE_LAYOUT_COLOR_ATTACHMENT_OPTIMAL);
    VkRenderPass p = vk_get_pass(dst->fmt, samples, 0, 0);
    vk_begin_pass(p, vk_get_fb(p, dst->view, 0, dst->w, dst->h), dst->w, dst->h, 0);
    float qb[12] = { p0, p1 };
    vk_quad(p, samples, shader, src->view, linear, dst->w, dst->h, -1, y0, 1, y1, 0, v0, 1, v1, qb);
}

// ---------------------------------------------------------------- render targets

typedef struct {
    uint32_t base, fbw;
    int fmt, rows, used, force_sync, dirty;
    uint64_t sync_id, last_used;
    int ms_valid, ss_valid, has_ms;
    VImg ms, tex;
} VRT;
typedef struct { uint32_t base; int used; uint64_t last_used; VImg tex; } VDT;
#define MAX_VRT 24
#define MAX_VDT 16
static VRT vk_rt[MAX_VRT];
static VDT vk_dt[MAX_VDT];
static uint64_t vk_rt_clock;
static int vk_ms = 1;
static VImg vk_copy, vk_native, vk_upimg, vk_fx, vk_white;
#define VK_RTF VK_FORMAT_R8G8B8A8_UNORM

static int vk_ms_wanted(void) {
    int s = 1 << g_cfg.msaa;
    if (g_gpu_res_req >= 6 && s > 2) s = 2;
    VkSampleCountFlags ok = vk_lim.framebufferColorSampleCounts & vk_lim.framebufferDepthSampleCounts;
    while (s > 1 && !(ok & (VkSampleCountFlags)s)) s >>= 1;
    return s;
}
static void vk_rt_free(VRT *r) { vk_img_free(&r->ms); vk_img_free(&r->tex); r->used = 0; }
static void vk_reset_targets(void) {
    vk_begin();
    for (int i = 0; i < MAX_VRT; i++) vk_rt_free(&vk_rt[i]);
    for (int i = 0; i < MAX_VDT; i++) { vk_img_free(&vk_dt[i].tex); vk_dt[i].used = 0; }
    vk_img_free(&vk_copy);
    vk_img_free(&vk_fx);
    g_gpu_res = g_gpu_res_req;
    vk_ms = vk_ms_wanted();
    log_msg("gpu: internal resolution %dx (%dx%d), %d samples", g_gpu_res, 480 * g_gpu_res, 272 * g_gpu_res, vk_ms);
}
static VRT *vk_rt_get(uint32_t base, uint32_t fbw, int fmt) {
    int dim = 512 * g_gpu_res, lru = 0;
    for (int i = 0; i < MAX_VRT; i++) {
        VRT *r = &vk_rt[i];
        if (r->used && r->base == base) {
            if (r->fbw != fbw || r->fmt != fmt) { r->fbw = fbw; r->fmt = fmt; r->force_sync = 1; r->rows = 0; }
            r->last_used = ++vk_rt_clock;
            return r;
        }
        if (!r->used) { lru = i; break; }
        if (r->last_used < vk_rt[lru].last_used) lru = i;
    }
    VRT *r = &vk_rt[lru];
    vk_rt_free(r);
    memset(r, 0, sizeof(*r));
    if (!vk_img_make(&r->tex, dim, dim, VK_RTF, VK_IMAGE_USAGE_COLOR_ATTACHMENT_BIT | VK_IMAGE_USAGE_SAMPLED_BIT | VK_IMAGE_USAGE_TRANSFER_SRC_BIT |
                     VK_IMAGE_USAGE_TRANSFER_DST_BIT, 1)) fatal("Vulkan: not enough memory for the picture. Choose a lower resolution.");
    vk_clear(&r->tex);
    r->ss_valid = 1;
    if (vk_ms > 1) {
        if (!vk_img_make(&r->ms, dim, dim, VK_RTF, VK_IMAGE_USAGE_COLOR_ATTACHMENT_BIT | VK_IMAGE_USAGE_TRANSFER_SRC_BIT, vk_ms))
            fatal("Vulkan: not enough memory for anti-aliasing. Turn it off in the launcher.");
        r->has_ms = 1;
    }
    r->used = 1; r->base = base; r->fbw = fbw; r->fmt = fmt; r->force_sync = 1; r->last_used = ++vk_rt_clock;
    return r;
}
static VDT *vk_dt_get(uint32_t base) {
    int dim = 512 * g_gpu_res, lru = 0;
    for (int i = 0; i < MAX_VDT; i++) {
        VDT *d = &vk_dt[i];
        if (d->used && d->base == base) { d->last_used = ++vk_rt_clock; return d; }
        if (!d->used) { lru = i; break; }
        if (d->last_used < vk_dt[lru].last_used) lru = i;
    }
    VDT *d = &vk_dt[lru];
    vk_img_free(&d->tex);
    if (!vk_img_make(&d->tex, dim, dim, vk_depth_fmt, VK_IMAGE_USAGE_DEPTH_STENCIL_ATTACHMENT_BIT | VK_IMAGE_USAGE_TRANSFER_DST_BIT, vk_ms))
        fatal("Vulkan: cannot create a depth buffer");
    vk_clear(&d->tex);
    d->used = 1; d->base = base; d->last_used = ++vk_rt_clock;
    return d;
}
static VRT *vk_rt_containing(uint32_t a) {
    for (int i = 0; i < MAX_VRT; i++) {
        VRT *r = &vk_rt[i];
        if (r->used && r->rows > 0 && a >= r->base && a < r->base + (uint32_t)r->rows * r->fbw * (uint32_t)tbpp(r->fmt)) return r;
    }
    return NULL;
}
static void vk_rt_ss(VRT *r) {
    if (!r->has_ms || r->ss_valid) return;
    vk_to(&r->ms, VK_IMAGE_LAYOUT_TRANSFER_SRC_OPTIMAL);
    vk_to(&r->tex, VK_IMAGE_LAYOUT_TRANSFER_DST_OPTIMAL);
    VkImageResolve c = { 0 };
    c.srcSubresource.aspectMask = c.dstSubresource.aspectMask = VK_IMAGE_ASPECT_COLOR_BIT;
    c.srcSubresource.layerCount = c.dstSubresource.layerCount = 1;
    c.extent.width = (uint32_t)r->tex.w; c.extent.height = (uint32_t)r->tex.h; c.extent.depth = 1;
    p_vkCmdResolveImage(vk_f()->cmd, r->ms.img, r->ms.lay, r->tex.img, r->tex.lay, 1, &c);
    r->ss_valid = 1;
}
static void vk_rt_ms(VRT *r) {
    if (!r->has_ms || r->ms_valid) return;
    vk_blit(&r->ms, vk_ms, VS_QUAD, &r->tex, 0, -1, 1, 0, 1, -1, 0);
    r->ms_valid = 1;
}
static void vk_sync_up(VRT *r, int min_rows) {
    int rows = r->rows > min_rows ? r->rows : min_rows;
    if (rows > 512) rows = 512;
    int bpp = tbpp(r->fmt), w = r->fbw > 512 ? 512 : (int)r->fbw, lo = 1 << 30, hi = -1;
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
    vk_rt_ss(r);
    r->ms_valid = 0;
    rows_decode(r->base, r->fbw, r->fmt, lo, hi);
    vk_upload(&vk_upimg, g_up_buf, 512, lo, hi - lo + 1, 0);
    vk_blit(&r->tex, 1, VS_QUAD, &vk_upimg, 0, lo * 2.f / 512.f - 1.f, (hi + 1) * 2.f / 512.f - 1.f, lo / 512.f, (hi + 1) / 512.f, -1, 0);
    if (rows > r->rows) r->rows = rows;
}
// render target -> VRAM (box filtered down to PSP resolution); waits for the graphics card
static void vk_download(VRT *r) {
    if (!r->dirty || r->rows <= 0) return;
    vk_begin();
    vk_rt_ss(r);
    VImg *src = &r->tex;
    if (g_gpu_res > 1) { vk_blit(&vk_native, 1, VS_DOWN, &r->tex, 0, -1, 1, 0, 1, 1, (float)g_gpu_res); src = &vk_native; }
    vk_to(src, VK_IMAGE_LAYOUT_TRANSFER_SRC_OPTIMAL);
    VkBuffer b;
    VkDeviceSize off;
    const uint8_t *map = vk_alloc(512 * 4 * (VkDeviceSize)r->rows, 16, &b, &off);
    VkBufferImageCopy c = { 0 };
    c.bufferOffset = off;
    c.imageSubresource.aspectMask = VK_IMAGE_ASPECT_COLOR_BIT; c.imageSubresource.layerCount = 1;
    c.imageExtent.width = 512; c.imageExtent.height = (uint32_t)r->rows; c.imageExtent.depth = 1;
    p_vkCmdCopyImageToBuffer(vk_f()->cmd, src->img, src->lay, b, 1, &c);
    VkMemoryBarrier mb = { VK_STRUCTURE_TYPE_MEMORY_BARRIER, NULL, VK_ACCESS_TRANSFER_WRITE_BIT, VK_ACCESS_HOST_READ_BIT };
    p_vkCmdPipelineBarrier(vk_f()->cmd, VK_PIPELINE_STAGE_TRANSFER_BIT, VK_PIPELINE_STAGE_HOST_BIT, 0, 1, &mb, 0, NULL, 0, NULL);
    vk_submit(0, 0, 1);
    int bpp = tbpp(r->fmt), w = r->fbw > 512 ? 512 : (int)r->fbw;
    for (int y = 0; y < r->rows; y++) {
        uint32_t o = (r->base & (VRAM_SPAN - 1)) + (uint32_t)y * r->fbw * bpp;
        if (o + (uint32_t)w * bpp > VRAM_SPAN) break;
        const uint32_t *s = (const uint32_t *)(map + (size_t)y * 512 * 4);
        uint8_t *v = ADDR(r->base + (uint32_t)y * r->fbw * bpp);
        for (int x = 0; x < w; x++) px_encode(v + x * bpp, s[x], r->fmt);
        memcpy(g_mirror + o, v, (size_t)w * bpp);
    }
    r->dirty = 0;
    vk_begin();
}

// ---------------------------------------------------------------- textures

typedef struct {
    uint64_t key, data_hash, checked, used_frame, born;
    int w, h, used, changed, up;
    VImg tex, big;
} VTex;
#define MAX_VTEX 1024
static VTex vk_tex[MAX_VTEX];
static VTex *vk_tex_last;
static size_t vk_big_bytes;
static void vk_big_free(VTex *e) {
    if (!e->up) return;
    vk_big_bytes -= (size_t)e->w * e->up * e->h * e->up * 4;
    vk_img_free(&e->big);
    e->up = 0;
}
static VTex *vk_tex_lookup(const DS *st, float *texs) {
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
    VTex *e = NULL;
    int lru = -1;
    for (int i = 0; i < MAX_VTEX; i++) {
        if (vk_tex[i].used && vk_tex[i].key == key) { e = &vk_tex[i]; break; }
        if (!vk_tex[i].used && lru < 0) lru = i;
    }
    if (e) {
        e->used_frame = g_gpu_frame;
        if (e->checked != g_gpu_frame) {  // contents are checked once per frame
            e->checked = g_gpu_frame;
            uint64_t dh = hash_mem(ADDR(k.addr), bytes);
            if (dh != e->data_hash) {
                e->data_hash = dh;
                e->changed++;
                vk_big_free(e);
                tex_decode(st, w, h);
                vk_upload(&e->tex, g_tex_buf, w, 0, h, 1);
            }
        }
        return vk_tex_last = e;
    }
    if (lru < 0) {
        lru = 0;
        for (int i = 1; i < MAX_VTEX; i++) if (vk_tex[i].used_frame < vk_tex[lru].used_frame) lru = i;
    }
    e = &vk_tex[lru];
    vk_big_free(e);
    VImg old = e->tex;
    int same = old.img && old.w == w && old.h == h && e->used_frame + 2 < g_gpu_frame;
    if (!same) vk_img_free(&e->tex);
    memset(e, 0, sizeof(*e));
    if (same) e->tex = old;
    else if (!vk_img_make(&e->tex, w, h, VK_RTF, VK_IMAGE_USAGE_SAMPLED_BIT | VK_IMAGE_USAGE_TRANSFER_DST_BIT, 1)) return NULL;
    tex_decode(st, w, h);
    vk_upload(&e->tex, g_tex_buf, w, 0, h, 1);
    e->used = 1; e->key = key; e->w = w; e->h = h;
    e->data_hash = hash_mem(ADDR(k.addr), bytes);
    e->checked = e->used_frame = e->born = g_gpu_frame;
    return vk_tex_last = e;
}
// the enlarged version of a texture that never changed, for 2D drawing
static int vk_big_texture(VTex *e) {
    static uint64_t made_frame;
    static int made;
    if (e->up) return 1;
    if (e->changed || g_gpu_frame < e->born + 2) return 0;
    if (made_frame != g_gpu_frame) { made_frame = g_gpu_frame; made = 0; }
    int f = g_gpu_res >= 3 && e->w <= 256 && e->h <= 256 ? 4 : 2;
    if (made >= 4 || e->w > 512 || e->h > 512 || vk_big_bytes > (128u << 20)) return 0;
    VkImageUsageFlags use = VK_IMAGE_USAGE_SAMPLED_BIT | VK_IMAGE_USAGE_COLOR_ATTACHMENT_BIT;
    VImg mid = { 0 };
    if (!vk_img_make(&e->big, e->w * f, e->h * f, VK_RTF, use, 1)) { e->changed = 1; return 0; }
    if (f == 4) {
        if (!vk_img_make(&mid, e->w * 2, e->h * 2, VK_RTF, use, 1)) { vk_img_free(&e->big); e->changed = 1; return 0; }
        vk_blit(&mid, 1, VS_UP2, &e->tex, 0, -1, 1, 0, 1, 1, 0);
    }
    vk_blit(&e->big, 1, VS_UP2, f == 4 ? &mid : &e->tex, 0, -1, 1, 0, 1, 1, 0);
    vk_to(&e->big, VK_IMAGE_LAYOUT_SHADER_READ_ONLY_OPTIMAL);
    vk_img_free(&mid);
    made++;
    e->up = f;
    vk_big_bytes += (size_t)e->w * f * e->h * f * 4;
    return 1;
}
static VImg *vk_copy_of(VImg *m) {
    if (!vk_copy.img && !vk_img_make(&vk_copy, m->w, m->h, VK_RTF, VK_IMAGE_USAGE_SAMPLED_BIT | VK_IMAGE_USAGE_TRANSFER_DST_BIT | VK_IMAGE_USAGE_TRANSFER_SRC_BIT, 1)) return NULL;
    vk_to(m, VK_IMAGE_LAYOUT_TRANSFER_SRC_OPTIMAL);
    vk_to(&vk_copy, VK_IMAGE_LAYOUT_TRANSFER_DST_OPTIMAL);
    VkImageCopy c = { 0 };
    c.srcSubresource.aspectMask = c.dstSubresource.aspectMask = VK_IMAGE_ASPECT_COLOR_BIT;
    c.srcSubresource.layerCount = c.dstSubresource.layerCount = 1;
    c.extent.width = (uint32_t)m->w; c.extent.height = (uint32_t)m->h; c.extent.depth = 1;
    p_vkCmdCopyImage(vk_f()->cmd, m->img, m->lay, vk_copy.img, vk_copy.lay, 1, &c);
    return &vk_copy;
}
static VImg *vk_resolve_texture(const DS *st, MainCB *cb, VRT *cur) {
    uint32_t ta = st->tex.addr & 0x1FFFFFFF;
    VRT *src = vk_rt_containing(ta);
    if (src) {
        if (st->tex.fmt <= 3) {
            if (src->sync_id != g_flush_id) { vk_sync_up(src, 0); src->sync_id = g_flush_id; }
            uint32_t rowb = src->fbw * (uint32_t)tbpp(src->fmt), off = ta - src->base;
            vk_rt_ss(src);
            cb->texs[0] = cb->texs[1] = 1.f / 512.f;
            cb->texs[2] = (float)((off % rowb) / (uint32_t)tbpp(src->fmt));
            cb->texs[3] = (float)(off / rowb);
            cb->texr[0] = (float)st->tex.w; cb->texr[1] = (float)st->tex.h;
            cb->texr[2] = st->wrap_u ? 0.f : 1.f; cb->texr[3] = st->wrap_v ? 0.f : 1.f;
            return src == cur ? vk_copy_of(&cur->tex) : &src->tex;
        }
        vk_download(src);
    }
    VTex *e = vk_tex_lookup(st, cb->texs);
    return e ? &e->tex : NULL;
}

// ---------------------------------------------------------------- drawing a queue

// PSP blend factors. What the source is multiplied with happens in the shader (*srcmul); factors of the
// destination that Vulkan does not have use the second shader colour (*src1) if the device has it.
static int vk_src_factor(int sel, uint32_t fix, int *srcmul) {
    static const int tab[6] = { VK_BLEND_FACTOR_DST_COLOR, VK_BLEND_FACTOR_ONE_MINUS_DST_COLOR, VK_BLEND_FACTOR_SRC_ALPHA,
                                VK_BLEND_FACTOR_ONE_MINUS_SRC_ALPHA, VK_BLEND_FACTOR_DST_ALPHA, VK_BLEND_FACTOR_ONE_MINUS_DST_ALPHA };
    if (sel < 6) return tab[sel];
    if (sel == 6 || sel == 7) { *srcmul = sel - 5; return VK_BLEND_FACTOR_ONE; }
    if (sel == 8) return VK_BLEND_FACTOR_DST_ALPHA;
    if (sel == 9) return VK_BLEND_FACTOR_ONE_MINUS_DST_ALPHA;
    fix &= 0xFFFFFF;
    if (fix == 0xFFFFFF) return VK_BLEND_FACTOR_ONE;
    if (fix == 0) return VK_BLEND_FACTOR_ZERO;
    *srcmul = 3;
    return VK_BLEND_FACTOR_ONE;
}
static int vk_dst_factor(int sel, uint32_t fix, int *src1, int srcmul) {
    static const int tab[6] = { VK_BLEND_FACTOR_SRC_COLOR, VK_BLEND_FACTOR_ONE_MINUS_SRC_COLOR, VK_BLEND_FACTOR_SRC_ALPHA,
                                VK_BLEND_FACTOR_ONE_MINUS_SRC_ALPHA, VK_BLEND_FACTOR_DST_ALPHA, VK_BLEND_FACTOR_ONE_MINUS_DST_ALPHA };
    (void)srcmul;
    if (sel < 6) return tab[sel];
    if (sel == 6 || sel == 7) {
        if (vk_dual) { *src1 = sel - 5; return VK_BLEND_FACTOR_SRC1_COLOR; }
        return sel == 6 ? VK_BLEND_FACTOR_SRC_ALPHA : VK_BLEND_FACTOR_ONE_MINUS_SRC_ALPHA;
    }
    if (sel == 8) return VK_BLEND_FACTOR_DST_ALPHA;
    if (sel == 9) return VK_BLEND_FACTOR_ONE_MINUS_DST_ALPHA;
    fix &= 0xFFFFFF;
    if (fix == 0xFFFFFF) return VK_BLEND_FACTOR_ONE;
    if (fix == 0) return VK_BLEND_FACTOR_ZERO;
    return VK_BLEND_FACTOR_CONSTANT_COLOR;
}

static VkBuffer vk_vb;
static VkDeviceSize vk_vb_off;
static GV *vk_gv;

static void vk_draw_run(const DS *st, int first, int count) {
    const Pipe *p = &st->P;
    int N = g_gpu_res;
    VRT *rt = vk_rt_get(p->fb & 0x1FFFFFFF, p->fbw ? p->fbw : 512, p->fbfmt);
    int rows = p->sy2 + 1;
    if (rows > 512) rows = 512;
    if (rows > rt->rows) {
        if (rt->rows > 0 && rt->sync_id == g_flush_id) rt->sync_id = 0;
        rt->rows = rows;
    }
    MainCB cb;
    memset(&cb, 0, sizeof(cb));
    VImg *tex = NULL;
    int big = 0, textured = p->tex && !p->clear;
    if (textured) {
        vk_tex_last = NULL;
        tex = vk_resolve_texture(st, &cb, rt);
        if (!tex) textured = 0;
        const SV *v0 = &g_draw_cmd->v[0], *v1 = &g_draw_cmd->v[1];
        if (textured && g_cfg.up2d && N > 1 && cb.texr[0] == 0.f && v0->iw == 1.f && v1->iw == 1.f && vk_tex_last && &vk_tex_last->tex == tex &&
            !font_is_text_texture(st->tex.addr, st->tex.bufw, st->tex.w, st->tex.h) && vk_big_texture(vk_tex_last)) {
            tex = &vk_tex_last->big;
            big = 1;
            cb.texs[2] = cb.texs[3] = vk_tex_last->up == 4 ? -0.375f : -0.25f;
        }
    }
    if (rt->sync_id != g_flush_id) { vk_sync_up(rt, 0); rt->sync_id = g_flush_id; }
    VDT *dt = vk_dt_get(p->zb & 0x1FFFFFFF);
    vk_rt_ms(rt);

    int src1 = 0, srcmul = 0, mask = 0;
    uint32_t blend, depth = 0;
    if (p->clear) {
        if (p->clear_flags & 1) mask |= 7;
        if (p->clear_flags & 2) mask |= 8;
        blend = (uint32_t)mask << 14;
        if (p->clear_flags & 4) depth = 1u | VK_COMPARE_OP_ALWAYS << 1 | 1u << 4;
    } else {
        if ((p->mask_rgb & 0xFF) != 0xFF) mask |= 1;
        if (((p->mask_rgb >> 8) & 0xFF) != 0xFF) mask |= 2;
        if (((p->mask_rgb >> 16) & 0xFF) != 0xFF) mask |= 4;
        if (p->mask_a != 0xFF && p->fbfmt != 0) mask |= 8;
        blend = (uint32_t)mask << 14;
        if (p->blend) {
            static const int ops[6] = { VK_BLEND_OP_ADD, VK_BLEND_OP_SUBTRACT, VK_BLEND_OP_REVERSE_SUBTRACT, VK_BLEND_OP_MIN, VK_BLEND_OP_MAX, VK_BLEND_OP_SUBTRACT };
            int op = ops[p->beq > 5 ? 0 : p->beq];
            int sf = vk_src_factor(p->bsrc, p->fixa, &srcmul), df = vk_dst_factor(p->bdst, p->fixb, &src1, srcmul);
            if (op == VK_BLEND_OP_MIN || op == VK_BLEND_OP_MAX) srcmul = 0;
            blend = BL_OF(sf, df, op, mask);
        }
        static const int funcs[8] = { VK_COMPARE_OP_NEVER, VK_COMPARE_OP_ALWAYS, VK_COMPARE_OP_EQUAL, VK_COMPARE_OP_NOT_EQUAL,
                                      VK_COMPARE_OP_LESS, VK_COMPARE_OP_LESS_OR_EQUAL, VK_COMPARE_OP_GREATER, VK_COMPARE_OP_GREATER_OR_EQUAL };
        if (p->ztest) depth = 1u | (uint32_t)funcs[p->zfunc & 7] << 1 | (p->zwrite ? 1u << 4 : 0);
    }
    unpack_f(p->envc, cb.envc);
    unpack_f(p->fogcol, cb.fogc);
    unpack_f(p->fixa | 0xFF000000u, cb.fixa);
    cb.f0[0] = textured; cb.f0[1] = p->texfunc; cb.f0[2] = p->texalpha; cb.f0[3] = p->dbl;
    cb.f1[0] = p->fog && !p->clear; cb.f1[1] = p->atest && !p->clear; cb.f1[2] = p->afunc; cb.f1[3] = p->clear;
    cb.f2[0] = p->aref; cb.f2[1] = p->amask; cb.f2[2] = src1;
    cb.f2[3] = textured && g_cfg.sharp && N > 1 && st->tex.fmt == 4 && cb.texr[0] == 0.f &&
               font_is_text_texture(st->tex.addr, st->tex.bufw, st->tex.w, st->tex.h);
    cb.vp[0] = cb.vp[1] = 2.f / 512.f;
    cb.vp[3] = (float)srcmul;

    VFrame *f = vk_f();
    if (textured) vk_to(tex, VK_IMAGE_LAYOUT_SHADER_READ_ONLY_OPTIMAL);
    else vk_to(&vk_white, VK_IMAGE_LAYOUT_SHADER_READ_ONLY_OPTIMAL);
    VImg *col = rt->has_ms ? &rt->ms : &rt->tex;
    vk_to(col, VK_IMAGE_LAYOUT_COLOR_ATTACHMENT_OPTIMAL);
    vk_to(&dt->tex, VK_IMAGE_LAYOUT_DEPTH_STENCIL_ATTACHMENT_OPTIMAL);
    VkRenderPass pass = vk_get_pass(VK_RTF, vk_ms, 1, 0);
    vk_begin_pass(pass, vk_get_fb(pass, col->view, dt->tex.view, col->w, col->h), col->w, col->h, 0);
    VPipeKey k;
    memset(&k, 0, sizeof(k));
    k.pass = pass; k.samples = (uint16_t)vk_ms; k.shader = src1 ? VS_DUAL : VS_MAIN; k.blend = blend; k.depth = (uint8_t)depth;
    VkPipeline pipe = vk_get_pipe(&k);
    if (pipe != vk_bound) { p_vkCmdBindPipeline(f->cmd, VK_PIPELINE_BIND_POINT_GRAPHICS, pipe); vk_bound = pipe; }
    VkViewport vp = { 0, 0, (float)(512 * N), (float)(512 * N), 0, 1 };
    int x1 = p->sx1 < 0 ? 0 : p->sx1, y1 = p->sy1 < 0 ? 0 : p->sy1, x2 = p->sx2 > 511 ? 511 : p->sx2, y2 = p->sy2 > 511 ? 511 : p->sy2;
    if (x2 < x1 || y2 < y1) return;
    VkRect2D sc = { { x1 * N, y1 * N }, { (uint32_t)((x2 + 1 - x1) * N), (uint32_t)((y2 + 1 - y1) * N) } };
    p_vkCmdSetViewport(f->cmd, 0, 1, &vp);
    p_vkCmdSetScissor(f->cmd, 0, 1, &sc);
    float bf[4];
    unpack_f(p->fixb | 0xFF000000u, bf);
    p_vkCmdSetBlendConstants(f->cmd, bf);
    VkBuffer vb, ub;
    VkDeviceSize vo, uo;
    memcpy(vk_alloc(sizeof(GV) * (size_t)count, 16, &vb, &vo), vk_gv + first, sizeof(GV) * (size_t)count);
    memcpy(vk_alloc(sizeof(cb), vk_lim.minUniformBufferOffsetAlignment, &ub, &uo), &cb, sizeof(cb));
    p_vkCmdBindVertexBuffers(f->cmd, 0, 1, &vb, &vo);
    int si = (st->linear || big ? 1 : 0) | (st->wrap_u ? 0 : 2) | (st->wrap_v ? 0 : 4);
    vk_bind(textured ? tex->view : vk_white.view, vk_smp[textured && st->linear && g_cfg.aniso && vk_aniso_ok][si], ub, (uint32_t)uo);
    p_vkCmdDraw(f->cmd, (uint32_t)count, 1, 0, 0);
    if (rt->has_ms) rt->ss_valid = 0;
    rt->dirty = 1;
}

static void vk_flush(void) {
    static int msaa_seen = -1;
    if (msaa_seen < 0 && g_gpu_res_req == g_gpu_res) vk_ms = vk_ms_wanted();
    if (g_gpu_res_req != g_gpu_res || (msaa_seen >= 0 && msaa_seen != g_cfg.msaa)) vk_reset_targets();
    msaa_seen = g_cfg.msaa;
    vk_begin();
    g_flush_id++;
    int nv = 0;
    for (int i = 0; i < g_ncmds; i++) {
        g_cmd_first[i] = nv;
        g_cmd_count[i] = emit_cmd(&g_cmds[i], vk_gv + nv);
        nv += g_cmd_count[i];
    }
    for (int i = 0; i < g_ncmds;) {
        int st = g_cmds[i].state, j = i, cnt = 0;
        while (j < g_ncmds && g_cmds[j].state == st) cnt += g_cmd_count[j++];
        g_draw_cmd = &g_cmds[i];
        if (cnt) vk_draw_run(&g_states[st], g_cmd_first[i], cnt);
        i = j;
    }
}

static int vk_block_transfer(uint32_t src, uint32_t dst, uint32_t sw, uint32_t dw, uint32_t sx, uint32_t sy,
                             uint32_t dx, uint32_t dy, uint32_t w, uint32_t h, uint32_t bpp) {
    uint32_t sa = (src + (sy * sw + sx) * bpp) & 0x1FFFFFFF, da = (dst + (dy * dw + dx) * bpp) & 0x1FFFFFFF;
    VRT *s = vk_rt_containing(sa), *d = vk_rt_containing(da);
    if (s && d && (uint32_t)tbpp(s->fmt) == bpp && (uint32_t)tbpp(d->fmt) == bpp && sw == s->fbw && dw == d->fbw) {
        int N = g_gpu_res;
        vk_begin();
        if (s->sync_id != g_flush_id) { vk_sync_up(s, 0); s->sync_id = g_flush_id; }
        if (d->sync_id != g_flush_id) { vk_sync_up(d, 0); d->sync_id = g_flush_id; }
        vk_rt_ss(s);
        vk_rt_ss(d);
        d->ms_valid = 0;
        uint32_t so = sa - s->base, doff = da - d->base, srow = s->fbw * bpp, drow = d->fbw * bpp;
        uint32_t px = (so % srow) / bpp, py = so / srow, qx = (doff % drow) / bpp, qy = doff / drow;
        if (px + w > 512) w = 512 - px;
        if (qx + w > 512) w = 512 - qx;
        if (py + h > 512) h = 512 - py;
        if (qy + h > 512) h = 512 - qy;
        VImg *from = s == d ? vk_copy_of(&s->tex) : &s->tex;
        if (!from) return 0;
        vk_to(from, VK_IMAGE_LAYOUT_TRANSFER_SRC_OPTIMAL);
        vk_to(&d->tex, VK_IMAGE_LAYOUT_TRANSFER_DST_OPTIMAL);
        VkImageCopy c = { 0 };
        c.srcSubresource.aspectMask = c.dstSubresource.aspectMask = VK_IMAGE_ASPECT_COLOR_BIT;
        c.srcSubresource.layerCount = c.dstSubresource.layerCount = 1;
        c.srcOffset.x = (int)px * N; c.srcOffset.y = (int)py * N; c.dstOffset.x = (int)qx * N; c.dstOffset.y = (int)qy * N;
        c.extent.width = w * (uint32_t)N; c.extent.height = h * (uint32_t)N; c.extent.depth = 1;
        p_vkCmdCopyImage(vk_f()->cmd, from->img, from->lay, d->tex.img, d->tex.lay, 1, &c);
        if ((int)(qy + h) > d->rows) d->rows = (int)(qy + h);
        d->dirty = 1;
        return 1;
    }
    if (s) vk_download(s);
    if (d) vk_download(d);
    return 0;
}

// ---------------------------------------------------------------- screen

static void vk_sc_destroy(void) {
    p_vkDeviceWaitIdle(vkd);
    for (uint32_t i = 0; i < vk_sc_n; i++) {
        p_vkDestroyFramebuffer(vkd, vk_sc_fb[i], NULL);
        p_vkDestroyImageView(vkd, vk_sc_view[i], NULL);
        p_vkDestroySemaphore(vkd, vk_sc_done[i], NULL);
    }
    vk_sc_n = 0;
    if (vk_sc) p_vkDestroySwapchainKHR(vkd, vk_sc, NULL);
    vk_sc = 0;
}
static void vk_surface_destroy(void) {
    if (!vkd) return;
    vk_sc_destroy();
    if (vk_surf) p_vkDestroySurfaceKHR(vki, vk_surf, NULL);
    vk_surf = 0;
}
static PFN_vkGetInstanceProcAddr p_gipa;
#ifndef __ANDROID__
static void *g_vk_hwnd;
#endif
static int vk_surface_create(void) {
#ifdef __ANDROID__
    ANativeWindow *platform_window(void);
    VkAndroidSurfaceCreateInfoKHR ci = { VK_STRUCTURE_TYPE_ANDROID_SURFACE_CREATE_INFO_KHR };
    ci.window = platform_window();
    if (!ci.window) return 0;
    PFN_vkCreateAndroidSurfaceKHR mk = (PFN_vkCreateAndroidSurfaceKHR)p_gipa(vki, "vkCreateAndroidSurfaceKHR");
#else
    VkWin32SurfaceCreateInfoKHR ci = { VK_STRUCTURE_TYPE_WIN32_SURFACE_CREATE_INFO_KHR };
    ci.hwnd = (HWND)g_vk_hwnd;
    ci.hinstance = GetModuleHandleA(NULL);
    PFN_vkCreateWin32SurfaceKHR mk = (PFN_vkCreateWin32SurfaceKHR)p_gipa(vki, "vkCreateWin32SurfaceKHR");
#endif
    return mk && mk(vki, &ci, NULL, &vk_surf) == VK_SUCCESS;
}
static int vk_vsync_made;
static int vk_sc_create(void) {
    if (!vk_surf && !vk_surface_create()) return 0;
    vk_sc_destroy();
    VkBool32 sup = 0;
    p_vkGetPhysicalDeviceSurfaceSupportKHR(vkp, vkqf, vk_surf, &sup);
    VkSurfaceCapabilitiesKHR cap;
    if (!sup || p_vkGetPhysicalDeviceSurfaceCapabilitiesKHR(vkp, vk_surf, &cap) != VK_SUCCESS) { vk_surface_destroy(); return 0; }
    VkSurfaceFormatKHR fm[64];
    uint32_t nf = 64;
    p_vkGetPhysicalDeviceSurfaceFormatsKHR(vkp, vk_surf, &nf, fm);
    VkSurfaceFormatKHR pick = fm[0];
    for (uint32_t i = 0; i < nf; i++)
        if ((fm[i].format == VK_FORMAT_R8G8B8A8_UNORM || fm[i].format == VK_FORMAT_B8G8R8A8_UNORM) && fm[i].colorSpace == VK_COLOR_SPACE_SRGB_NONLINEAR_KHR) { pick = fm[i]; break; }
    VkPresentModeKHR pm[16], mode = VK_PRESENT_MODE_FIFO_KHR;
    uint32_t np = 16;
    p_vkGetPhysicalDeviceSurfacePresentModesKHR(vkp, vk_surf, &np, pm);
    if (!g_cfg.vsync)
        for (uint32_t i = 0; i < np; i++) if (pm[i] == VK_PRESENT_MODE_MAILBOX_KHR || (pm[i] == VK_PRESENT_MODE_IMMEDIATE_KHR && mode != VK_PRESENT_MODE_MAILBOX_KHR)) mode = pm[i];
    vk_vsync_made = g_cfg.vsync;
    vk_ext = cap.currentExtent;
    if (vk_ext.width == 0 || vk_ext.height == 0) return 0;
#ifdef __ANDROID__
    if (vk_ext.width == 0xFFFFFFFFu) {
        ANativeWindow *platform_window(void);
        vk_ext.width = (uint32_t)ANativeWindow_getWidth(platform_window()); vk_ext.height = (uint32_t)ANativeWindow_getHeight(platform_window());
    }
#endif
    VkSwapchainCreateInfoKHR ci = { VK_STRUCTURE_TYPE_SWAPCHAIN_CREATE_INFO_KHR };
    ci.surface = vk_surf; ci.imageFormat = pick.format; ci.imageColorSpace = pick.colorSpace; ci.imageExtent = vk_ext; ci.imageArrayLayers = 1;
    ci.minImageCount = cap.minImageCount < 3 && (!cap.maxImageCount || cap.maxImageCount >= 3) ? 3 : cap.minImageCount;
    ci.imageUsage = VK_IMAGE_USAGE_COLOR_ATTACHMENT_BIT;
    ci.preTransform = cap.supportedTransforms & VK_SURFACE_TRANSFORM_IDENTITY_BIT_KHR ? VK_SURFACE_TRANSFORM_IDENTITY_BIT_KHR : cap.currentTransform;
    for (uint32_t b = 1; b <= 8; b <<= 1) if (cap.supportedCompositeAlpha & b) { ci.compositeAlpha = (VkCompositeAlphaFlagBitsKHR)b; break; }
    ci.presentMode = mode; ci.clipped = VK_TRUE;
    if (p_vkCreateSwapchainKHR(vkd, &ci, NULL, &vk_sc) != VK_SUCCESS) { vk_sc = 0; vk_surface_destroy(); return 0; }
    vk_sc_fmt = pick.format;
    vk_sc_n = 8;
    p_vkGetSwapchainImagesKHR(vkd, vk_sc, &vk_sc_n, vk_sc_img);
    VkRenderPass pass = vk_get_pass(vk_sc_fmt, 1, 0, 1);
    for (uint32_t i = 0; i < vk_sc_n; i++) {
        VkImageViewCreateInfo vi = { VK_STRUCTURE_TYPE_IMAGE_VIEW_CREATE_INFO };
        vi.image = vk_sc_img[i]; vi.viewType = VK_IMAGE_VIEW_TYPE_2D; vi.format = vk_sc_fmt;
        vi.subresourceRange.aspectMask = VK_IMAGE_ASPECT_COLOR_BIT; vi.subresourceRange.levelCount = vi.subresourceRange.layerCount = 1;
        vk_check(p_vkCreateImageView(vkd, &vi, NULL, &vk_sc_view[i]), "create view");
        VkFramebufferCreateInfo fi = { VK_STRUCTURE_TYPE_FRAMEBUFFER_CREATE_INFO };
        fi.renderPass = pass; fi.attachmentCount = 1; fi.pAttachments = &vk_sc_view[i]; fi.width = vk_ext.width; fi.height = vk_ext.height; fi.layers = 1;
        vk_check(p_vkCreateFramebuffer(vkd, &fi, NULL, &vk_sc_fb[i]), "create framebuffer");
        VkSemaphoreCreateInfo si = { VK_STRUCTURE_TYPE_SEMAPHORE_CREATE_INFO };
        p_vkCreateSemaphore(vkd, &si, NULL, &vk_sc_done[i]);
    }
    vk_sc_old = 0;
    log_msg("gpu: screen %ux%u, %u pictures, mode %d", vk_ext.width, vk_ext.height, vk_sc_n, (int)mode);
    return 1;
}

static VImg *vk_display_source(uint32_t fb, int stride, int fmt, int *n) {
    fb &= 0x1FFFFFFF;
    for (int i = 0; i < MAX_VRT; i++) {
        VRT *r = &vk_rt[i];
        if (!r->used || r->base != fb || r->fbw != (uint32_t)stride || r->fmt != fmt) continue;
        if (g_gpu_res_req != g_gpu_res) { vk_reset_targets(); break; }
        vk_sync_up(r, 272);
        vk_rt_ss(r);
        *n = g_gpu_res;
        return &r->tex;
    }
    rows_decode(fb, (uint32_t)stride, fmt, 0, 271);
    vk_upload(&vk_upimg, g_up_buf, 512, 0, 272, 0);
    *n = 1;
    return &vk_upimg;
}

// a picture that is not shown: the work so far still has to be handed over
static void vk_skip(void) { vk_submit(0, 0, 0); g_gpu_frame++; }

// pictures over the game's: frame rate, sign of the character select (Windows; Android has views for it)
typedef struct { VImg img; int x, y, on; float alpha; } VOvl;
static VOvl vk_ovl[2];
static VImg vk_still;   // the whole window from the CPU (menu)
static void vk_ovl_set(int i, const uint32_t *px, int w, int h, int x, int y, float alpha) {
    VOvl *o = &vk_ovl[i];
    o->on = 0;
    if (!px) return;
    vk_begin();
    if (o->img.img && (o->img.w != w || o->img.h != h)) vk_img_free(&o->img);
    if (!o->img.img && !vk_img_make(&o->img, w, h, VK_FORMAT_B8G8R8A8_UNORM, VK_IMAGE_USAGE_SAMPLED_BIT | VK_IMAGE_USAGE_TRANSFER_DST_BIT, 1)) return;
    vk_upload(&o->img, px, w, 0, h, 0);
    o->x = x; o->y = y; o->alpha = alpha; o->on = 1;
}
static int vk_read_display(uint32_t fb, int stride, int fmt, uint32_t *dst) {
    vk_begin();
    int n;
    VImg *src = vk_display_source(fb, stride, fmt, &n);
    VkBuffer b;
    VkDeviceSize off;
    int w = 480 * n, h = 272 * n;
    const uint32_t *map = vk_alloc((VkDeviceSize)w * 4 * h, 16, &b, &off);
    vk_to(src, VK_IMAGE_LAYOUT_TRANSFER_SRC_OPTIMAL);
    VkBufferImageCopy c = { 0 };
    c.bufferOffset = off;
    c.imageSubresource.aspectMask = VK_IMAGE_ASPECT_COLOR_BIT; c.imageSubresource.layerCount = 1;
    c.imageExtent.width = (uint32_t)w; c.imageExtent.height = (uint32_t)h; c.imageExtent.depth = 1;
    p_vkCmdCopyImageToBuffer(vk_f()->cmd, src->img, src->lay, b, 1, &c);
    vk_submit(0, 0, 1);
    for (int i = 0; i < w * h; i++) dst[i] = to_bgrx(map[i]);
    return n;
}

// x, y, w, h: place in the window; w = 0: the whole window
static void vk_present(uint32_t fb, int stride, int fmt, int x, int y, int w, int h, int filter, int cover, VImg *still) {
    vk_begin();
    int n = 0;
    VImg *src = still ? still : vk_display_source(fb, stride, fmt, &n);
    if (g_cfg.fxaa && n > 0) {
        int dim = 512 * n;
        if (vk_fx.img && vk_fx.w != dim) vk_img_free(&vk_fx);
        if (vk_fx.img || vk_img_make(&vk_fx, dim, dim, VK_RTF, VK_IMAGE_USAGE_SAMPLED_BIT | VK_IMAGE_USAGE_COLOR_ATTACHMENT_BIT, 1)) {
            vk_blit(&vk_fx, 1, VS_FXAA, src, 1, -1, 1, 0, 1, 1, 0);
            src = &vk_fx;
        }
    }
    vk_to(src, VK_IMAGE_LAYOUT_SHADER_READ_ONLY_OPTIMAL);
    for (int i = 0; i < 2; i++) if (vk_ovl[i].on) vk_to(&vk_ovl[i].img, VK_IMAGE_LAYOUT_SHADER_READ_ONLY_OPTIMAL);
    vk_end_pass();
    if (vk_vsync_made != g_cfg.vsync) vk_sc_old = 1;
    if ((!vk_sc || vk_sc_old)) {
        vk_submit(0, 0, 1);
        if (!vk_sc_create()) { g_gpu_frame++; return; }
        vk_begin();
    }
    VFrame *f = vk_f();
    uint32_t idx;
    VkResult r = p_vkAcquireNextImageKHR(vkd, vk_sc, 1000000000ull, f->acq, VK_NULL_HANDLE, &idx);
    if (r == VK_ERROR_OUT_OF_DATE_KHR) { vk_sc_old = 1; vk_skip(); return; }
    if (r == VK_ERROR_SURFACE_LOST_KHR) { vk_submit(0, 0, 1); vk_surface_destroy(); g_gpu_frame++; return; }
    if (r == VK_TIMEOUT || r == VK_NOT_READY) { vk_skip(); return; }
    vk_check(r, "next picture");
    int W = (int)vk_ext.width, H = (int)vk_ext.height;
    if (w <= 0) { x = y = 0; w = W; h = H; }
    VkRenderPass pass = vk_get_pass(vk_sc_fmt, 1, 0, 1);
    vk_begin_pass(pass, vk_sc_fb[idx], W, H, 1);
    if (still) {
        float qb[12] = { 1 };
        vk_quad(pass, 1, VS_QUAD, src->view, 0, W, H, -1, -1, 1, 1, 0, 0, 1, 1, qb);
    } else if (!cover) {
        int up = filter == 2 && w > 480 * n, same = w == 480 * n && h == 272 * n;
        float qb[12] = { 1, up ? 0.6f : 0, 0, 0, g_cfg.bright / 100.f, g_cfg.contrast / 100.f, g_cfg.satur / 100.f, 0, 1.f };
        vk_quad(pass, 1, up ? VS_UP : VS_QUAD, src->view, filter && !same, W, H, x * 2.f / W - 1.f, y * 2.f / H - 1.f,
                (x + w) * 2.f / W - 1.f, (y + h) * 2.f / H - 1.f, 0, 0, 480.f / 512.f, 272.f / 512.f, qb);
    }
    for (int i = 0; i < 2 && !still; i++) {
        VOvl *o = &vk_ovl[i];
        if (!o->on) continue;
        float qb[12] = { o->alpha };
        vk_quad_blend = BL_OF(VK_BLEND_FACTOR_SRC_ALPHA, VK_BLEND_FACTOR_ONE_MINUS_SRC_ALPHA, VK_BLEND_OP_ADD, 15);
        int ox = x + o->x, oy = y + o->y;
        vk_quad(pass, 1, VS_QUAD, o->img.view, 0, W, H, ox * 2.f / W - 1.f, oy * 2.f / H - 1.f, (ox + o->img.w) * 2.f / W - 1.f, (oy + o->img.h) * 2.f / H - 1.f, 0, 0, 1, 1, qb);
        vk_quad_blend = 0;
    }
    VkSemaphore done = vk_sc_done[idx];
    vk_submit(f->acq, done, 0);
    VkPresentInfoKHR pi = { VK_STRUCTURE_TYPE_PRESENT_INFO_KHR };
    pi.waitSemaphoreCount = 1; pi.pWaitSemaphores = &done; pi.swapchainCount = 1; pi.pSwapchains = &vk_sc; pi.pImageIndices = &idx;
    r = p_vkQueuePresentKHR(vkq, &pi);
    if (r == VK_ERROR_OUT_OF_DATE_KHR) vk_sc_old = 1;
    else if (r == VK_ERROR_SURFACE_LOST_KHR) vk_surface_destroy();
    g_gpu_frame++;
}

// ---------------------------------------------------------------- start-up

static VkShaderModule vk_module(const uint32_t *code, size_t size) {
    VkShaderModuleCreateInfo ci = { VK_STRUCTURE_TYPE_SHADER_MODULE_CREATE_INFO };
    ci.codeSize = size; ci.pCode = code;
    VkShaderModule m = 0;
    vk_check(p_vkCreateShaderModule(vkd, &ci, NULL, &m), "create shader");
    return m;
}

int vk_init(void) {
#ifdef __ANDROID__
    HMODULE lib = LoadLibraryA("vulkan-1.dll");  // libvulkan.so
    const char *surf_ext = "VK_KHR_android_surface";
#else
    HMODULE lib = LoadLibraryA("vulkan-1.dll");
    const char *surf_ext = "VK_KHR_win32_surface";
#endif
    if (!lib) { log_msg("gpu: no Vulkan on this device"); return 0; }
    p_gipa = (PFN_vkGetInstanceProcAddr)GetProcAddress(lib, "vkGetInstanceProcAddr");
    PFN_vkCreateInstance mk = p_gipa ? (PFN_vkCreateInstance)p_gipa(NULL, "vkCreateInstance") : NULL;
    if (!mk) return 0;
    const char *iext[2] = { "VK_KHR_surface", surf_ext };
    VkApplicationInfo ai = { VK_STRUCTURE_TYPE_APPLICATION_INFO };
    ai.pApplicationName = "TennisRecomp"; ai.apiVersion = VK_API_VERSION_1_0;
    VkInstanceCreateInfo ici = { VK_STRUCTURE_TYPE_INSTANCE_CREATE_INFO };
    ici.pApplicationInfo = &ai; ici.enabledExtensionCount = 2; ici.ppEnabledExtensionNames = iext;
    if (mk(&ici, NULL, &vki) != VK_SUCCESS) { log_msg("gpu: Vulkan instance failed"); return 0; }
#define X(n) p_##n = (PFN_##n)p_gipa(vki, #n); if (!p_##n) { log_msg("gpu: %s missing", #n); return 0; }
    VK_FUNCS_I(X)
#undef X
    VkPhysicalDevice pd[8];
    uint32_t npd = 8;
    p_vkEnumeratePhysicalDevices(vki, &npd, pd);
    int best = -1;
    VkPhysicalDeviceProperties pr;
    for (uint32_t i = 0; i < npd; i++) {
        p_vkGetPhysicalDeviceProperties(pd[i], &pr);
        int score = pr.deviceType == VK_PHYSICAL_DEVICE_TYPE_DISCRETE_GPU ? 3 : pr.deviceType == VK_PHYSICAL_DEVICE_TYPE_INTEGRATED_GPU ? 2 : 1;
        if (score > best) { best = score; vkp = pd[i]; }
    }
    if (!vkp) { log_msg("gpu: no Vulkan device"); return 0; }
    p_vkGetPhysicalDeviceProperties(vkp, &pr);
    vk_lim = pr.limits;
    p_vkGetPhysicalDeviceMemoryProperties(vkp, &vk_memp);
    VkPhysicalDeviceFeatures ft, en = { 0 };
    p_vkGetPhysicalDeviceFeatures(vkp, &ft);
    vk_dual = en.dualSrcBlend = ft.dualSrcBlend;
    vk_aniso_ok = en.samplerAnisotropy = ft.samplerAnisotropy;
    VkQueueFamilyProperties qf[16];
    uint32_t nq = 16;
    p_vkGetPhysicalDeviceQueueFamilyProperties(vkp, &nq, qf);
    vkqf = ~0u;
    for (uint32_t i = 0; i < nq && vkqf == ~0u; i++) if (qf[i].queueFlags & VK_QUEUE_GRAPHICS_BIT) vkqf = i;
    if (vkqf == ~0u) return 0;
    float prio = 1.f;
    VkDeviceQueueCreateInfo qi = { VK_STRUCTURE_TYPE_DEVICE_QUEUE_CREATE_INFO };
    qi.queueFamilyIndex = vkqf; qi.queueCount = 1; qi.pQueuePriorities = &prio;
    const char *dext[1] = { "VK_KHR_swapchain" };
    VkDeviceCreateInfo dci = { VK_STRUCTURE_TYPE_DEVICE_CREATE_INFO };
    dci.queueCreateInfoCount = 1; dci.pQueueCreateInfos = &qi; dci.enabledExtensionCount = 1; dci.ppEnabledExtensionNames = dext; dci.pEnabledFeatures = &en;
    if (p_vkCreateDevice(vkp, &dci, NULL, &vkd) != VK_SUCCESS) { log_msg("gpu: Vulkan device failed"); return 0; }
#define X(n) p_##n = (PFN_##n)p_vkGetDeviceProcAddr(vkd, #n); if (!p_##n) { log_msg("gpu: %s missing", #n); return 0; }
    VK_FUNCS_D(X)
#undef X
    p_vkGetDeviceQueue(vkd, vkqf, 0, &vkq);
    static const VkFormat df[3] = { VK_FORMAT_D32_SFLOAT, VK_FORMAT_X8_D24_UNORM_PACK32, VK_FORMAT_D16_UNORM };
    for (int i = 0; i < 3 && !vk_depth_fmt; i++) {
        VkFormatProperties fp;
        p_vkGetPhysicalDeviceFormatProperties(vkp, df[i], &fp);
        if (fp.optimalTilingFeatures & VK_FORMAT_FEATURE_DEPTH_STENCIL_ATTACHMENT_BIT) vk_depth_fmt = df[i];
    }
    log_msg("gpu: Vulkan %u.%u on %s (two colours %d, depth format %d)", VK_VERSION_MAJOR(pr.apiVersion), VK_VERSION_MINOR(pr.apiVersion),
            pr.deviceName, vk_dual, (int)vk_depth_fmt);
    VkCommandPoolCreateInfo cpi = { VK_STRUCTURE_TYPE_COMMAND_POOL_CREATE_INFO };
    cpi.flags = VK_COMMAND_POOL_CREATE_RESET_COMMAND_BUFFER_BIT; cpi.queueFamilyIndex = vkqf;
    vk_check(p_vkCreateCommandPool(vkd, &cpi, NULL, &vk_cpool), "command pool");
    for (int i = 0; i < VK_FRAMES; i++) {
        VkCommandBufferAllocateInfo ca = { VK_STRUCTURE_TYPE_COMMAND_BUFFER_ALLOCATE_INFO };
        ca.commandPool = vk_cpool; ca.level = VK_COMMAND_BUFFER_LEVEL_PRIMARY; ca.commandBufferCount = 1;
        p_vkAllocateCommandBuffers(vkd, &ca, &vk_fr[i].cmd);
        p_vkAllocateCommandBuffers(vkd, &ca, &vk_fr[i].up);
        VkFenceCreateInfo fi = { VK_STRUCTURE_TYPE_FENCE_CREATE_INFO };
        p_vkCreateFence(vkd, &fi, NULL, &vk_fr[i].fence);
        VkSemaphoreCreateInfo si = { VK_STRUCTURE_TYPE_SEMAPHORE_CREATE_INFO };
        p_vkCreateSemaphore(vkd, &si, NULL, &vk_fr[i].acq);
    }
    VkDescriptorSetLayoutBinding bd[2] = { { 0, VK_DESCRIPTOR_TYPE_UNIFORM_BUFFER_DYNAMIC, 1, VK_SHADER_STAGE_VERTEX_BIT | VK_SHADER_STAGE_FRAGMENT_BIT, NULL },
                                           { 1, VK_DESCRIPTOR_TYPE_COMBINED_IMAGE_SAMPLER, 1, VK_SHADER_STAGE_FRAGMENT_BIT, NULL } };
    VkDescriptorSetLayoutCreateInfo li = { VK_STRUCTURE_TYPE_DESCRIPTOR_SET_LAYOUT_CREATE_INFO };
    li.bindingCount = 2; li.pBindings = bd;
    vk_check(p_vkCreateDescriptorSetLayout(vkd, &li, NULL, &vk_dsl), "set layout");
    VkPipelineLayoutCreateInfo pli = { VK_STRUCTURE_TYPE_PIPELINE_LAYOUT_CREATE_INFO };
    pli.setLayoutCount = 1; pli.pSetLayouts = &vk_dsl;
    vk_check(p_vkCreatePipelineLayout(vkd, &pli, NULL, &vk_pl), "pipeline layout");
    VkPipelineCacheCreateInfo pci = { VK_STRUCTURE_TYPE_PIPELINE_CACHE_CREATE_INFO };
    p_vkCreatePipelineCache(vkd, &pci, NULL, &vk_pcache);
    for (int an = 0; an < 2; an++) for (int i = 0; i < 8; i++) {
        VkSamplerCreateInfo s = { VK_STRUCTURE_TYPE_SAMPLER_CREATE_INFO };
        s.magFilter = s.minFilter = i & 1 ? VK_FILTER_LINEAR : VK_FILTER_NEAREST;
        s.mipmapMode = VK_SAMPLER_MIPMAP_MODE_NEAREST;
        s.addressModeU = i & 2 ? VK_SAMPLER_ADDRESS_MODE_CLAMP_TO_EDGE : VK_SAMPLER_ADDRESS_MODE_REPEAT;
        s.addressModeV = i & 4 ? VK_SAMPLER_ADDRESS_MODE_CLAMP_TO_EDGE : VK_SAMPLER_ADDRESS_MODE_REPEAT;
        s.addressModeW = VK_SAMPLER_ADDRESS_MODE_CLAMP_TO_EDGE;
        if (an && vk_aniso_ok && (i & 1)) {
            s.anisotropyEnable = VK_TRUE;
            s.maxAnisotropy = (float)(1 << g_cfg.aniso);
            if (s.maxAnisotropy > vk_lim.maxSamplerAnisotropy) s.maxAnisotropy = vk_lim.maxSamplerAnisotropy;
            if (s.maxAnisotropy < 1.f) s.maxAnisotropy = 1.f;
        }
        vk_check(p_vkCreateSampler(vkd, &s, NULL, &vk_smp[an][i]), "sampler");
    }
#define MOD(n) vk_module(spv_##n, sizeof(spv_##n))
    vk_mod_vmain = MOD(main_vert); vk_mod_vquad = MOD(quad_vert);
    vk_mod_f[VS_MAIN] = MOD(main_frag);
    vk_mod_f[VS_DUAL] = vk_dual ? MOD(main_frag_dual) : vk_mod_f[VS_MAIN];
    vk_mod_f[VS_QUAD] = MOD(quad_frag); vk_mod_f[VS_DOWN] = MOD(down_frag); vk_mod_f[VS_UP] = MOD(up_frag);
    vk_mod_f[VS_FXAA] = MOD(fxaa_frag); vk_mod_f[VS_UP2] = MOD(up2_frag);
#undef MOD
    g_cmd_first = malloc(sizeof(int) * MAX_CMDS);
    g_cmd_count = malloc(sizeof(int) * MAX_CMDS);
    vk_gv = malloc(sizeof(GV) * GV_MAX);
    (void)vk_vb; (void)vk_vb_off;
    vk_begin();
    if (!vk_img_make(&vk_upimg, 512, 512, VK_RTF, VK_IMAGE_USAGE_SAMPLED_BIT | VK_IMAGE_USAGE_TRANSFER_DST_BIT, 1) ||
        !vk_img_make(&vk_native, 512, 512, VK_RTF, VK_IMAGE_USAGE_COLOR_ATTACHMENT_BIT | VK_IMAGE_USAGE_SAMPLED_BIT | VK_IMAGE_USAGE_TRANSFER_SRC_BIT, 1) ||
        !vk_img_make(&vk_white, 4, 4, VK_RTF, VK_IMAGE_USAGE_SAMPLED_BIT | VK_IMAGE_USAGE_TRANSFER_DST_BIT, 1)) return 0;
    vk_clear(&vk_upimg);
    uint32_t white[16];
    memset(white, 255, sizeof(white));
    vk_upload(&vk_white, white, 4, 0, 4, 0);
    g_gpu = 2;
    g_res = g_res_req = 1;
    return 1;
}

#ifdef __ANDROID__
static void gpu_flush(void) {}
static int gpu_block_transfer(uint32_t src, uint32_t dst, uint32_t sw, uint32_t dw, uint32_t sx, uint32_t sy,
                              uint32_t dx, uint32_t dy, uint32_t w, uint32_t h, uint32_t bpp) {
    (void)src; (void)dst; (void)sw; (void)dw; (void)sx; (void)sy; (void)dx; (void)dy; (void)w; (void)h; (void)bpp;
    return 0;
}
int render_gpu_init(void *hwnd) { (void)hwnd; return vk_init(); }
void gpu_resize(int cw, int ch) { (void)cw; (void)ch; if (g_gpu) { if (vk_rec) vk_submit(0, 0, 1); vk_surface_destroy(); } }
int platform_covered(void);
void gpu_present(uint32_t fb, int stride, int fmt, int x, int y, int w, int h, int filter) { vk_present(fb, stride, fmt, x, y, w, h, filter, platform_covered(), NULL); }
void gpu_skip_present(void) { vk_skip(); }
int gpu_res(void) { return g_gpu_res; }
#endif
