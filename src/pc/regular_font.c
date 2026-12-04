#include "regular_font.h"

#include <stddef.h>
#include <stdio.h>

#ifdef REGULAR_FONTS

#include <math.h>
#include <stdlib.h>
#include <string.h>

#include <ft2build.h>
#include FT_FREETYPE_H
#include FT_OUTLINE_H

/* Eight samples per original screen pixel keeps the existing 8-pixel-wide
 * quads usable at normal desktop resolutions without expanding their layout. */
#define FONT_RASTER_SCALE 8u
#define FONT_CACHE_SIZE 1024u
#define FONT_BORDER 2.0

struct FontMetrics {
    FT_F26Dot6 character_height;
    int baseline;
    unsigned height;
};

struct FontGlyph {
    bool used;
    uint32_t codepoint;
    enum PcFontStyle style;
    enum PcFontLayout layout;
    unsigned advance;
    uint8_t key[64];
    struct PcFontTexture texture;
};

static FT_Library font_library;
static FT_Face font_face;
static struct FontMetrics font_metrics[2];
static struct FontGlyph font_cache[FONT_CACHE_SIZE];
static bool cache_full_reported;

static double smaller(double a, double b) {
    return a < b ? a : b;
}

static double larger(double a, double b) {
    return a > b ? a : b;
}

static bool configure_metrics(void) {
    double cap_height = font_face->units_per_EM * 0.7;
    FT_UInt h = FT_Get_Char_Index(font_face, 'H');
    if (h && !FT_Load_Glyph(font_face, h, FT_LOAD_NO_SCALE | FT_LOAD_NO_HINTING | FT_LOAD_NO_BITMAP)) {
        if (font_face->glyph->metrics.height > 0)
            cap_height = (double)font_face->glyph->metrics.height;
    }

    if (font_face->units_per_EM == 0 || cap_height <= 0.0)
        return false;

    const double ascent = larger((double)font_face->ascender, cap_height);
    const double descent = larger(-(double)font_face->descender, 0.0);

    for (unsigned i = 0; i < 2; ++i) {
        const unsigned height = (i == PC_FONT_DIALOG ? 16u : 8u) * FONT_RASTER_SCALE;
        const double nominal_cap = (i == PC_FONT_DIALOG ? 8.0 : 6.0) * FONT_RASTER_SCALE;
        const double nominal_baseline = (i == PC_FONT_DIALOG ? 11.0 : 6.5) * FONT_RASTER_SCALE;
        const double scale = smaller(nominal_cap / cap_height,
                                     (height - 2.0 * FONT_BORDER) / (ascent + descent));
        const double character_height = scale * font_face->units_per_EM * 64.0;
        if (!isfinite(character_height) || character_height < 64.0 || character_height > 65536.0)
            return false;

        /* All letters of a style share this baseline and size, including
         * accents and descenders. Unusual outlines get a final fit below. */
        double baseline = larger(nominal_baseline, FONT_BORDER + ascent * scale);
        baseline = smaller(baseline, height - FONT_BORDER - descent * scale);
        font_metrics[i].character_height = (FT_F26Dot6)lround(character_height);
        font_metrics[i].baseline = (int)lround(baseline);
        font_metrics[i].height = height;
    }

    return true;
}

void pc_font_shutdown(void) {
    for (unsigned i = 0; i < FONT_CACHE_SIZE; ++i)
        free((void *)font_cache[i].texture.rgba);
    memset(font_cache, 0, sizeof(font_cache));
    memset(font_metrics, 0, sizeof(font_metrics));
    cache_full_reported = false;

    if (font_face) {
        FT_Done_Face(font_face);
        font_face = NULL;
    }
    if (font_library) {
        FT_Done_FreeType(font_library);
        font_library = NULL;
    }
}

void pc_font_init(const char *path) {
    pc_font_shutdown();
    if (!path || !*path)
        return;

    FT_Error error = FT_Init_FreeType(&font_library);
    if (!error)
        error = FT_New_Face(font_library, path, 0, &font_face);
    if (error) {
        fprintf(stderr, "Regular fonts: could not load '%s' (FreeType error %d); using original glyphs.\n",
                path, (int)error);
        pc_font_shutdown();
        return;
    }

    if (!FT_IS_SCALABLE(font_face) || FT_Select_Charmap(font_face, FT_ENCODING_UNICODE)
        || !configure_metrics()) {
        fprintf(stderr, "Regular fonts: '%s' is not a usable scalable Unicode font; using original glyphs.\n", path);
        pc_font_shutdown();
        return;
    }

    fprintf(stdout, "Regular fonts: loaded %s (%s).\n", path,
            font_face->family_name ? font_face->family_name : "unnamed font");
}

bool pc_font_enabled(void) {
    return font_face != NULL;
}

static unsigned glyph_hash(uint32_t codepoint, enum PcFontStyle style,
                           enum PcFontLayout layout, unsigned advance) {
    uint32_t h = codepoint * 2654435761u;
    h ^= ((uint32_t)style + 1u) * 2246822519u;
    h ^= ((uint32_t)layout + 1u) * 3266489917u;
    h ^= advance * 668265263u;
    return h & (FONT_CACHE_SIZE - 1u);
}

static bool rasterize_glyph(struct FontGlyph *entry) {
    const FT_UInt glyph_index = FT_Get_Char_Index(font_face, entry->codepoint);
    if (!glyph_index)
        return false;

    const struct FontMetrics *metrics = &font_metrics[entry->style];
    if (FT_Set_Char_Size(font_face, 0, metrics->character_height, 72, 72)
        || FT_Load_Glyph(font_face, glyph_index, FT_LOAD_NO_HINTING | FT_LOAD_NO_BITMAP))
        return false;

    FT_GlyphSlot glyph = font_face->glyph;
    if (glyph->format != FT_GLYPH_FORMAT_OUTLINE)
        return false;

    FT_BBox box;
    FT_Outline_Get_CBox(&glyph->outline, &box);
    const double left = smaller(0.0, box.xMin / 64.0);
    const double right = larger(glyph->advance.x / 64.0, box.xMax / 64.0);
    const double span = larger(right - left, 0.0);
    const double available_width = entry->advance * FONT_RASTER_SCALE - 2.0 * FONT_BORDER;
    const double x_scale = span > 0.0 ? smaller(1.0, available_width / span) : 1.0;
    double y_scale = 1.0;

    /* Some fonts have ink outside their advertised line metrics. Fit it about
     * the shared baseline instead of cropping an accent or a descender. */
    if (box.yMax > 0)
        y_scale = smaller(y_scale, (metrics->baseline - FONT_BORDER) / (box.yMax / 64.0));
    if (box.yMin < 0)
        y_scale = smaller(y_scale, (metrics->height - FONT_BORDER - metrics->baseline) / (-box.yMin / 64.0));
    if (x_scale <= 0.0 || y_scale <= 0.0)
        return false;

    FT_Matrix transform = {
        (FT_Fixed)lround(x_scale * 65536.0), 0,
        0, (FT_Fixed)lround(y_scale * 65536.0)
    };
    FT_Outline_Transform(&glyph->outline, &transform);

    /* Center the font's natural advance in the game's existing advance. The
     * adjustment for a negative bearing keeps italic overhangs in the cell. */
    const double pen_x = FONT_BORDER + (available_width - span * x_scale) * 0.5 - left * x_scale;
    FT_Outline_Translate(&glyph->outline, (FT_Pos)lround(pen_x * 64.0), 0);

    if (FT_Render_Glyph(glyph, FT_RENDER_MODE_NORMAL))
        return false;

    const FT_Bitmap *bitmap = &glyph->bitmap;
    if (bitmap->pixel_mode != FT_PIXEL_MODE_GRAY && bitmap->pixel_mode != FT_PIXEL_MODE_MONO
        && bitmap->width && bitmap->rows)
        return false;

    const unsigned width = 8u * FONT_RASTER_SCALE;
    const unsigned height = metrics->height;
    uint8_t *pixels = malloc((size_t)width * height * 4u);
    if (!pixels)
        return false;

    for (size_t i = 0; i < (size_t)width * height; ++i) {
        pixels[i * 4u + 0] = 255;
        pixels[i * 4u + 1] = 255;
        pixels[i * 4u + 2] = 255;
        pixels[i * 4u + 3] = 0;
    }

    const int origin_x = glyph->bitmap_left;
    const int origin_y = metrics->baseline - glyph->bitmap_top;
    const size_t pitch = (size_t)(bitmap->pitch < 0 ? -(long)bitmap->pitch : bitmap->pitch);
    for (unsigned y = 0; y < bitmap->rows; ++y) {
        const int destination_y = origin_y + (int)y;
        if (destination_y < 0 || destination_y >= (int)height)
            continue;
        const unsigned source_y = bitmap->pitch < 0 ? bitmap->rows - 1u - y : y;
        const uint8_t *row = bitmap->buffer + source_y * pitch;
        for (unsigned x = 0; x < bitmap->width; ++x) {
            const int destination_x = origin_x + (int)x;
            if (destination_x < 0 || destination_x >= (int)width)
                continue;
            unsigned coverage;
            if (bitmap->pixel_mode == FT_PIXEL_MODE_MONO)
                coverage = (row[x / 8u] & (0x80u >> (x % 8u))) ? 255u : 0u;
            else
                coverage = bitmap->num_grays > 1 ? (unsigned)row[x] * 255u / (bitmap->num_grays - 1u) : 0u;
            pixels[((size_t)destination_y * width + (unsigned)destination_x) * 4u + 3u] = (uint8_t)coverage;
        }
    }

    entry->texture.rgba = pixels;
    entry->texture.width = width;
    entry->texture.height = height;
    entry->texture.layout = entry->layout;
    return true;
}

const uint8_t *pc_font_get_texture(uint32_t codepoint, enum PcFontStyle style,
                                 enum PcFontLayout layout, unsigned advance) {
    if (!font_face || codepoint == 0 || codepoint > 0x10FFFFu
        || (codepoint >= 0xD800u && codepoint <= 0xDFFFu)
        || (style != PC_FONT_DIALOG && style != PC_FONT_MENU)
        || layout < PC_FONT_UPRIGHT || layout > PC_FONT_SH_DIALOG || advance == 0)
        return NULL;

    /* A glyph never extends beyond its original 8-pixel-wide texture quad. */
    if (advance > 8u)
        advance = 8u;

    const unsigned start = glyph_hash(codepoint, style, layout, advance);
    for (unsigned probe = 0; probe < FONT_CACHE_SIZE; ++probe) {
        struct FontGlyph *entry = &font_cache[(start + probe) & (FONT_CACHE_SIZE - 1u)];
        if (entry->used) {
            if (entry->codepoint == codepoint && entry->style == style
                && entry->layout == layout && entry->advance == advance)
                return entry->texture.rgba ? entry->key : NULL;
            continue;
        }

        /* Failed/missing glyphs are cached too: do not retry them each frame. */
        entry->used = true;
        entry->codepoint = codepoint;
        entry->style = style;
        entry->layout = layout;
        entry->advance = advance;
        snprintf((char *)entry->key, sizeof(entry->key), "@sm64/regular-font/%06x/%u/%u/%u",
                 (unsigned)codepoint, (unsigned)style, (unsigned)layout, advance);
        return rasterize_glyph(entry) ? entry->key : NULL;
    }

    if (!cache_full_reported) {
        fprintf(stderr, "Regular fonts: glyph cache is full; further characters use original glyphs.\n");
        cache_full_reported = true;
    }
    return NULL;
}

const struct PcFontTexture *pc_font_lookup_texture(const uint8_t *key) {
    if (!font_face || !key)
        return NULL;

    /* Keys occupy a fixed field in the bounded static array. Use integer
     * addresses only to select a candidate, then require pointer equality.
     * Nothing at the caller's pointer is ever dereferenced or parsed. */
    const uintptr_t first = (uintptr_t)font_cache[0].key;
    const uintptr_t address = (uintptr_t)key;
    if (address < first)
        return NULL;
    const uintptr_t offset = address - first;
    if (offset % sizeof(font_cache[0]) != 0)
        return NULL;
    const uintptr_t index = offset / sizeof(font_cache[0]);
    if (index >= FONT_CACHE_SIZE)
        return NULL;
    const struct FontGlyph *entry = &font_cache[index];
    return entry->used && key == entry->key && entry->texture.rgba ? &entry->texture : NULL;
}

#else

void pc_font_init(const char *path) {
    if (path && *path)
        fprintf(stderr, "Regular fonts: this build has no font support; rebuild with REGULAR_FONTS=1.\n");
}

void pc_font_shutdown(void) {
}

bool pc_font_enabled(void) {
    return false;
}

const uint8_t *pc_font_get_texture(uint32_t codepoint, enum PcFontStyle style,
                                 enum PcFontLayout layout, unsigned advance) {
    (void)codepoint;
    (void)style;
    (void)layout;
    (void)advance;
    return NULL;
}

const struct PcFontTexture *pc_font_lookup_texture(const uint8_t *key) {
    (void)key;
    return NULL;
}

#endif
