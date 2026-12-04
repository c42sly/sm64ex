/* Region-specific examples from charmap.txt. No ROM or font file required. */
#include <assert.h>
#include <stdint.h>
#include <stdio.h>

#include "pc/regular_font_chars.h"

static void check(uint8_t encoded, uint32_t unicode) {
    if (pc_font_character(encoded) != unicode) {
        fprintf(stderr, "character 0x%02x: expected U+%04x, got U+%04x\n",
                encoded, (unsigned)unicode, (unsigned)pc_font_character(encoded));
        assert(0);
    }
}

int main(void) {
    for (unsigned i = 0; i < 10; ++i) check(i, '0' + i);
    for (unsigned i = 0; i < 26; ++i) check(0x0a + i, 'A' + i);

    /* These are controls or game artwork, never ordinary-font glyphs. */
    const uint8_t unchanged[] = {0x9e, 0xe0, 0xe2, 0xe4, 0xf0, 0xf1,
                                 0xf8, 0xf9, 0xfa, 0xfb, 0xfd, 0xfe, 0xff};
    for (unsigned i = 0; i < sizeof(unchanged); ++i) check(unchanged[i], 0);
    check(0xf2, '!'); check(0xf3, '%'); check(0xf4, '?');

#if defined(VERSION_JP) || defined(VERSION_SH)
    check(0x24, 0);       /* Never interpret Japanese unused slots as Latin a. */
    check(0x40, 0x3042);  /* あ */
    check(0x45, 0x304b);  /* か */
    check(0x50, 0x3061);  /* ち: same slot is an arrow in Western builds. */
    check(0x59, 0x306f);  /* は */
    check(0x6d, 0x3093);  /* ん */
    check(0x6f, 0x3001);  /* 、 */
    check(0x70, 0x30a2);  /* ア */
    check(0x8d, 0x30db);  /* ホ */
    check(0x9d, 0x30f3);  /* ン */
    check(0x9f, 0x30fc);  /* ー */
    check(0xa0, 0x3047);  /* ぇ */
    check(0xa8, 0x3049);  /* ぉ */
    check(0xd0, 0x30a7);  /* ェ, not the Western slash control. */
    check(0xd8, 0x30a9);  /* ォ */
    check(0xf5, 0x300e); check(0xf6, 0x300f);
    check(0xfc, 0x30fb);  /* Katakana middle dot, not Latin middle dot. */
#else
    for (unsigned i = 0; i < 26; ++i) check(0x24 + i, 'a' + i);
    check(0x3e, '\''); check(0x3f, '.'); check(0x6f, ',');
    check(0x9f, '-'); check(0xd0, '/');
    check(0xf5, 0x201c); check(0xf6, 0x201d); check(0xfc, 0x00b7);
    /* Face, arrows and controller buttons must retain the game's artwork. */
    check(0x40, 0); check(0x41, 0);
    for (unsigned i = 0x50; i <= 0x58; ++i) check(i, 0);
    check(0xd1, 0); check(0xd2, 0); /* Compressed "the" and "you". */
#endif

#ifdef VERSION_EU
    static const struct { uint8_t encoded; uint32_t unicode; uint8_t base; } accents[] = {
        {0x60,0x00e0,0x24}, {0x61,0x00e2,0x24}, {0x62,0x00e4,0x24},
        {0x64,0x00c0,0x0a}, {0x65,0x00c2,0x0a}, {0x66,0x00c4,0x0a},
        {0x70,0x00e8,0x28}, {0x71,0x00ea,0x28}, {0x72,0x00eb,0x28}, {0x73,0x00e9,0x28},
        {0x74,0x00c8,0x0e}, {0x75,0x00ca,0x0e}, {0x76,0x00cb,0x0e}, {0x77,0x00c9,0x0e},
        {0x80,0x00f9,0x38}, {0x81,0x00fb,0x38}, {0x82,0x00fc,0x38},
        {0x84,0x00d9,0x1e}, {0x85,0x00db,0x1e}, {0x86,0x00dc,0x1e},
        {0x91,0x00f4,0x32}, {0x92,0x00f6,0x32},
        {0x95,0x00d4,0x18}, {0x96,0x00d6,0x18},
        {0xa1,0x00ee,0xeb}, {0xa2,0x00ef,0xeb}
    };
    for (unsigned i = 0; i < sizeof(accents)/sizeof(accents[0]); ++i) {
        check(accents[i].encoded, accents[i].unicode);
        assert(pc_font_accented_character(accents[i].base, accents[i].encoded & 15)
               == accents[i].unicode);
    }
    check(0xeb,0x0131); check(0xec,0x00df); check(0xed,0x00c7); check(0xee,0x00e7);
    assert(pc_font_accented_character(0x25,0) == 0); /* b has no supplied accent. */
    /* Separate diacritic sprites remain original when a composed glyph is absent. */
    check(0xe7,0); check(0xe8,0); check(0xe9,0); check(0xea,0);
#elif defined(VERSION_US)
    check(0x60,0); check(0x73,0); check(0xa1,0); check(0xec,0);
#endif
    puts("regional character mapping: PASS");
    return 0;
}
