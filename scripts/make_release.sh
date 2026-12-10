#!/bin/bash
# Build the tester zip: one folder per processor family, laid out like the SD card root.
#
#   CHDK_SRC=/path/to/chdk-1.7.0 MF_GIT_HASH=<7-char hash> bash scripts/make_release.sh [out_dir]
#
# Put the release toolchain first in PATH (arm-none-eabi-gcc 9 to 11; v0.1.0 uses
# GNU Arm Embedded 10.3-2021.10). Output (default build/release, ignored by git):
#   mfilm-chdk-<version>.zip          the zip for testers
#   mfilm-chdk-<version>.zip.sha256   its SHA-256 ("<hash>  <name>")
#   mfilm-chdk-<version>/             the staged files
#
# Options (environment):
#   MF_GIT_HASH        git short hash of the commit being released. Required: git in WSL cannot read
#                      a Windows worktree, so the caller passes it. A "-dirty" hash is refused unless
#                      MF_ALLOW_DIRTY=1 (a dirty zip is for local checks only, never for testers).
#   MF_LUT_DIR         folder with LOOK00.LUT .. LOOK07.LUT and LUT-NOTICE.txt (origin and licence of
#                      the tables). Off by default: without LUTs every film develops as a neutral print.
#   MF_SOURCE_ARCHIVE  a source archive of the same commit (for example from git archive) to ship
#                      inside the zip. Without it INSTALL.txt carries a source note instead.
#   SOURCE_DATE_EPOCH  time stamp for every zip entry (default 2000-01-01), so the zip is reproducible.
#
# Nothing here writes into the repository outside out_dir, and no binary is ever committed.
set -euo pipefail

REPO="$(cd "$(dirname "$0")/.." && pwd)"
OUT="${1:-$REPO/build/release}"
: "${CHDK_SRC:?set CHDK_SRC to a CHDK 1.7.0 source tree}"
: "${MF_GIT_HASH:?set MF_GIT_HASH to the git short hash of the release commit}"

case "$MF_GIT_HASH" in
    *-dirty) [ "${MF_ALLOW_DIRTY:-0}" = 1 ] || { echo "FAIL: dirty build ($MF_GIT_HASH); commit first or set MF_ALLOW_DIRTY=1"; exit 1; } ;;
esac
case "$MF_GIT_HASH" in *[!0-9a-z-]*|"") echo "FAIL: odd git hash '$MF_GIT_HASH'"; exit 1 ;; esac

VERSION="$(sed -n 's/^#define MF_VERSION_STR *"\([^"]*\)".*/\1/p' "$REPO/src/mfilm_config.h" | tr -d '\r')"
case "$VERSION" in [0-9]*.[0-9]*.[0-9]*) ;; *) echo "FAIL: no MF_VERSION_STR in src/mfilm_config.h"; exit 1 ;; esac
LUA_VERSION="$(sed -n 's/^local MF_VERSION = "\([^"]*\)".*/\1/p' "$REPO/scripts/mfilm_probe.lua" | tr -d '\r')"
[ "$LUA_VERSION" = "$VERSION" ] || { echo "FAIL: probe version '$LUA_VERSION' != '$VERSION'"; exit 1; }
grep -q '^local MF_GIT = "dev"' "$REPO/scripts/mfilm_probe.lua" || { echo "FAIL: no 'local MF_GIT = \"dev\"' in the probe"; exit 1; }

GCC_VER="$(arm-none-eabi-gcc -dumpversion)"
case "$GCC_VER" in 9.*|10.*|11.*) ;; *) echo "FAIL: arm-none-eabi-gcc $GCC_VER; the release uses 9 to 11 (put it first in PATH)"; exit 1 ;; esac

NAME="mfilm-chdk-$VERSION"
mkdir -p "$OUT"
OUT="$(cd "$OUT" && pwd)"
STAGE="$OUT/$NAME"
rm -rf "$STAGE" "$OUT/flt" "$OUT/$NAME.zip" "$OUT/$NAME.zip.sha256"

echo "=== M-Film $VERSION, git $MF_GIT_HASH, $(arm-none-eabi-gcc --version | head -1) ==="
MF_GIT_HASH="$MF_GIT_HASH" bash "$REPO/chdk/build_flt.sh" "$OUT/flt" d45 d6 d7

# Family folder -> build family. The names list the cameras, so a tester picks by model.
FOLDERS="DIGIC4-5_G12_S95_G15_S110_G1X_SX50HS:d45 DIGIC6_G7X_G5X_G16:d6 DIGIC7_G7XMARKII:d7"

LUTS=""
if [ -n "${MF_LUT_DIR:-}" ]; then
    [ -s "$MF_LUT_DIR/LUT-NOTICE.txt" ] || { echo "FAIL: $MF_LUT_DIR/LUT-NOTICE.txt missing (origin and licence of the tables)"; exit 1; }
    for i in 00 01 02 03 04 05 06 07; do
        [ -s "$MF_LUT_DIR/LOOK$i.LUT" ] || { echo "FAIL: $MF_LUT_DIR/LOOK$i.LUT missing"; exit 1; }
    done
    LUTS=1
fi

for pair in $FOLDERS; do
    folder="${pair%%:*}"; fam="${pair##*:}"
    d="$STAGE/$folder"
    mkdir -p "$d/CHDK/MODULES" "$d/CHDK/SCRIPTS"
    cp "$OUT/flt/$fam/MFILM.FLT" "$d/CHDK/MODULES/MFILM.FLT"
    # the probe with the build hash in its first PROBE.LOG line; CRLF-free
    tr -d '\r' < "$REPO/scripts/mfilm_probe.lua" \
        | sed "s/^local MF_GIT = \"dev\"/local MF_GIT = \"$MF_GIT_HASH\"/" > "$d/CHDK/SCRIPTS/MFILMPRB.LUA"
    grep -q "^local MF_GIT = \"$MF_GIT_HASH\"" "$d/CHDK/SCRIPTS/MFILMPRB.LUA"
    if [ -n "$LUTS" ]; then
        mkdir -p "$d/MFILM/LUT"
        for i in 00 01 02 03 04 05 06 07; do cp "$MF_LUT_DIR/LOOK$i.LUT" "$d/MFILM/LUT/"; done
    fi
done

if [ -n "$LUTS" ]; then
    cp "$MF_LUT_DIR/LUT-NOTICE.txt" "$STAGE/LUT-NOTICE.txt"
    LUT_INSTALL="       MFILM/LUT/LOOK00.LUT ... LOOK07.LUT   (film looks, see LUT-NOTICE.txt)
"
    LUT_NOTE=""
else
    LUT_INSTALL=""
    LUT_NOTE="
   This build has no film look tables (LOOKnn.LUT): every film develops
   as a neutral print without the film's colour look. That is expected in this test build.
"
fi

if [ -n "${MF_SOURCE_ARCHIVE:-}" ]; then
    [ -s "$MF_SOURCE_ARCHIVE" ] || { echo "FAIL: $MF_SOURCE_ARCHIVE missing"; exit 1; }
    SRC_NAME="$(basename "$MF_SOURCE_ARCHIVE")"
    cp "$MF_SOURCE_ARCHIVE" "$STAGE/$SRC_NAME"
    SOURCE_NOTE="The complete source code of this build (git $MF_GIT_HASH) is in $SRC_NAME."
else
    SOURCE_NOTE="The complete source code of this build (git $MF_GIT_HASH) is available
from the M-Film team: ask where you downloaded this zip."
fi

tr -d '\r' < "$REPO/LICENSE" > "$STAGE/LICENSE.txt"

# INSTALL.txt from the template; placeholders are whole tokens, filled with python (multi-line values)
VERSION="$VERSION" GIT="$MF_GIT_HASH" LUT_INSTALL="$LUT_INSTALL" LUT_NOTE="$LUT_NOTE" SOURCE_NOTE="$SOURCE_NOTE" \
python3 -I - "$REPO/scripts/release/INSTALL.txt" "$STAGE/INSTALL.txt" <<'PY'
import os, sys
t = open(sys.argv[1], encoding="ascii").read().replace("\r", "")
for k in ("VERSION", "GIT", "LUT_INSTALL", "LUT_NOTE", "SOURCE_NOTE"):
    v = os.environ[k]
    if k in ("LUT_INSTALL", "LUT_NOTE"):
        t = t.replace("@%s@\n" % k, v)          # whole line: an empty value leaves no blank line
    t = t.replace("@%s@" % k, v)
assert "@" not in t.replace("@title", ""), "unfilled placeholder in INSTALL.txt"
t.encode("ascii")
# CRLF so Notepad on any Windows shows the lines
open(sys.argv[2], "w", encoding="ascii", newline="\r\n").write(t)
PY

# SHA-256 of every file (relative paths), then the zip, then the zip's own SHA-256
(cd "$STAGE" && find . -type f ! -name SHA256SUMS.txt | sed 's|^\./||' | LC_ALL=C sort | xargs -d '\n' sha256sum > SHA256SUMS.txt)

SOURCE_DATE_EPOCH="${SOURCE_DATE_EPOCH:-946684800}" python3 -I - "$OUT" "$NAME" <<'PY'
import os, sys, time, zipfile
out, name = sys.argv[1], sys.argv[2]
stamp = time.gmtime(max(int(os.environ["SOURCE_DATE_EPOCH"]), 315532800))[:6]
root = os.path.join(out, name)
files = []
for dp, dn, fn in os.walk(root):
    for f in fn:
        files.append(os.path.relpath(os.path.join(dp, f), out).replace(os.sep, "/"))
with zipfile.ZipFile(os.path.join(out, name + ".zip"), "w", zipfile.ZIP_DEFLATED, compresslevel=9) as z:
    for rel in sorted(files):
        zi = zipfile.ZipInfo(rel, stamp)
        zi.compress_type = zipfile.ZIP_DEFLATED
        zi.external_attr = 0o644 << 16
        zi.create_system = 0
        with open(os.path.join(out, rel), "rb") as fh:
            z.writestr(zi, fh.read())
print(f"{len(files)} files in {name}.zip")
PY

(cd "$OUT" && sha256sum "$NAME.zip" > "$NAME.zip.sha256" && cat "$NAME.zip.sha256")
(cd "$OUT" && python3 -I -c "import zipfile,sys; z=zipfile.ZipFile(sys.argv[1]); assert z.testzip() is None; [print(f'{i.file_size:8d}  {i.filename}') for i in z.infolist()]" "$NAME.zip")
echo "OK: $OUT/$NAME.zip"
