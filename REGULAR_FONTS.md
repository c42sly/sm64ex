# Regular TrueType and OpenType fonts for sm64ex

This edition loads ordinary scalable Unicode `.ttf` and `.otf` files at runtime
with FreeType. It rasterises glyphs at higher resolution and passes them through
the game's existing PC rendering pipeline. Changing the font does not require
rebuilding the game.

Base project: <https://github.com/sm64pc/sm64ex>, branch `nightly`, commit
`d7ca2c04364a6dd0dac58b47151e04e26887e6f0`.

This is a modified copy of that upstream version. It does not incorporate
changes from another local checkout. No game ROM, extracted game assets,
commercial font, or prebuilt game executable is included.

## Quick start on Ubuntu / Debian

Extract the source archive and open a terminal inside `sm64ex-regular-fonts`.
Install the normal sm64ex build dependencies and the font dependency:

```bash
sudo apt install build-essential git python3 pkg-config bsdextrautils libsdl2-dev libglew-dev libfreetype6-dev fonts-dejavu-core
```

If those normal game build dependencies are already installed, the additional
development dependency is `libfreetype6-dev`, with `pkg-config` used to find it.
`fonts-dejavu-core` provides the example font below.

Put your existing US ROM in this source directory as `baserom.us.z64`. If it is
already in the reference extraction checkout used earlier:

```bash
cp "$HOME/sm64-font-reference/baserom.us.z64" ./baserom.us.z64
```

Build and launch:

```bash
make VERSION=us -j2
./build/us_pc/sm64.us.f3dex2e --font /usr/share/fonts/truetype/dejavu/DejaVuSans.ttf
```

Use the equivalent file and `VERSION=eu` if your ROM is European; that build's
executable is `./build/eu_pc/sm64.eu.f3dex2e`.

The font feature works independently of `EXTERNAL_DATA`. Keep any build
options you require, such as `EXTERNAL_DATA=1` or `BETTERCAMERA=1`. The legacy
OpenGL renderer also uses the common texture import path:

```bash
make VERSION=us RENDER_API=GL_LEGACY -j2
```

Run `make clean` before changing build options in an already built copy.
This clears generated build output, not the source or your input ROM. Keep
your existing working game directory separate while trying this copy.

## Select a font

Use an explicit path, quoting paths containing spaces:

```bash
./build/us_pc/sm64.us.f3dex2e --font "/path/to/My Font.ttf"
./build/us_pc/sm64.us.f3dex2e --font "/path/to/My Font.otf"
```

The file can keep its original name. Relative paths are relative to the
working directory. An initial `!` means the executable directory, matching
sm64ex's existing path convention:

```bash
./build/us_pc/sm64.us.f3dex2e --font '!/fonts/My Font.ttf'
```

Alternatively, copy a font next to the executable as `font.ttf` or `font.otf`
and launch normally:

```bash
cp /usr/share/fonts/truetype/dejavu/DejaVuSans.ttf build/us_pc/font.ttf
./build/us_pc/sm64.us.f3dex2e
```

Without `--font`, the first existing file in this order is selected:

1. `font.ttf`, then `font.otf`, beside the executable.
2. `fonts/dialog.ttf`, then `fonts/dialog.otf`, beside the executable.
3. The same four names in the current working directory.

Files inside a texture-pack ZIP are not searched for fonts. If the selected
file cannot be loaded, the game reports the failure and uses its original
font. It does not silently switch to a different font further down the list.
If a valid font lacks an individual character, that character uses the
original game glyph.

Restart the game after changing a font. Runtime hot reload is intentionally
not provided.

## Restore the original font

```bash
./build/us_pc/sm64.us.f3dex2e --no-font
```

This overrides automatic discovery. When both `--font` and `--no-font` are
supplied, the last valid font option wins.

To compile without the font dependency at all:

```bash
make clean
make VERSION=us REGULAR_FONTS=0 -j2
```

## What changes

| Text or feature | Behaviour |
| --- | --- |
| NPC dialogue, signs and ordinary small text | Uses the chosen font for supported characters |
| Pause/options text using the main font | Uses the chosen font |
| Small file-select/menu text | Uses the chosen font |
| European accented vowels and menu umlauts | Uses a complete accented glyph when available |
| Buttons, arrows, coins, stars and other game icons | Uses original textures |
| Colourful HUD lettering, title artwork and ending credits font | Uses original textures |
| Dialogue line breaks, page transitions, spacing and menu centring | Uses the original layout |
| Text colours, fades, transforms and scissor rectangles | Uses the existing rendering commands |
| Other game textures and their filtering | Uses the original settings |

The renderer supports TrueType outlines and CFF OpenType outlines through
FreeType. Fonts must be scalable and have a Unicode character map. Colour
emoji fonts and general-purpose complex-script text shaping are outside the
scope of this change. Japanese kana have their regional mappings; existing
dakuten/handakuten overlays remain game graphics rather than new text shaping.

### Layout choices

SM64 dialogue includes deliberately authored line breaks. Replacing its
advance widths globally with arbitrary font metrics would change where text
fits. This implementation keeps those widths, fits each glyph into its
original cell, and shares a baseline within each text style. Wide glyphs can
be compressed horizontally to fit; unusual fonts therefore need a visual
check. It does not add automatic line wrapping, kerning, or ligatures.

Dialogue glyphs are rasterised into 64 by 128 pixel RGBA textures and small
menu glyphs into 64 by 64. These are eight times the logical grid in each
dimension. Alpha coverage and linear filtering give smooth edges without
changing the filtering of world textures.

The original US dialogue UVs are rotated; European dialogue uses flipped
rectangles; Japanese and Shindou paths differ again. The new renderer maps
these coordinates to upright glyphs while preserving the original geometry.

## Implementation

- `src/pc/regular_font.c` owns FreeType loading, glyph metrics, rasterisation,
  bounded caching and shutdown. Unsupported or invalid input falls back.
- `src/pc/regular_font_chars.h` translates the game's encoded character values
  into Unicode, keeping regional meanings and game symbols separate.
- `src/game/ingame_menu.c` substitutes glyph texture keys at the point where
  dialogue and small menu characters are drawn.
- `src/pc/gfx/gfx_pc.c` uploads the high-resolution texture, restores its
  orientation and gives it linear filtering, clamping and smooth alpha.
- `src/pc/cliopts.c` and `src/pc/pc_main.c` select and initialise the font.
- `Makefile` enables `REGULAR_FONTS=1` by default. `PKG_CONFIG`,
  `FREETYPE_CFLAGS` and `FREETYPE_LIBS` can be overridden for other toolchains.

The texture keys are stable NUL-terminated strings so both embedded-asset
and external-texture builds can cache them. Recognising a generated texture
uses a constant-time pointer check rather than interpreting arbitrary game
texture bytes. Glyphs are cached and reused instead of rasterised each frame.

## Verification and remaining check

The included tests exercise real TrueType and CFF OpenType rasterisation,
missing and invalid fonts, character fallback, glyph-cache behaviour and
regional character mappings. The graphics tests use the actual PC display-list
interpreter with a mock graphics backend, so they can run without ROM assets.
They check texture upload, orientation, caching, filtering and alpha handling.

Run them from the project directory:

```bash
./tests/run_regular_font_checks.sh
```

The script looks for DejaVu Sans and Nimbus Sans in their usual Linux locations.
Use `--ttf /path/font.ttf --otf /path/font.otf` to select equivalent fixtures.
It explicitly reports when an OpenType fixture is absent and that portion is
skipped. TrueType, CFF OpenType and all 16 region/font/external-data compile
combinations were covered during development.

The changed game translation units are also compiled independently of ROM
extraction. These checks do not constitute a full asset-linked game build or
play test. No ROM was available in the development environment, so the full
game still needs to be built and visually checked with your existing ROM.
Check a sign/NPC dialogue, the pause/options menu and file-select text after
building; compare with `--no-font` if necessary.

For upstream build details, see
<https://github.com/sm64pc/sm64ex/wiki/Compiling-on-Linux>.
FreeType's supported formats and rendering scope are described at
<https://freetype.org/freetype2/docs/index.html>.
