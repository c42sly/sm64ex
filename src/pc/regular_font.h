#ifndef PC_REGULAR_FONT_H
#define PC_REGULAR_FONT_H

#include <stdbool.h>
#include <stdint.h>

/* The game's geometry and character advances remain unchanged. */
enum PcFontStyle {
    PC_FONT_DIALOG = 0,
    PC_FONT_MENU = 1
};

/* Generated images are upright; the renderer interprets the old UV layout. */
enum PcFontLayout {
    PC_FONT_UPRIGHT = 0,
    PC_FONT_US_DIALOG = 1,
    PC_FONT_EU_DIALOG = 2,
    PC_FONT_SH_DIALOG = 3
};

struct PcFontTexture {
    const uint8_t *rgba;
    unsigned width;
    unsigned height;
    enum PcFontLayout layout;
};

/* Initialize once before drawing. A NULL/empty path disables replacements.
 * Changing the face requires destroying the renderer's texture cache first. */
void pc_font_init(const char *path);
void pc_font_shutdown(void);
bool pc_font_enabled(void);

/* NULL means use the original game texture. Successful keys remain valid until
 * shutdown and are NUL-terminated for the EXTERNAL_DATA texture cache. */
const uint8_t *pc_font_get_texture(uint32_t codepoint, enum PcFontStyle style,
                                 enum PcFontLayout layout, unsigned advance);

/* Accepts arbitrary game texture pointers. Only exact keys returned above are
 * recognized; this never interprets unrelated texture data as a structure. */
const struct PcFontTexture *pc_font_lookup_texture(const uint8_t *key);

#endif
