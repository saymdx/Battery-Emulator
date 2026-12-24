#!/usr/bin/env bash
# Builds the firmware for both boards at once on a Linux machine without PlatformIO, such as a
# Claude Code cloud session. Needs root (for the overlay mounts), Python 3.13 and git.
#
#   tools/cloud_build.sh [folder for the .bin files, default ./firmware-out]
#   tools/cloud_build.sh --prepare      only install the tools and warm up the libraries
#   VERSION=13.8.0-lite.2 tools/cloud_build.sh    build under that version number
#   BOARDS=t-2can tools/cloud_build.sh            only one board
#
# The tools and everything already compiled stay in $BE_BUILD_DIR (about 9 GB), so that the next build
# compiles only what changed. The builder deletes the ESP-IDF libraries of one board when it builds the
# other, which costs minutes, so each board has a layer of its own over the shared tools.
set -euo pipefail

REPO=$(cd "$(dirname "$0")/.." && pwd)
DIR=${BE_BUILD_DIR:-$HOME/.cache/be-build}
BOARDS=${BOARDS:-t-can485 t-2can}
PIO_VERSION=6.2.0 # together with .github/workflows/compile-common-image.yml
CORE=$DIR/core
PREPARE=
[ "${1:-}" = --prepare ] && { PREPARE=1; shift; }
OUT=$(realpath -m "${1:-firmware-out}")

mkdir -p "$DIR/py"
exec 9>"$DIR/lock"
flock -n 9 || { echo "Another build is running"; exit 1; }

export PLATFORMIO_CORE_DIR=$CORE PLATFORMIO_SETTING_ENABLE_TELEMETRY=no
printf 'platformio==%s\npioarduino==%s\n' $PIO_VERSION $PIO_VERSION > "$DIR/constraints.txt"
export PIP_CONSTRAINT=$DIR/constraints.txt UV_CONSTRAINT=$DIR/constraints.txt
export GITHUB_REPOSITORY=${GITHUB_REPOSITORY:-saymdx/Battery-Emulator-UA-UI-lite-mod}

# Behind a proxy with a certificate of its own, Python's certifi has to use the machine's list as well
if [ -n "${SSL_CERT_FILE:-}" ]; then
  cat > "$DIR/py/sitecustomize.py" <<'P'
import os
try:
    import certifi, certifi.core
    certifi.where = certifi.core.where = lambda: os.environ["SSL_CERT_FILE"]
except ImportError:
    pass
P
  export PYTHONPATH=$DIR/py
fi

# ── Tools: once, and again when the platform in platformio.ini or this file changes ──
STAMP=$({ grep '^platform = ' "$REPO/platformio.ini"; echo $PIO_VERSION; } | sha256sum | cut -c1-16)
if [ "$(cat "$DIR/ready" 2>/dev/null)" != "$STAMP" ]; then
  echo "Installing the build tools, a few minutes"
  rm -rf "$DIR/ready" "$CORE" "$DIR/venv" "$DIR"/board-*
  python3 -m venv "$DIR/venv"
  "$DIR/venv/bin/pip" install -q --disable-pip-version-check "platformio==$PIO_VERSION"
  # PlatformIO asks its own registry for SCons, although the platform has just installed that version from
  # GitHub, and the registry may be out of reach. Let it take the installed one: here, and further down for
  # the copies of PlatformIO that the builder installs itself.
  core_py=$(echo "$DIR"/venv/lib/python3*/site-packages/platformio/package/manager/core.py)
  sed -i 's/owner="platformio", name=name/name=name/' "$core_py"
  grep -q '^ *name=name' "$core_py" || { echo "PlatformIO has changed, look at the SCons step"; exit 1; }
  mkdir -p "$DIR/tools-src"
  git -C "$REPO" archive HEAD platformio.ini boards tools sdkconfig.be_size.defaults | tar x -C "$DIR/tools-src"
  mkdir -p "$DIR/tools-src/Software"
  (cd "$DIR/tools-src" && "$DIR/venv/bin/pio" pkg install -e t-can485 -e t-2can) > "$DIR/tools.log" 2>&1 ||
    { tail -30 "$DIR/tools.log"; exit 1; }
  "$DIR/venv/bin/python" - "$CORE/packages/tool-scons/.piopm" <<'P'
import json, sys
with open(sys.argv[1]) as f:
    data = json.load(f)
data["spec"]["owner"] = "platformio"
with open(sys.argv[1], "w") as f:
    json.dump(data, f)
P
  echo "$STAMP" > "$DIR/ready"
fi

# Every file of the folder that git doesn't ignore
files() {
  git ls-files -z -co --exclude-standard | while IFS= read -rd '' f; do
    if [ -e "$f" ] || [ -L "$f" ]; then printf '%s\0' "$f"; fi
  done
}

# ── One board, in a mount namespace of its own ──
build() {
  local board=$1 b=$DIR/board-$1
  mkdir -p "$b/upper" "$b/work" "$b/src"
  # What the builder generates (ignored by git) stays, the rest becomes what is in the repository folder,
  # with uncommitted changes
  rm -rf "$b/src/.git"
  cp -a "$REPO/.git" "$b/src/.git"
  (cd "$b/src" && files | LC_ALL=C sort -z) > "$b/old"
  (cd "$REPO" && files | LC_ALL=C sort -z) > "$b/new"
  LC_ALL=C comm -z -23 "$b/old" "$b/new" | (cd "$b/src" && xargs -0r rm -f --)
  tar c -C "$REPO" --null -T "$b/new" | tar x -C "$b/src"
  # The builder compares this time to decide whether the libraries are up to date
  touch -m -d 2026-01-01 "$b/src/sdkconfig.be_size.defaults"
  if [ -n "${VERSION:-}" ]; then
    git -C "$b/src" tag -f "$VERSION" HEAD > /dev/null
  fi
  unshare -m bash -c '
    mount -t overlay overlay -o "lowerdir=$1,upperdir=$2/upper,workdir=$2/work" "$1"
    export IDF_COMPONENT_CACHE_PATH=$2/components
    cd "$2/src" && exec "$3" run -e "$4" -j "$5"
  ' _ "$CORE" "$b" "$DIR/venv/bin/pio" "$board" "$(nproc)" > "$b/build.log" 2>&1
}

START=$SECONDS
declare -A pids
for board in $BOARDS; do
  build "$board" 9>&- &
  pids[$board]=$!
done
failed=
for board in $BOARDS; do
  if wait "${pids[$board]}"; then
    echo "$board: built in $((SECONDS - START)) s. $(grep '^Flash:' "$DIR/board-$board/build.log" | tail -1)"
  else
    failed=1
    echo "$board: FAILED, see $DIR/board-$board/build.log"
    grep -E 'error|Error' "$DIR/board-$board/build.log" | head -20 || true
  fi
done
[ -z "$failed" ] || exit 1
[ -z "$PREPARE" ] || exit 0

# ── Files, checked ──
mkdir -p "$OUT"
declare -A names=([t-can485]=T-CAN485 [t-2can]=T-2CAN) chips=([t-can485]=esp32 [t-2can]=esp32s3)
for board in $BOARDS; do
  bin=$DIR/board-$board/src/.pio/build/$board
  version=$(grep -aoP 'BEVR\K[ -~]+' "$bin/firmware.bin" | head -1)
  name=BE_$(echo "$version" | sed 's/ .*//')_${names[$board]}
  "$CORE/penv/bin/python" -m esptool --chip "${chips[$board]}" image-info "$bin/firmware.bin" > "$DIR/info.txt" 2>&1
  [ "$(grep -c '(valid)' "$DIR/info.txt")" = 2 ] || { echo "$board: the image is damaged"; exit 1; }
  cp "$bin/firmware.factory.bin" "$OUT/$name.factory.bin"
  cp "$bin/firmware.bin" "$OUT/$name.ota.bin"
  echo "$board: $version"
done
ls -l "$OUT"
