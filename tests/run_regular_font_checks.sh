#!/usr/bin/env bash
# Asset-free Linux checks. Requires a C compiler, Python 3 and FreeType headers.
# Optional: --ttf /path/font.ttf --otf /path/font.otf
# CC, PKG_CONFIG, FREETYPE_CFLAGS and FREETYPE_LIBS can override local tools.
set -euo pipefail
project_root=$(cd -- "$(dirname -- "${BASH_SOURCE[0]}")/.." && pwd)
exec python3 - "$project_root" "$@" <<'PY'
import argparse
import os
from pathlib import Path
import shlex
import subprocess
import sys
import tempfile

root = Path(sys.argv[1])
os.chdir(root)
parser = argparse.ArgumentParser(description="Check regular fonts without ROM assets or a game window.")
parser.add_argument("--ttf", type=Path, help="Latin TrueType fixture (DejaVu Sans is suitable)")
parser.add_argument("--otf", type=Path, help="Latin OpenType fixture (Nimbus Sans is suitable)")
args = parser.parse_args(sys.argv[2:])
cc = shlex.split(os.environ.get("CC", "cc"))
pkg = shlex.split(os.environ.get("PKG_CONFIG", "pkg-config"))

def flags(name, option):
    if name in os.environ:
        return shlex.split(os.environ[name])
    try:
        result = subprocess.run(pkg + [option, "freetype2"], check=True,
                                text=True, capture_output=True)
        return shlex.split(result.stdout)
    except (OSError, subprocess.CalledProcessError):
        sys.exit("FreeType development files are required: install libfreetype6-dev pkg-config, "
                 "or set FREETYPE_CFLAGS and FREETYPE_LIBS.")

ft_cflags = flags("FREETYPE_CFLAGS", "--cflags")
ft_libs = flags("FREETYPE_LIBS", "--libs")

def fixture(selected, candidates, required):
    if selected is not None:
        if not selected.is_file():
            sys.exit("Font fixture does not exist: " + str(selected))
        return selected.resolve()
    for name in candidates:
        path = Path(name)
        if path.is_file():
            return path
    if required:
        sys.exit("No default TrueType fixture found. Pass --ttf /path/to/DejaVuSans.ttf.")
    return None

ttf = fixture(args.ttf, [
    "/usr/share/fonts/truetype/dejavu/DejaVuSans.ttf",
    "/usr/share/fonts/truetype/liberation2/LiberationSans-Regular.ttf",
    "/usr/share/fonts/truetype/liberation/LiberationSans-Regular.ttf",
], True)
otf = fixture(args.otf, [
    "/usr/share/fonts/opentype/urw-base35/NimbusSans-Regular.otf",
], False)

def run(command, label=None):
    try:
        result = subprocess.run([str(v) for v in command], text=True, capture_output=True)
    except OSError as error:
        sys.exit(str(error))
    if result.returncode:
        print("FAILED: " + (label or shlex.join([str(v) for v in command])), file=sys.stderr)
        print(result.stdout + result.stderr, file=sys.stderr)
        raise SystemExit(result.returncode)
    if label:
        print("PASS: " + label, flush=True)
    return result

with tempfile.TemporaryDirectory(prefix="sm64-regular-font-check-") as temporary:
    out = Path(temporary)
    common = ["-std=gnu99", "-Iinclude", "-Isrc", "-I.", "-DNON_MATCHING", "-DAVOID_UB"]

    for region in ["US", "EU", "JP", "SH"]:
        binary = out / ("chars-" + region)
        run(cc + common + ["-Wall", "-Wextra", "-Werror", "-DVERSION_" + region,
                          "tests/regular_font_chars_test.c", "-o", binary])
        run([binary], "character mapping " + region)

    binary = out / "cli"
    run(cc + common + ["-Wall", "-Wextra", "-Werror", "-Wno-unused-parameter",
                      "tests/regular_font_cli_test.c", "src/pc/cliopts.c", "src/pc/cheats.c",
                      "-o", binary])
    run([binary], "font CLI choices, missing arguments and long paths")

    binary = out / "disabled"
    run(cc + common + ["-Wall", "-Wextra", "-Werror", "src/pc/regular_font.c",
                      "tests/regular_font_test.c", "-o", binary])
    run([binary], "disabled build without FreeType linkage")

    binary = out / "rasterizer"
    run(cc + common + ["-Wall", "-Wextra", "-Werror", "-DREGULAR_FONTS"] + ft_cflags +
        ["src/pc/regular_font.c", "tests/regular_font_test.c"] + ft_libs + ["-lm", "-o", binary])
    invalid = out / "invalid.ttf"
    invalid.write_bytes(b"This is deliberately not a font file.\n")
    run([binary, ttf, otf if otf else "-", invalid],
        "FreeType rasterizer, bounds, baseline, cache and invalid-file fallback")
    print("TrueType fixture: " + str(ttf), flush=True)
    print("OpenType fixture: " + str(otf) if otf else "SKIP: OpenType fixture absent; supply --otf to cover CFF fonts.",
          flush=True)

    for external in [False, True]:
        binary = out / ("renderer-external" if external else "renderer-embedded")
        defines = ["-DEXTERNAL_DATA"] if external else []
        run(cc + common + ["-O1", "-ffunction-sections", "-fdata-sections", "-DVERSION_US",
                          "-DF3DEX_GBI_2E"] + defines +
            ["tests/regular_font_renderer_test.c", "src/pc/gfx/gfx_cc.c",
             "-Wl,--gc-sections", "-lm", "-o", binary])
        run([binary], "real display-list interpreter with " + ("external" if external else "embedded") + " textures")

    # Generate only text headers. This neither extracts nor needs ROM assets.
    textconv = out / "textconv"
    run(cc + ["-std=c99", "-O2", "-Iinclude", "-Itools", "tools/textconv.c",
              "tools/utf8.c", "tools/hashtable.c", "-o", textconv])
    for name, charmap in [("text_strings", "charmap.txt"), ("text_menu_strings", "charmap_menu.txt"),
                          ("text_options_strings", "charmap.txt")]:
        run([textconv, charmap, "include/" + name + ".h.in", out / (name + ".h")])
    syntax = common + ["-fsyntax-only", "-fsigned-char", "-I" + str(out), "-D_LANGUAGE_C",
                       "-DF3DEX_GBI_2E", "-DRAPI_GL=1", "-DWAPI_SDL2=1", "-DAAPI_SDL2=1",
                       "-DCAPI_SDL2=1", "-DEXT_OPTIONS_MENU"]
    sources = ["src/pc/gfx/gfx_pc.c", "src/pc/cliopts.c", "src/pc/pc_main.c",
               "src/pc/regular_font.c", "src/game/ingame_menu.c"]
    syntax_warnings = set()
    for region in ["US", "EU", "JP", "SH"]:
        for enabled in [False, True]:
            for external in [False, True]:
                defines = ["-DVERSION_" + region]
                if enabled:
                    defines += ["-DREGULAR_FONTS"] + ft_cflags
                if external:
                    defines += ["-DEXTERNAL_DATA"]
                result = run(cc + syntax + defines + sources,
                    f"integration syntax {region}: fonts={int(enabled)}, external={int(external)}")
                syntax_warnings.update(line for line in result.stderr.splitlines() if "warning:" in line)
    for warning in sorted(syntax_warnings):
        print("Compiler warning: " + warning, file=sys.stderr)
    print("All selected checks passed. A full game build and in-game visual check "
          "still require your ROM assets.", flush=True)
PY
