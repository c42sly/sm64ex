/*
 * Asset-free renderer regression test. No ROM, window system or FreeType needed.
 * Run from the repository root:
 *
 * cc -std=gnu99 -O1 -ffunction-sections -fdata-sections -DVERSION_US \
 *   -DF3DEX_GBI_2E -Iinclude -Isrc -I. \
 *   tests/regular_font_renderer_test.c src/pc/gfx/gfx_cc.c \
 *   -Wl,--gc-sections -lm -o /tmp/regular-font-renderer-test
 * /tmp/regular-font-renderer-test
 *
 * Repeat with -DEXTERNAL_DATA to exercise the external texture-name cache.
 * The real display-list interpreter runs against a recording graphics backend.
 */
#include <stdarg.h>
#include <strings.h>

#include "../src/pc/gfx/gfx_pc.c"
#include <PR/mbi.h>

struct ShaderProgram { uint32_t id; };

unsigned int configFiltering = 0;

static const uint8_t glyph_pixels[64 * 128 * 4] = {255, 255, 255, 96};
static const uint8_t glyph_keys[][32] = {
    "@test-font/us", "@test-font/eu", "@test-font/jp",
    "@test-font/sh", "@test-font/menu"
};
static const struct PcFontTexture glyphs[] = {
    {glyph_pixels, 64, 128, PC_FONT_US_DIALOG},
    {glyph_pixels, 64, 128, PC_FONT_EU_DIALOG},
    {glyph_pixels, 64, 128, PC_FONT_UPRIGHT},
    {glyph_pixels, 64, 128, PC_FONT_SH_DIALOG},
    {glyph_pixels, 64, 64, PC_FONT_UPRIGHT}
};

const struct PcFontTexture *pc_font_lookup_texture(const uint8_t *key) {
    for (unsigned i = 0; i < sizeof(glyphs) / sizeof(glyphs[0]); ++i) {
        if (key == glyph_keys[i]) return &glyphs[i];
    }
    return NULL;
}

void sys_fatal(const char *fmt, ...) {
    va_list args;
    va_start(args, fmt);
    vfprintf(stderr, fmt, args);
    va_end(args);
    abort();
}

#ifdef EXTERNAL_DATA
int sys_strcasecmp(const char *a, const char *b) { return strcasecmp(a, b); }

/* An external fallback is intentionally missing, exercising the existing
 * checkerboard fallback without requiring image assets on disk. */
void *fs_load_file(const char *name, uint64_t *size) {
    (void)name;
    *size = 0;
    return NULL;
}
#endif

static struct ShaderProgram shaders[128];
static unsigned shader_count;
static struct ShaderProgram *current_shader;
static unsigned texture_count, upload_count;
static int last_upload_width, last_upload_height;
static uint8_t last_upload_alpha;
static uint32_t selected_texture;
static bool current_linear, current_alpha;
static uint32_t current_cms, current_cmt;
static int current_scissor[4];
static struct {
    bool linear;
    uint32_t cms, cmt;
} sampler_states[MAX_CACHED_TEXTURES + 1];

static struct {
    float vertices[1024];
    size_t count;
    unsigned triangles;
    uint32_t shader;
    bool linear, alpha;
    uint32_t cms, cmt;
    int scissor[4];
} capture;

static bool mock_false(void) { return false; }
static bool mock_true(void) { return true; }
static double mock_time(void) { return 0; }
static void mock_void(void) {}
static void mock_title(const char *title) { (void)title; }
static void mock_bool(bool value) { (void)value; }
static void mock_dimensions(uint32_t *width, uint32_t *height) {
    *width = 320;
    *height = 240;
}
static void mock_unload(struct ShaderProgram *shader) { (void)shader; }
static void mock_load(struct ShaderProgram *shader) { current_shader = shader; }
static struct ShaderProgram *mock_lookup(uint32_t id) {
    for (unsigned i = 0; i < shader_count; ++i) {
        if (shaders[i].id == id) return &shaders[i];
    }
    return NULL;
}
static struct ShaderProgram *mock_create(uint32_t id) {
    assert(shader_count < sizeof(shaders) / sizeof(shaders[0]));
    shaders[shader_count].id = id;
    current_shader = &shaders[shader_count++];
    return current_shader;
}
static void mock_shader_info(struct ShaderProgram *shader, uint8_t *inputs, bool textures[2]) {
    struct CCFeatures features;
    gfx_cc_get_features(shader->id, &features);
    *inputs = features.num_inputs;
    textures[0] = features.used_textures[0];
    textures[1] = features.used_textures[1];
}
static uint32_t mock_new_texture(void) { return ++texture_count; }
static void mock_select(int tile, uint32_t id) {
    (void)tile;
    assert(id <= MAX_CACHED_TEXTURES);
    selected_texture = id;
    current_linear = sampler_states[id].linear;
    current_cms = sampler_states[id].cms;
    current_cmt = sampler_states[id].cmt;
}
static void mock_upload(const uint8_t *pixels, int width, int height) {
    assert(selected_texture != 0);
    assert(pixels != NULL);
    ++upload_count;
    last_upload_width = width;
    last_upload_height = height;
    last_upload_alpha = pixels[3];
}
static void mock_sampler(int tile, bool linear, uint32_t cms, uint32_t cmt) {
    assert(tile == 0);
    current_linear = linear;
    current_cms = cms;
    current_cmt = cmt;
    sampler_states[selected_texture].linear = linear;
    sampler_states[selected_texture].cms = cms;
    sampler_states[selected_texture].cmt = cmt;
}
static void mock_viewport(int x, int y, int width, int height) {
    (void)x; (void)y; (void)width; (void)height;
}
static void mock_scissor(int x, int y, int width, int height) {
    current_scissor[0] = x;
    current_scissor[1] = y;
    current_scissor[2] = width;
    current_scissor[3] = height;
}
static void mock_alpha(bool enabled) { current_alpha = enabled; }
static void mock_draw(float *vertices, size_t count, size_t triangles) {
    assert(capture.count + count <= sizeof(capture.vertices) / sizeof(capture.vertices[0]));
    memcpy(capture.vertices + capture.count, vertices, count * sizeof(float));
    capture.count += count;
    capture.triangles += triangles;
    capture.shader = current_shader->id;
    capture.linear = current_linear;
    capture.alpha = current_alpha;
    capture.cms = current_cms;
    capture.cmt = current_cmt;
    memcpy(capture.scissor, current_scissor, sizeof(current_scissor));
}

static struct GfxRenderingAPI mock_renderer = {
    .z_is_from_0_to_1 = mock_false,
    .unload_shader = mock_unload,
    .load_shader = mock_load,
    .create_and_load_new_shader = mock_create,
    .lookup_shader = mock_lookup,
    .shader_get_info = mock_shader_info,
    .new_texture = mock_new_texture,
    .select_texture = mock_select,
    .upload_texture = mock_upload,
    .set_sampler_parameters = mock_sampler,
    .set_depth_test = mock_bool,
    .set_depth_mask = mock_bool,
    .set_zmode_decal = mock_bool,
    .set_viewport = mock_viewport,
    .set_scissor = mock_scissor,
    .set_use_alpha = mock_alpha,
    .draw_triangles = mock_draw,
    .init = mock_void,
    .start_frame = mock_void,
    .end_frame = mock_void
};
static struct GfxWindowManagerAPI mock_window = {
    .init = mock_title,
    .get_dimensions = mock_dimensions,
    .handle_events = mock_void,
    .start_frame = mock_true,
    .swap_buffers_begin = mock_void,
    .get_time = mock_time
};

static void near_value(float value, float expected) {
    if (fabsf(value - expected) > 0.00001f) {
        fprintf(stderr, "Expected %.8f, got %.8f\n", expected, value);
        abort();
    }
}

static const Vtx rotated_quad[] = {
    {{{0, 0, 0}, 0, {0, 256}, {255, 255, 255, 255}}},
    {{{8, 0, 0}, 0, {0, 0}, {255, 255, 255, 255}}},
    {{{8, 16, 0}, 0, {480, 0}, {255, 255, 255, 255}}},
    {{{0, 16, 0}, 0, {480, 256}, {255, 255, 255, 255}}}
};
static const Vtx upright_quad[] = {
    {{{0, 0, 0}, 0, {0, 1024}, {255, 255, 255, 255}}},
    {{{8, 0, 0}, 0, {512, 1024}, {255, 255, 255, 255}}},
    {{{8, 16, 0}, 0, {512, 0}, {255, 255, 255, 255}}},
    {{{0, 16, 0}, 0, {0, 0}, {255, 255, 255, 255}}}
};
static const float projection[4][4] = {
    {2.0f / 320, 0, 0, 0}, {0, 2.0f / 240, 0, 0},
    {0, 0, -1, 0}, {-1, -1, 0, 1}
};
static const float model[4][4] = {
    {1.5f, 0, 0, 0}, {0, 1.5f, 0, 0},
    {0, 0, 1, 0}, {40, 50, 0, 1}
};

/* Execute real GSP/GDP commands. The source quad and texture scales match the
 * US, JP and SH dialogue display lists; EU uses its flipped rectangle path. */
static void render_glyph(unsigned kind, const uint8_t *key, bool textured) {
    Gfx commands[64], *p = commands;
    const bool ia8 = kind == 2 || kind == 3 || kind == 4;
    const unsigned width = ia8 ? 8 : 16;
    const unsigned height = kind == 2 || kind == 3 ? 16 : 8;
    const unsigned load_size = ia8 ? G_IM_SIZ_8b : G_IM_SIZ_16b;
    const unsigned render_size = ia8 ? G_IM_SIZ_8b : G_IM_SIZ_4b;

    gSPMatrix(p++, projection, G_MTX_PROJECTION | G_MTX_LOAD | G_MTX_NOPUSH);
    gSPMatrix(p++, model, G_MTX_MODELVIEW | G_MTX_LOAD | G_MTX_NOPUSH);
    gSPClearGeometryMode(p++, G_LIGHTING | G_CULL_BOTH | G_ZBUFFER | G_FOG);
    gDPSetCycleType(p++, G_CYC_1CYCLE);
    gDPSetRenderMode(p++, G_RM_AA_TEX_EDGE, G_RM_AA_TEX_EDGE2);
    gDPSetTextureFilter(p++, G_TF_POINT);
    gDPSetEnvColor(p++, 64, 128, 192, 128);
    gDPSetScissor(p++, G_SC_NON_INTERLACE, 12, 14, 300, 220);
    if (textured) {
        gDPSetCombineMode(p++, G_CC_FADEA, G_CC_FADEA);
    } else {
        gDPSetCombineMode(p++, G_CC_SHADE, G_CC_SHADE);
    }
    if (key) {
        gDPSetTextureImage(p++, G_IM_FMT_IA, load_size, 1, key);
        gDPSetTile(p++, G_IM_FMT_IA, load_size, 0, 0, G_TX_LOADTILE,
                   0, G_TX_WRAP, 0, 0, G_TX_WRAP, 0, 0);
        gDPLoadBlock(p++, G_TX_LOADTILE, 0, 0, ia8 ? width * height - 1 : 31, 0);
        gDPSetTile(p++, G_IM_FMT_IA, render_size, 1, 0, G_TX_RENDERTILE,
                   0, G_TX_WRAP, 0, 0, G_TX_WRAP, 0, 0);
        gDPSetTileSize(p++, G_TX_RENDERTILE, 0, 0, (width - 1) << 2, (height - 1) << 2);
    }
    if (kind == 1) {
        gSPTextureRectangleFlip(p++, 80 << 2, 100 << 2, 88 << 2, 116 << 2,
                               G_TX_RENDERTILE, 16 << 5, 8 << 5, 1 << 10, 1 << 10);
    } else if (kind == 4) {
        gSPTextureRectangle(p++, 80 << 2, 100 << 2, 88 << 2, 108 << 2,
                           G_TX_RENDERTILE, 0, 0, 1 << 10, 1 << 10);
    } else {
        const unsigned scale = kind == 0 ? 0xffff : 0x8000;
        gSPTexture(p++, scale, scale, 0, G_TX_RENDERTILE, G_ON);
        gSPVertex(p++, kind == 2 ? upright_quad : rotated_quad, 4, 0);
        gSP2Triangles(p++, 0, 1, 2, 0, 0, 2, 3, 0);
    }
    gSPEndDisplayList(p++);
    assert(p - commands <= (int)(sizeof(commands) / sizeof(commands[0])));
    memset(&capture, 0, sizeof(capture));
    gfx_run(commands);
}

static void assert_glyph_render(unsigned kind) {
    assert(capture.triangles == 2);
    assert(capture.count == 60); /* six vertices, xyzw + uv + RGBA */
    assert(capture.linear && capture.alpha);
    assert(capture.cms == G_TX_CLAMP && capture.cmt == G_TX_CLAMP);
    assert(capture.shader & SHADER_OPT_ALPHA);
    assert(!(capture.shader & SHADER_OPT_TEXTURE_EDGE));
    assert(capture.scissor[0] == 12 && capture.scissor[1] == 20);
    assert(capture.scissor[2] == 288 && capture.scissor[3] == 206);

    for (unsigned i = 0; i < 6; ++i) {
        const float *v = &capture.vertices[i * 10];
        const float screen_x = (v[0] + 1.0f) * 160.0f;
        const float screen_y = (1.0f - v[1]) * 120.0f;
        const bool rectangle = kind == 1 || kind == 4;
        const float x0 = rectangle ? 80 : 40;
        const float y0 = rectangle ? 100 : 166;
        const float width = rectangle ? 8 : 12;
        const float height = kind == 4 ? 8 : (rectangle ? 16 : 24);
        const float u = (screen_x - x0) / width;
        const float t = (screen_y - y0) / height;
        assert(fabsf(u) < 0.00001f || fabsf(u - 1) < 0.00001f);
        assert(fabsf(t) < 0.00001f || fabsf(t - 1) < 0.00001f);
        near_value(v[4], u);
        near_value(v[5], t);
        near_value(v[6], 64.0f / 255);
        near_value(v[7], 128.0f / 255);
        near_value(v[8], 192.0f / 255);
        near_value(v[9], 128.0f / 255);
    }
}

int main(void) {
    gfx_init(&mock_window, &mock_renderer, "asset-free font renderer test");
    gfx_start_frame();

    for (unsigned kind = 0; kind < 5; ++kind) {
        unsigned before = upload_count;
        render_glyph(kind, glyph_keys[kind], true);
        assert(upload_count == before + 1);
        assert(last_upload_width == 64);
        assert(last_upload_height == (kind == 4 ? 64 : 128));
        assert(last_upload_alpha == 96); /* fractional coverage is preserved */
        assert_glyph_render(kind);
        render_glyph(kind, glyph_keys[kind], true);
        assert(upload_count == before + 1); /* GPU cache hit */
        assert_glyph_render(kind);
    }

    /* Stale font texture state must not remove a later untextured edge mode. */
    render_glyph(0, NULL, false);
    assert(capture.shader & SHADER_OPT_TEXTURE_EDGE);

    /* Original textures retain their normal upload, filtering and edge shader. */
#ifdef EXTERNAL_DATA
    static const uint8_t ordinary[] = "test/intentional-missing-fallback";
#else
    static const uint8_t ordinary[64] = {[0 ... 63] = 0xff};
#endif
    render_glyph(0, ordinary, true);
    assert(rendering_state.textures[0]->font == NULL);
    assert(!capture.linear);
    assert(capture.cms == G_TX_WRAP && capture.cmt == G_TX_WRAP);
    assert(capture.shader & SHADER_OPT_TEXTURE_EDGE);
#ifdef EXTERNAL_DATA
    assert(last_upload_width == MISSING_W && last_upload_height == MISSING_H);
#else
    assert(last_upload_width == 16 && last_upload_height == 8);
    assert(last_upload_alpha == 255);
#endif

#ifdef EXTERNAL_DATA
    /* A preloaded external filename equal to a generated key is a different
     * texture. Neither cache entry can impersonate the other by string value. */
    static uint8_t collision[32];
    memcpy(collision, glyph_keys[0], sizeof(collision));
    struct TextureHashmapNode *named_node;
    assert(!gfx_texture_cache_lookup(0, &named_node, collision, G_IM_FMT_IA, G_IM_SIZ_4b));
    assert(named_node->font == NULL);
    render_glyph(0, glyph_keys[0], true);
    assert(rendering_state.textures[0] != named_node);
    assert_glyph_render(0);
    struct TextureHashmapNode *named_again;
    assert(gfx_texture_cache_lookup(0, &named_again, collision, G_IM_FMT_IA, G_IM_SIZ_4b));
    assert(named_again == named_node && named_again->font == NULL);
#endif

    /* Reusing a cache slot formerly occupied by a font clears its font state. */
    assert(gfx_texture_cache.pool[0].font != NULL);
    gfx_texture_cache.pool_pos = MAX_CACHED_TEXTURES;
    static const uint8_t replacement[] = "ordinary-replacement";
    struct TextureHashmapNode *reused;
    assert(!gfx_texture_cache_lookup(0, &reused, replacement, G_IM_FMT_IA, G_IM_SIZ_4b));
    assert(reused == &gfx_texture_cache.pool[0]);
    assert(reused->font == NULL);

    puts("PASS: five font layouts, real display lists and matrices, scissor, RGBA, smooth alpha, cache, fallback and sampler isolation");
    return 0;
}
