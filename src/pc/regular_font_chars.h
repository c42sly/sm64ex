#ifndef PC_REGULAR_FONT_CHARS_H
#define PC_REGULAR_FONT_CHARS_H

#include <stdint.h>

/* SM64 text is not ASCII. Zero deliberately retains a game symbol/control.
 * These values follow charmap.txt, with regional meanings kept separate. */
static inline uint32_t pc_font_character(uint8_t c) {
    if (c < 10) return '0' + c;
    if (c < 0x24) return 'A' + c - 10;

#if defined(VERSION_JP) || defined(VERSION_SH)
    static const uint16_t hiragana[] = {
        0x3042, 0x3044, 0x3046, 0x3048, 0x304A,
        0x304B, 0x304D, 0x304F, 0x3051, 0x3053,
        0x3055, 0x3057, 0x3059, 0x305B, 0x305D,
        0x305F, 0x3061, 0x3064, 0x3066, 0x3068,
        0x306A, 0x306B, 0x306C, 0x306D, 0x306E,
        0x306F, 0x3072, 0x3075, 0x3078, 0x307B,
        0x307E, 0x307F, 0x3080, 0x3081, 0x3082,
        0x3084, 0x3086, 0x3088,
        0x3089, 0x308A, 0x308B, 0x308C, 0x308D,
        0x308F, 0x3092, 0x3093
    };
    static const uint16_t small_kana[] = {
        0x3047, 0x3063, 0x3083, 0x3085, 0x3087,
        0x3041, 0x3043, 0x3045, 0x3049
    };
    if (c >= 0x40 && c <= 0x6D) return hiragana[c - 0x40];
    if (c >= 0x70 && c <= 0x9D) return hiragana[c - 0x70] + 0x60;
    if (c >= 0xA0 && c <= 0xA8) return small_kana[c - 0xA0];
    if (c >= 0xD0 && c <= 0xD8) return small_kana[c - 0xD0] + 0x60;
    if (c == 0x6F) return 0x3001;
    if (c == 0x9F) return 0x30FC;
    if (c == 0xF5) return 0x300E;
    if (c == 0xF6) return 0x300F;
    if (c == 0xFC) return 0x30FB;
#else
    if (c <= 0x3D) return 'a' + c - 0x24;
    if (c == 0x3E) return '\'';
    if (c == 0x3F) return '.';
    if (c == 0x6F) return ',';
    if (c == 0x9F) return '-';
    if (c == 0xD0) return '/';
    if (c == 0xF5) return 0x201C;
    if (c == 0xF6) return 0x201D;
#ifdef VERSION_EU
    switch (c) {
        case 0x60: return 0x00E0; case 0x61: return 0x00E2; case 0x62: return 0x00E4;
        case 0x64: return 0x00C0; case 0x65: return 0x00C2; case 0x66: return 0x00C4;
        case 0x70: return 0x00E8; case 0x71: return 0x00EA; case 0x72: return 0x00EB;
        case 0x73: return 0x00E9; case 0x74: return 0x00C8; case 0x75: return 0x00CA;
        case 0x76: return 0x00CB; case 0x77: return 0x00C9;
        case 0x80: return 0x00F9; case 0x81: return 0x00FB; case 0x82: return 0x00FC;
        case 0x84: return 0x00D9; case 0x85: return 0x00DB; case 0x86: return 0x00DC;
        case 0x91: return 0x00F4; case 0x92: return 0x00F6;
        case 0x95: return 0x00D4; case 0x96: return 0x00D6;
        case 0xA1: return 0x00EE; case 0xA2: return 0x00EF;
        case 0xEB: return 0x0131; /* dotless i used under a separate accent */
        case 0xEC: return 0x00DF; case 0xED: return 0x00C7; case 0xEE: return 0x00E7;
        default: break;
    }
#endif
#endif
    switch (c) {
        case 0xE1: return '(';
        case 0xE3: return ')';
        case 0xE5: return '&';
        case 0xE6: return ':';
        case 0xF2: return '!';
        case 0xF3: return '%';
        case 0xF4: return '?';
        case 0xF7: return '~';
        case 0xFC: return 0x00B7;
        default: return 0;
    }
}

#ifdef VERSION_EU
/* The EU engine draws accents as two textures. Select a complete Unicode
 * letter instead, allowing FreeType to place its accent correctly. */
static inline uint32_t pc_font_accented_character(uint8_t letter, uint8_t diacritic) {
    uint32_t base = pc_font_character(letter);
    unsigned accent = diacritic & 3; /* grave, circumflex, diaeresis, acute */
    static const uint16_t vowels[10][4] = {
        {0x00E0, 0x00E2, 0x00E4, 0x00E1},
        {0x00C0, 0x00C2, 0x00C4, 0x00C1},
        {0x00E8, 0x00EA, 0x00EB, 0x00E9},
        {0x00C8, 0x00CA, 0x00CB, 0x00C9},
        {0x00F9, 0x00FB, 0x00FC, 0x00FA},
        {0x00D9, 0x00DB, 0x00DC, 0x00DA},
        {0x00F2, 0x00F4, 0x00F6, 0x00F3},
        {0x00D2, 0x00D4, 0x00D6, 0x00D3},
        {0x00EC, 0x00EE, 0x00EF, 0x00ED},
        {0x00CC, 0x00CE, 0x00CF, 0x00CD}
    };
    switch (base) {
        case 'a': return vowels[0][accent]; case 'A': return vowels[1][accent];
        case 'e': return vowels[2][accent]; case 'E': return vowels[3][accent];
        case 'u': return vowels[4][accent]; case 'U': return vowels[5][accent];
        case 'o': return vowels[6][accent]; case 'O': return vowels[7][accent];
        case 'i': case 0x0131: return vowels[8][accent];
        case 'I': return vowels[9][accent];
        default: return 0;
    }
}
#endif

#endif
