#!/bin/bash
# Build the tester zip: one folder per processor family, laid out like the SD card root.
#
#   CHDK_SRC=/path/to/chdk-1.7.0 MF_GIT_HASH=<7-char hash> bash scripts/make_release.sh [out_dir]
#
# Put the release toolchain first in PATH (arm-none-eabi-gcc 9 to 11; v0.1.0 uses
# GNU Arm Embedded 10.3-2021.10). Output (default build/release, ignored by git):
#   mfilm-chdk-<tag>.zip                the zip for testers (module, probe, guide; no film tables)
#   mfilm-chdk-<tag>.zip.sha256         its SHA-256 ("<hash>  <name>")
#   mfilm-chdk-<tag>/                   the staged files
#   mfilm-chdk-<tag>-films.zip(.sha256) with MF_LUT_DIR: the optional film look tables
#   mfilm-chdk-<tag>-films/             their staged files
#
# Options (environment):
#   MF_GIT_HASH        git short hash of the commit being released. Required: git in WSL cannot read
#                      a Windows worktree, so the caller passes it. A "-dirty" hash is refused unless
#                      MF_ALLOW_DIRTY=1 (a dirty zip is for local checks only, never for testers).
#   MF_LUT_DIR         the unpacked mfilm-0.2.5-tables.zip of HNGSeries/mfilm-canon-film-simulation
#                      (LOOK00.LUT .. LOOK07.LUT, SPEKTRAFILM_LICENSE.txt, SPEKTRAFILM_CHANGELOG.txt).
#                      Builds the second zip with the film look tables; each table must match its
#                      SHA-256 in scripts/release/LUT-NOTICE.txt. The main zip never has tables.
#   MF_SOURCE_ARCHIVE  a source archive of the same commit (for example from git archive) to ship
#                      inside the zip. Without it INSTALL.txt points to the release tag's source.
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

VERSION="$(sed -n -e 's/^#define MF_VERSION_NUM *"\([^"]*\)".*/\1/p' -e 's/^#define MF_VERSION_STR *MF_VERSION_NUM "\([^"]*\)".*/\1/p' \
           "$REPO/src/mfilm_config.h" | tr -d '\r\n')"
case "$VERSION" in [0-9]*.[0-9]*.[0-9]*) ;; *) echo "FAIL: no MF_VERSION_NUM in src/mfilm_config.h"; exit 1 ;; esac
TAG="$(echo "$VERSION" | tr 'A-Z ' 'a-z-')"             # "0.1.2 Beta": 0.1.2-beta in file names and the tag
LUA_VERSION="$(sed -n 's/^local MF_VERSION = "\([^"]*\)".*/\1/p' "$REPO/scripts/mfilm_probe.lua" | tr -d '\r')"
[ "$LUA_VERSION" = "$VERSION" ] || { echo "FAIL: probe version '$LUA_VERSION' != '$VERSION'"; exit 1; }
grep -q '^local MF_GIT = "dev"' "$REPO/scripts/mfilm_probe.lua" || { echo "FAIL: no 'local MF_GIT = \"dev\"' in the probe"; exit 1; }

GCC_VER="$(arm-none-eabi-gcc -dumpversion)"
case "$GCC_VER" in 9.*|10.*|11.*) ;; *) echo "FAIL: arm-none-eabi-gcc $GCC_VER; the release uses 9 to 11 (put it first in PATH)"; exit 1 ;; esac

NAME="mfilm-chdk-$TAG"
mkdir -p "$OUT"
OUT="$(cd "$OUT" && pwd)"
STAGE="$OUT/$NAME"
FSTAGE="$OUT/$NAME-films"
rm -rf "$STAGE" "$FSTAGE" "$OUT/flt" "$OUT/$NAME.zip" "$OUT/$NAME.zip.sha256" "$OUT/$NAME-films.zip" "$OUT/$NAME-films.zip.sha256"

echo "=== M-Film $VERSION, git $MF_GIT_HASH, $(arm-none-eabi-gcc --version | head -1) ==="
MF_GIT_HASH="$MF_GIT_HASH" bash "$REPO/chdk/build_flt.sh" "$OUT/flt" d45 d6 d7

# Family folder -> build family. The names list the cameras, so a tester picks by model. d7 is for the
# G7 X Mark II with firmware 1.10b or 1.20a only: on 1.01a and 1.01b the core (chdk/build_core.sh) takes its place.
FOLDERS="DIGIC4-5_G12_S95_G15_S110_G1X_SX50HS:d45 DIGIC6_G7X_G5X_G16:d6 DIGIC7_G7XMARKII_FW110B_120A:d7"

LUTS=""
if [ -n "${MF_LUT_DIR:-}" ]; then
    for f in SPEKTRAFILM_LICENSE.txt SPEKTRAFILM_CHANGELOG.txt; do
        [ -s "$MF_LUT_DIR/$f" ] || { echo "FAIL: $MF_LUT_DIR/$f missing (licence of the spektrafilm tables)"; exit 1; }
    done
    for i in 00 01 02 03 04 05 06 07; do
        want="$(tr -d '\r' < "$REPO/scripts/release/LUT-NOTICE.txt" | sed -n "s/^LOOK$i\.LUT  \([0-9a-f]\{64\}\)$/\1/p")"
        [ -n "$want" ] || { echo "FAIL: no SHA-256 for LOOK$i.LUT in scripts/release/LUT-NOTICE.txt"; exit 1; }
        [ -s "$MF_LUT_DIR/LOOK$i.LUT" ] || { echo "FAIL: $MF_LUT_DIR/LOOK$i.LUT missing"; exit 1; }
        got="$(sha256sum "$MF_LUT_DIR/LOOK$i.LUT" | cut -d' ' -f1)"
        [ "$got" = "$want" ] || { echo "FAIL: LOOK$i.LUT is $got, LUT-NOTICE.txt says $want"; exit 1; }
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
done

if [ -n "${MF_SOURCE_ARCHIVE:-}" ]; then
    [ -s "$MF_SOURCE_ARCHIVE" ] || { echo "FAIL: $MF_SOURCE_ARCHIVE missing"; exit 1; }
    SRC_NAME="$(basename "$MF_SOURCE_ARCHIVE")"
    cp "$MF_SOURCE_ARCHIVE" "$STAGE/$SRC_NAME"
    SOURCE_NOTE="The complete source code of this build (git $MF_GIT_HASH) is in $SRC_NAME."
else
    SOURCE_NOTE="The complete source code of this build (git $MF_GIT_HASH) is the tag v$TAG
of https://github.com/HNGSeries/mfilm-canon-film-simulation-CHDK :
    https://github.com/HNGSeries/mfilm-canon-film-simulation-CHDK/tree/v$TAG
The release page offers the same source as \"Source code\" archives."
fi

tr -d '\r' < "$REPO/LICENSE" > "$STAGE/LICENSE.txt"

# A guide from its template: @VERSION@ ("0.1.2 Beta"), @NUM@ (0.1.2), @TAG@, @GIT@ and @SOURCE_NOTE@ filled in, ASCII, CRLF so Notepad on
# any Windows shows the lines. Usage: fill_template <template> <output>
fill_template() {
    VERSION="$VERSION" NUM="${VERSION%% *}" TAG="$TAG" GIT="$MF_GIT_HASH" SOURCE_NOTE="$SOURCE_NOTE" python3 -I - "$1" "$2" <<'PY'
import os, sys
t = open(sys.argv[1], encoding="ascii").read().replace("\r", "")
for k in ("VERSION", "NUM", "TAG", "GIT", "SOURCE_NOTE"):
    t = t.replace("@%s@" % k, os.environ[k])
assert "@" not in t, "unfilled placeholder in " + sys.argv[1]
t.encode("ascii")
open(sys.argv[2], "w", encoding="ascii", newline="\r\n").write(t)
PY
}

# SHA256SUMS.txt of a staged folder, then its deterministic zip and the zip's own SHA-256.
# Usage: pack <name>  (stages $OUT/<name>/, writes $OUT/<name>.zip and $OUT/<name>.zip.sha256)
pack() {
    (cd "$OUT/$1" && find . -type f ! -name SHA256SUMS.txt | sed 's|^\./||' | LC_ALL=C sort | xargs -d '\n' sha256sum > SHA256SUMS.txt)

    SOURCE_DATE_EPOCH="${SOURCE_DATE_EPOCH:-946684800}" python3 -I - "$OUT" "$1" <<'PY'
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
    (cd "$OUT" && sha256sum "$1.zip" > "$1.zip.sha256" && cat "$1.zip.sha256")
    (cd "$OUT" && python3 -I -c "import zipfile,sys; z=zipfile.ZipFile(sys.argv[1]); assert z.testzip() is None; [print(f'{i.file_size:8d}  {i.filename}') for i in z.infolist()]" "$1.zip")
    echo "OK: $OUT/$1.zip"
}

fill_template "$REPO/scripts/release/INSTALL.txt" "$STAGE/INSTALL.txt"
pack "$NAME"

# The film look tables: one folder laid out like the card root (the same tables for every camera),
# their origin and licence, the GPL-2.0 text (five tables are M-Film's own) and spektrafilm's notices.
if [ -n "$LUTS" ]; then
    mkdir -p "$FSTAGE/MFILM/LUT"
    for i in 00 01 02 03 04 05 06 07; do cp "$MF_LUT_DIR/LOOK$i.LUT" "$FSTAGE/MFILM/LUT/"; done
    for f in SPEKTRAFILM_LICENSE.txt SPEKTRAFILM_CHANGELOG.txt; do cp "$MF_LUT_DIR/$f" "$FSTAGE/$f"; done
    tr -d '\r' < "$REPO/scripts/release/LUT-NOTICE.txt" | sed 's/$/\r/' > "$FSTAGE/LUT-NOTICE.txt"
    cp "$STAGE/LICENSE.txt" "$FSTAGE/LICENSE.txt"
    fill_template "$REPO/scripts/release/INSTALL-FILMS.txt" "$FSTAGE/INSTALL.txt"
    pack "$NAME-films"
fi
