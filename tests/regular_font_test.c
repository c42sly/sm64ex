/* ROM-free checks of the actual FreeType loader, rasterizer, and cache.
 * Enabled build: regular_font_test TTF [OTF|-] [INVALID_FONT|-] [OUTPUT_DIR]
 * Disabled build: regular_font_test
 * OUTPUT_DIR, when given, must already exist. Representative glyphs are
 * exported as RGBA PAM images for visual inspection with the same pixels
 * consumed by the game's graphics backend. */
#include "pc/regular_font.h"

#include <stdio.h>
#include <stdlib.h>
#include <string.h>

#define CHECK(condition) do { \
    if (!(condition)) { \
        fprintf(stderr, "FAIL %s:%d: %s\n", __FILE__, __LINE__, #condition); \
        exit(1); \
    } \
} while (0)

#ifdef REGULAR_FONTS

static int inspect_image(const struct PcFontTexture *texture, unsigned advance,
                         bool expect_ink) {
    CHECK(texture != NULL);
    CHECK(texture->rgba != NULL);
    CHECK(texture->width == 64);
    CHECK(texture->height == 64 || texture->height == 128);
    bool visible = false;
    bool partial = false;
    int lowest_ink = -1;
    for (unsigned y = 0; y < texture->height; ++y) {
        for (unsigned x = 0; x < texture->width; ++x) {
            const unsigned char *p = texture->rgba + ((size_t)y * texture->width + x) * 4u;
            CHECK(p[0] == 255 && p[1] == 255 && p[2] == 255);
            if (p[3]) {
                CHECK(x != 0 && y != 0);
                CHECK(x + 1u != texture->width && y + 1u != texture->height);
                CHECK(x < advance * 8u);
                visible = true;
                lowest_ink = (int)y;
            }
            if (p[3] > 0 && p[3] < 255)
                partial = true;
        }
    }
    CHECK(visible == expect_ink);
    if (expect_ink)
        CHECK(partial); /* Coverage survives; glyphs are not one-bit masks. */
    return lowest_ink;
}

static void export_image(const char *directory, const char *font_name,
                         uint32_t codepoint, enum PcFontStyle style,
                         unsigned advance, const struct PcFontTexture *texture) {
    if (!directory)
        return;
    char path[4096];
    int len = snprintf(path, sizeof(path), "%s/%s-%s-%04X-advance%u.pam", directory,
                       font_name, style == PC_FONT_DIALOG ? "dialog" : "menu",
                       (unsigned)codepoint, advance);
    CHECK(len > 0 && (size_t)len < sizeof(path));
    FILE *out = fopen(path, "wb");
    CHECK(out != NULL);
    CHECK(fprintf(out, "P7\nWIDTH %u\nHEIGHT %u\nDEPTH 4\nMAXVAL 255\nTUPLTYPE RGB_ALPHA\nENDHDR\n",
                  texture->width, texture->height) > 0);
    size_t bytes = (size_t)texture->width * texture->height * 4u;
    CHECK(fwrite(texture->rgba, 1, bytes, out) == bytes);
    CHECK(fclose(out) == 0);
}

static void check_font(const char *path, const char *name, const char *output_dir) {
    static const struct {
        uint32_t codepoint;
        unsigned advance;
    } samples[] = {
        {'A', 6}, {'g', 6}, {'j', 5}, {0x00E9, 5}, {0x00C4, 6},
        {'M', 8}, {'W', 8}, {'i', 4}, {'f', 5}, {'Q', 6}, {'0', 7},
        {'.', 4}, {',', 4}, {'!', 5}, {'(', 5}, {')', 5}
    };
    pc_font_init(path);
    CHECK(pc_font_enabled());
    CHECK(pc_font_lookup_texture(NULL) == NULL);
    CHECK(pc_font_lookup_texture((const uint8_t *)(uintptr_t)1) == NULL);
    CHECK(pc_font_lookup_texture((const uint8_t *)"not a font key") == NULL);
    CHECK(pc_font_get_texture(0, PC_FONT_DIALOG, PC_FONT_UPRIGHT, 6) == NULL);
    CHECK(pc_font_get_texture(0xD800, PC_FONT_DIALOG, PC_FONT_UPRIGHT, 6) == NULL);
    CHECK(pc_font_get_texture(0x110000, PC_FONT_DIALOG, PC_FONT_UPRIGHT, 6) == NULL);
    CHECK(pc_font_get_texture(0x10FFFF, PC_FONT_DIALOG, PC_FONT_UPRIGHT, 6) == NULL);
    CHECK(pc_font_get_texture('A', PC_FONT_DIALOG, PC_FONT_UPRIGHT, 0) == NULL);
    CHECK(pc_font_get_texture('A', (enum PcFontStyle)10, PC_FONT_UPRIGHT, 6) == NULL);
    CHECK(pc_font_get_texture('A', PC_FONT_DIALOG, (enum PcFontLayout)10, 6) == NULL);

    for (unsigned style = 0; style < 2; ++style) {
        int a_bottom = -1, g_bottom = -1;
        for (unsigned i = 0; i < sizeof(samples) / sizeof(samples[0]); ++i) {
            const uint8_t *key = pc_font_get_texture(samples[i].codepoint,
                                                    (enum PcFontStyle)style,
                                                    PC_FONT_UPRIGHT,
                                                    samples[i].advance);
            CHECK(key != NULL && strlen((const char *)key) > 0);
            CHECK(key == pc_font_get_texture(samples[i].codepoint,
                                             (enum PcFontStyle)style,
                                             PC_FONT_UPRIGHT,
                                             samples[i].advance));
            CHECK(pc_font_lookup_texture(key + 1) == NULL);
            const struct PcFontTexture *texture = pc_font_lookup_texture(key);
            CHECK(texture != NULL && texture->layout == PC_FONT_UPRIGHT);
            CHECK(texture->height == (style == PC_FONT_DIALOG ? 128u : 64u));
            int bottom = inspect_image(texture, samples[i].advance, true);
            if (samples[i].codepoint == 'A') a_bottom = bottom;
            if (samples[i].codepoint == 'g') g_bottom = bottom;
            export_image(output_dir, name, samples[i].codepoint,
                         (enum PcFontStyle)style, samples[i].advance, texture);
        }
        CHECK(g_bottom > a_bottom); /* The shared baseline retains descenders. */
    }

    const uint8_t *upright = pc_font_get_texture('A', PC_FONT_DIALOG, PC_FONT_UPRIGHT, 6);
    for (unsigned layout = PC_FONT_US_DIALOG; layout <= PC_FONT_SH_DIALOG; ++layout) {
        const uint8_t *key = pc_font_get_texture('A', PC_FONT_DIALOG, (enum PcFontLayout)layout, 6);
        CHECK(key != NULL && key != upright);
        const struct PcFontTexture *texture = pc_font_lookup_texture(key);
        CHECK(texture != NULL && texture->layout == (enum PcFontLayout)layout);
        const struct PcFontTexture *normal = pc_font_lookup_texture(upright);
        CHECK(memcmp(texture->rgba, normal->rgba, (size_t)normal->width * normal->height * 4u) == 0);
    }

    const uint8_t *blank = pc_font_get_texture(' ', PC_FONT_DIALOG, PC_FONT_UPRIGHT, 5);
    CHECK(blank != NULL);
    inspect_image(pc_font_lookup_texture(blank), 5, false);

    pc_font_shutdown();
    CHECK(!pc_font_enabled());
    CHECK(pc_font_lookup_texture(upright) == NULL);
    CHECK(pc_font_get_texture('A', PC_FONT_DIALOG, PC_FONT_UPRIGHT, 6) == NULL);
    pc_font_shutdown(); /* Repeated cleanup is safe. */
    printf("PASS: %s font, antialiasing, bounds, baseline, cache, and lifecycle\n", name);
}

int main(int argc, char **argv) {
    if (argc < 2) {
        fprintf(stderr, "usage: %s TTF [OTF|-] [INVALID_FONT|-] [OUTPUT_DIR]\n", argv[0]);
        return 2;
    }
    const char *output_dir = argc > 4 ? argv[4] : NULL;
    pc_font_init(NULL);
    CHECK(!pc_font_enabled());
    check_font(argv[1], "ttf", output_dir);
    if (argc > 2 && strcmp(argv[2], "-") != 0)
        check_font(argv[2], "otf", output_dir);

    /* A failed replacement also closes the previous face and releases glyphs. */
    pc_font_init(argv[1]);
    CHECK(pc_font_get_texture('A', PC_FONT_DIALOG, PC_FONT_UPRIGHT, 6) != NULL);
    pc_font_init("/nonexistent-sm64-regular-font-test/font.ttf");
    CHECK(!pc_font_enabled());
    CHECK(pc_font_get_texture('A', PC_FONT_DIALOG, PC_FONT_UPRIGHT, 6) == NULL);
    if (argc > 3 && strcmp(argv[3], "-") != 0) {
        pc_font_init(argv[3]);
        CHECK(!pc_font_enabled());
    }
    pc_font_init("");
    CHECK(!pc_font_enabled());
    pc_font_shutdown();
    puts("PASS: absent, missing, and invalid font fallback");
    return 0;
}

#else

int main(void) {
    pc_font_init(NULL);
    CHECK(!pc_font_enabled());
    CHECK(pc_font_get_texture('A', PC_FONT_DIALOG, PC_FONT_UPRIGHT, 6) == NULL);
    CHECK(pc_font_lookup_texture((const uint8_t *)(uintptr_t)1) == NULL);
    pc_font_init("ignored.ttf");
    CHECK(!pc_font_enabled());
    pc_font_shutdown();
    puts("PASS: disabled build preserves original textures");
    return 0;
}

#endif
