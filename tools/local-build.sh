#!/usr/bin/env bash
# Local build and test harness for SuperTux Remastered (Ubuntu 24.04 style hosts).
#
#   tools/local-build.sh deps         apt packages + SDL3/SDL3_image/SDL3_ttf into $STDEPS/prefix
#   tools/local-build.sh native       configure (once) and build supertux2 into build/
#   tools/local-build.sh test-build   configure with -DBUILD_TESTING=ON into build.test/, build, ctest
#   tools/local-build.sh smoke        headless render smoke (Xvfb + Vulkan lavapipe), saves a screenshot
#   tools/local-build.sh wasm-deps    emsdk + WebAssembly dependency libraries
#   tools/local-build.sh wasm         configure (once) and build the WebAssembly target into build.wasm/
#   tools/local-build.sh wasm-smoke   run web/run-wasm-smoke.mjs against build.wasm/ in Chromium
#   tools/local-build.sh all          deps native smoke wasm wasm-smoke
#
# Every step is idempotent: finished work is detected and skipped, and the build
# steps are plain incremental cmake/ninja runs. See docs/building-locally.md.
#
# Overridable environment: STDEPS, EMSDK_DIR, WASM_DEPS, JOBS, SMOKE_OUT, SMOKE_LEVEL,
# BUILD_TYPE, VK_ICD_FILENAMES, SUPERTUX_WASM_SMOKE_TIMEOUT_MS.

set -euo pipefail

ROOT="$(cd "$(dirname "${BASH_SOURCE[0]}")/.." && pwd)"
STDEPS="${STDEPS:-/opt/stdeps}"
PREFIX="$STDEPS/prefix"
EMSDK_DIR="${EMSDK_DIR:-/opt/emsdk}"
EMSDK_VERSION="${EMSDK_VERSION:-6.0.3}"   # keep in sync with .github/workflows/wasm.yml
WASM_DEPS="${WASM_DEPS:-/opt/wasm-deps}"
JOBS="${JOBS:-$(nproc)}"
BUILD_TYPE="${BUILD_TYPE:-Release}"
# The build dir names below match the "build.*/" rule in .gitignore.
NATIVE_DIR="$ROOT/build"
TEST_DIR="$ROOT/build.test"
WASM_DIR="$ROOT/build.wasm"
SMOKE_OUT="${SMOKE_OUT:-$ROOT/build/smoke}"
SMOKE_LEVEL="${SMOKE_LEVEL:-$ROOT/data/levels/bonus1/ice_test.stl}"

# SDL versions; the repo has no pin for native builds, so these match what
# external/XDL_wgpu and the vcpkg/emscripten ports use (SDL 3.4.x, SDL_ttf 3.2.x).
SDL_TAG="${SDL_TAG:-release-3.4.22}"
SDL_IMAGE_TAG="${SDL_IMAGE_TAG:-release-3.4.10}"
SDL_TTF_TAG="${SDL_TTF_TAG:-release-3.2.2}"

log() { printf '\n==> %s\n' "$*"; }
die() { printf 'error: %s\n' "$*" >&2; exit 1; }
SUDO=""; [ "$(id -u)" -eq 0 ] || SUDO="sudo"

timed() { # timed <label> <cmd...>
  local label="$1"; shift
  local t0=$SECONDS
  "$@"
  log "$label done in $((SECONDS - t0))s"
}

# Shallow-clone <repo-url> at <tag> into <dir> unless a checkout is already there.
clone_tag() {
  local url="$1" tag="$2" dir="$3"
  if [ -d "$dir/.git" ]; then
    git -C "$dir" describe --tags --exact-match 2>/dev/null | grep -qx "$tag" && return 0
    rm -rf "$dir"
  fi
  rm -rf "$dir"
  git clone --quiet -c advice.detachedHead=false --depth 1 --branch "$tag" "$url" "$dir"
}

# ---------------------------------------------------------------- deps ----

APT_PACKAGES=(
  cmake ninja-build build-essential pkg-config patchelf rsync git curl
  xvfb mesa-vulkan-drivers vulkan-tools libvulkan-dev glslang-tools imagemagick
  libogg-dev libvorbis-dev libopenal-dev libfreetype6-dev libraqm-dev
  libcurl4-openssl-dev libglm-dev libfmt-dev libphysfs-dev zlib1g-dev
  libpng-dev libjpeg-dev libharfbuzz-dev libgtest-dev libgmock-dev
  # SDL3 build dependencies (X11, Wayland, audio, input)
  libx11-dev libxext-dev libxcursor-dev libxi-dev libxrandr-dev libxfixes-dev
  libxss-dev libxtst-dev libxrender-dev libxinerama-dev libxkbcommon-dev
  libwayland-dev libdecor-0-dev libdrm-dev libgbm-dev libasound2-dev
  libpulse-dev libudev-dev libdbus-1-dev libsamplerate0-dev
  libgl-dev libegl-dev libgles-dev
)

cmd_deps() {
  local missing=()
  for p in "${APT_PACKAGES[@]}"; do
    dpkg -s "$p" >/dev/null 2>&1 || missing+=("$p")
  done
  if [ "${#missing[@]}" -gt 0 ]; then
    log "Installing ${#missing[@]} apt packages"
    $SUDO apt-get update -qq
    $SUDO apt-get install -y -qq "${missing[@]}"
  else
    log "apt packages already installed"
  fi

  mkdir -p "$STDEPS/src" "$STDEPS/build" "$PREFIX"
  build_sdl_lib sdl       https://github.com/libsdl-org/SDL.git       "$SDL_TAG"       libSDL3.so \
    -DSDL_TESTS=OFF -DSDL_EXAMPLES=OFF -DSDL_INSTALL_TESTS=OFF
  build_sdl_lib sdl_image https://github.com/libsdl-org/SDL_image.git "$SDL_IMAGE_TAG" libSDL3_image.so \
    -DSDLIMAGE_VENDORED=OFF -DSDLIMAGE_AVIF=OFF -DSDLIMAGE_JXL=OFF -DSDLIMAGE_TIF=OFF \
    -DSDLIMAGE_WEBP=OFF -DSDLIMAGE_SAMPLES=OFF -DSDLIMAGE_TESTS=OFF
  build_sdl_lib sdl_ttf   https://github.com/libsdl-org/SDL_ttf.git   "$SDL_TTF_TAG"   libSDL3_ttf.so \
    -DSDLTTF_VENDORED=OFF -DSDLTTF_HARFBUZZ=ON -DSDLTTF_PLUTOSVG=OFF -DSDLTTF_SAMPLES=OFF
  log "SDL3 stack ready in $PREFIX"
}

# build_sdl_lib <name> <url> <tag> <installed-lib> <extra cmake args...>
build_sdl_lib() {
  local name="$1" url="$2" tag="$3" lib="$4"; shift 4
  local stamp="$PREFIX/.stamp-$name-$tag"
  if [ -e "$stamp" ] && [ -e "$PREFIX/lib/$lib" ]; then
    log "$name $tag already installed"
    return 0
  fi
  log "Building $name $tag"
  clone_tag "$url" "$tag" "$STDEPS/src/$name"
  timed "$name" bash -c '
    set -e
    cmake -S "$1" -B "$2" -GNinja -DCMAKE_BUILD_TYPE=Release -DCMAKE_INSTALL_PREFIX="$3" \
      -DCMAKE_PREFIX_PATH="$3" "${@:5}" >/dev/null
    cmake --build "$2" -j"$4"
    cmake --install "$2" >/dev/null
  ' _ "$STDEPS/src/$name" "$STDEPS/build/$name" "$PREFIX" "$JOBS" "$@" 2>&1 | tail -3
  touch "$stamp"
}

need_prefix() {
  [ -e "$PREFIX/lib/libSDL3.so" ] && [ -e "$PREFIX/lib/libSDL3_image.so" ] && [ -e "$PREFIX/lib/libSDL3_ttf.so" ] \
    || die "SDL3 stack missing in $PREFIX; run: tools/local-build.sh deps"
}

# ----------------------------------------------------- native / tests ----

check_submodules() {
  local sub
  for sub in tinygettext sexp-cpp simplesquirrel SDL_ttf; do
    if [ ! -e "$ROOT/external/$sub/CMakeLists.txt" ] && [ ! -e "$ROOT/external/$sub/SDL_ttf.c" ]; then
      log "Initialising submodule external/$sub (shallow)"
      git -C "$ROOT" submodule update --init --depth 1 "external/$sub"
    fi
  done
}

configure_native() { # configure_native <dir> [extra cmake args]
  local dir="$1"; shift
  need_prefix
  check_submodules
  if [ ! -e "$dir/build.ninja" ]; then
    cmake -S "$ROOT" -B "$dir" -GNinja -DCMAKE_BUILD_TYPE="$BUILD_TYPE" \
      -DCMAKE_PREFIX_PATH="$PREFIX" "$@"
  fi
}

cmd_native() {
  configure_native "$NATIVE_DIR"
  timed "native build" ninja -C "$NATIVE_DIR" supertux2
  "$NATIVE_DIR/supertux2" --version
}

cmd_test_build() {
  configure_native "$TEST_DIR" -DBUILD_TESTING=ON
  # Full build (supertux2 plus every registered test target), then run ctest.
  timed "test build" ninja -C "$TEST_DIR"
  (cd "$TEST_DIR" && ctest --output-on-failure)
}

# --------------------------------------------------------------- smoke ----

find_lvp_icd() {
  local f
  for f in /usr/share/vulkan/icd.d/lvp_icd*.json /opt/lavapipe/lvp_icd.json; do
    [ -e "$f" ] && { echo "$f"; return 0; }
  done
  return 1
}

cmd_smoke() {
  [ -x "$NATIVE_DIR/supertux2" ] || die "build first: tools/local-build.sh native"
  command -v xvfb-run >/dev/null || die "xvfb-run missing; run: tools/local-build.sh deps"
  [ -e "$SMOKE_LEVEL" ] || die "smoke level not found: $SMOKE_LEVEL"
  local icd="${VK_ICD_FILENAMES:-$(find_lvp_icd)}"
  local user="$SMOKE_OUT/userdir" log_file="$SMOKE_OUT/smoke.log"
  rm -rf "$SMOKE_OUT"; mkdir -p "$user"
  log "Headless render smoke (Vulkan ICD: $icd)"
  # --verbose is needed: the "SDL_GPU driver" line is log_info, which is hidden
  # at the default warning level.
  set -o pipefail
  xvfb-run -a -s "-screen 0 1280x800x24" env \
      LD_LIBRARY_PATH="$PREFIX/lib${LD_LIBRARY_PATH:+:$LD_LIBRARY_PATH}" \
      VK_ICD_FILENAMES="$icd" SDL_VIDEODRIVER=x11 SDL_AUDIODRIVER=dummy ALSOFT_DRIVERS=null \
      SUPERTUX_AUTOTEST_FRAMES=3 \
      timeout 180 "$NATIVE_DIR/supertux2" --window --geometry 640x480 --disable-sound --disable-music \
      --verbose --userdir "$user" "$SMOKE_LEVEL" 2>&1 | tee "$log_file"
  grep -q "SDL_GPU driver: vulkan" "$log_file" || die "SDL_GPU did not select the vulkan driver"
  grep -q "\[autotest\] 3 frames drawn" "$log_file" || die "autotest did not draw 3 frames"
  local shot
  shot="$(find "$user" -type f -name 'screenshot*.png' -print -quit)"
  [ -n "$shot" ] || die "no screenshot was saved"
  python3 - "$shot" <<'PY'
import os, struct, sys
path = sys.argv[1]
with open(path, "rb") as f:
    header = f.read(24)
if header[:8] != b"\x89PNG\r\n\x1a\n" or header[12:16] != b"IHDR":
    raise SystemExit(f"invalid PNG screenshot: {path}")
w, h = struct.unpack(">II", header[16:24])
if (w, h) != (640, 480) or os.path.getsize(path) <= 1024:
    raise SystemExit(f"unexpected/empty screenshot: {w}x{h}, {path}")
print(f"Rendered screenshot verified: {w}x{h}, {os.path.getsize(path)} bytes")
PY
  cp "$shot" "$SMOKE_OUT/screenshot.png"
  log "smoke OK; screenshot: $SMOKE_OUT/screenshot.png"
}

# ---------------------------------------------------------------- wasm ----
# The sandbox/CI egress policy may block github.com/<repo>/archive/* tarballs
# (git clone and release-asset downloads work). vcpkg and emscripten ports both
# fetch archives, so the WebAssembly dependencies are built here from git clones.

EM_PORTS_DIR=""

emsdk_env() {
  # shellcheck disable=SC1091
  source "$EMSDK_DIR/emsdk_env.sh" >/dev/null 2>&1
  command -v emcc >/dev/null || die "emcc not on PATH after sourcing emsdk_env.sh"
}

ensure_emsdk() {
  if [ ! -d "$EMSDK_DIR/.git" ]; then
    log "Cloning emsdk into $EMSDK_DIR"
    git clone --depth 1 https://github.com/emscripten-core/emsdk.git "$EMSDK_DIR"
  fi
  if [ ! -x "$EMSDK_DIR/upstream/emscripten/emcc" ]; then
    timed "emsdk install" "$EMSDK_DIR/emsdk" install "$EMSDK_VERSION"
  fi
  "$EMSDK_DIR/emsdk" activate "$EMSDK_VERSION" >/dev/null
  emsdk_env
  emcc --version | head -1 | grep -q "$EMSDK_VERSION" || log "warning: emcc is not $EMSDK_VERSION (emsdk activate $EMSDK_VERSION to fix)"
  EM_PORTS_DIR="$EMSDK_DIR/upstream/emscripten/cache/ports"
}

# seed_port <port> <archive-url-used-by-emscripten> <top-dir> <git-url> <tag>
# Pre-populates emscripten's port cache from a git clone so that no github
# archive download is attempted. Layout matches tools/ports/__init__.py.
seed_port() {
  local port="$1" url="$2" top="$3" repo="$4" tag="$5"
  local dest="$EM_PORTS_DIR/$port"
  if [ -e "$dest/.emscripten_url" ] && [ "$(cat "$dest/.emscripten_url")" = "$url" ]; then
    return 0
  fi
  log "Seeding emscripten port $port from $repo @ $tag"
  local tmp="$WASM_DEPS/src/port-$port"
  clone_tag "$repo" "$tag" "$tmp"
  rm -rf "$dest.tmp" "$dest"
  mkdir -p "$dest.tmp"
  cp -a "$tmp" "$dest.tmp/$top"
  rm -rf "$dest.tmp/$top/.git"
  printf '%s\n' "$url" > "$dest.tmp/.emscripten_url"
  mv "$dest.tmp" "$dest"
}

# wasm_cmake_dep <name> <git-url> <tag> <installed-file> [cmake args...]
wasm_cmake_dep() {
  local name="$1" url="$2" tag="$3" probe="$4"; shift 4
  [ -e "$WASM_DEPS/prefix/$probe" ] && return 0
  log "Building wasm dependency $name $tag"
  clone_tag "$url" "$tag" "$WASM_DEPS/src/$name"
  timed "$name" bash -c '
    set -e
    emcmake cmake -S "$1" -B "$2" -GNinja -DCMAKE_BUILD_TYPE=Release -DCMAKE_INSTALL_PREFIX="$3" \
      -DCMAKE_PREFIX_PATH="$3" -DCMAKE_FIND_ROOT_PATH="$3" -DCMAKE_POLICY_VERSION_MINIMUM=3.5 -DBUILD_SHARED_LIBS=OFF \
      -DCMAKE_POSITION_INDEPENDENT_CODE=ON "${@:5}" >/dev/null
    cmake --build "$2" -j"$4"
    cmake --install "$2" >/dev/null
  ' _ "$WASM_DEPS/src/$name" "$WASM_DEPS/build/$name" "$WASM_DEPS/prefix" "$JOBS" "$@" 2>&1 | tail -3
}

cmd_wasm_deps() {
  ensure_emsdk
  mkdir -p "$WASM_DEPS/src" "$WASM_DEPS/build" "$WASM_DEPS/prefix"

  # Emscripten ports used via -sUSE_SDL=3 -sUSE_SDL_TTF=3 -sUSE_VORBIS=1 (versions
  # and URLs must match tools/ports/*.py of the pinned emsdk, hence the greps).
  local p="$EMSDK_DIR/upstream/emscripten/tools/ports"
  local sdl_tag ttf_tag ft_tag zlib_ver
  sdl_tag="$(sed -n "s/^VERSION = '\(.*\)'/release-\1/p" "$p/sdl3.py" | head -1)"
  ttf_tag="$(sed -n "s/^TAG = '\(.*\)'/\1/p" "$p/sdl3_ttf.py" | head -1)"
  ft_tag="$(sed -n "s/^TAG = '\(.*\)'/\1/p" "$p/freetype.py" | head -1)"
  zlib_ver="$(sed -n "s/^VERSION = '\(.*\)'/\1/p" "$p/zlib.py" | head -1)"
  seed_port sdl3      "https://github.com/libsdl-org/SDL/archive/$sdl_tag.zip"         "SDL-$sdl_tag"        https://github.com/libsdl-org/SDL.git     "$sdl_tag"
  seed_port sdl3_ttf  "https://github.com/libsdl-org/SDL_ttf/archive/$ttf_tag.zip"     "SDL_ttf-$ttf_tag"    https://github.com/libsdl-org/SDL_ttf.git "$ttf_tag"
  seed_port freetype  "https://github.com/freetype/freetype/archive/$ft_tag.zip"       "freetype-$ft_tag"    https://github.com/freetype/freetype.git  "$ft_tag"
  seed_port zlib      "https://github.com/madler/zlib/archive/refs/tags/v$zlib_ver.tar.gz" "zlib-$zlib_ver" https://github.com/madler/zlib.git      "v$zlib_ver"

  # Libraries the game links through find_package (vcpkg's role in CI).
  wasm_cmake_dep zlib    https://github.com/madler/zlib.git        "v$zlib_ver"    lib/libz.a \
    -DZLIB_BUILD_EXAMPLES=OFF -DZLIB_BUILD_TESTING=OFF -DZLIB_BUILD_SHARED=OFF
  wasm_cmake_dep libpng  https://github.com/pnggroup/libpng.git    v1.6.58         lib/libpng16.a \
    -DPNG_SHARED=OFF -DPNG_TESTS=OFF -DPNG_TOOLS=OFF -DPNG_EXECUTABLES=OFF -DPNG_FRAMEWORK=OFF -DPNG_HARDWARE_OPTIMIZATIONS=OFF
  wasm_cmake_dep freetype https://github.com/freetype/freetype.git "$ft_tag"       lib/libfreetype.a \
    -DFT_DISABLE_BROTLI=ON -DFT_DISABLE_BZIP2=ON -DFT_DISABLE_HARFBUZZ=ON -DFT_DISABLE_PNG=ON
  wasm_cmake_dep fmt     https://github.com/fmtlib/fmt.git         12.2.1          lib/libfmt.a \
    -DFMT_TEST=OFF -DFMT_DOC=OFF
  wasm_cmake_dep glm     https://github.com/g-truc/glm.git         1.0.3           include/glm/glm.hpp \
    -DGLM_BUILD_TESTS=OFF -DGLM_BUILD_LIBRARY=OFF -DGLM_ENABLE_CXX_17=ON
  wasm_cmake_dep physfs  https://github.com/icculus/physfs.git     release-3.2.0   lib/libphysfs.a \
    -DPHYSFS_BUILD_SHARED=OFF -DPHYSFS_BUILD_STATIC=ON -DPHYSFS_BUILD_TEST=OFF -DPHYSFS_BUILD_DOCS=OFF
  log "wasm dependencies ready in $WASM_DEPS/prefix"
}

cmd_wasm() {
  cmd_wasm_deps
  emsdk_env
  [ -e "$ROOT/external/XDL_wgpu/CMakeLists.txt" ] || git -C "$ROOT" submodule update --init --depth 1 external/XDL_wgpu
  [ -e "$ROOT/external/XDL_wgpu/external/SDL/CMakeLists.txt" ] && [ -e "$ROOT/external/XDL_wgpu/external/SDL_image/CMakeLists.txt" ] \
    || git -C "$ROOT/external/XDL_wgpu" submodule update --init --depth 1 external/SDL external/SDL_image
  if [ ! -e "$WASM_DIR/build.ninja" ]; then
    emcmake cmake -S "$ROOT" -B "$WASM_DIR" -GNinja -DCMAKE_BUILD_TYPE="$BUILD_TYPE" -DWARNINGS=ON \
      -DCMAKE_POLICY_VERSION_MINIMUM=3.5 -DCMAKE_PREFIX_PATH="$WASM_DEPS/prefix" \
      -DCMAKE_FIND_ROOT_PATH="$WASM_DEPS/prefix"
  fi
  # The preload-file step reads build.wasm/data, so keep it in sync like wasm.yml does.
  mkdir -p "$WASM_DIR/data"
  # The data directory is packaged into supertux2.data at link time and ninja does
  # not track it, so force a relink when any data file changed or was deleted.
  if [ -n "$(rsync -a --delete --out-format=%n "$ROOT/data/" "$WASM_DIR/data/" | grep -v '/$' | head -1)" ]; then
    rm -f "$WASM_DIR/supertux2.html"
  fi
  timed "wasm build" cmake --build "$WASM_DIR" -j"$JOBS"
}

cmd_wasm_smoke() {
  [ -e "$WASM_DIR/supertux2.wasm" ] || die "build first: tools/local-build.sh wasm"
  local b="$WASM_DIR"
  # Same staging as the "Test SuperTux startup..." step of wasm.yml.
  cp "$ROOT/web/supertux-shell.html" "$b/supertux2.html"
  mkdir -p "$b/shots" "$b/brand"
  cp "$ROOT"/website/public/shots/{night-chill,crystal-mine,journey-begins,ancient-ruin}.webp "$b/shots/"
  cp "$ROOT/website/public/brand/supertux-logo.png" "$b/brand/"
  rm -f "$b"/supertux2.data.part??
  split -b 50M -a 2 "$b/supertux2.data" "$b/supertux2.data.part"
  find "$b" -maxdepth 1 -type f -name 'supertux2.data.part??' | wc -l > "$b/supertux2.data.parts"

  # run-wasm-smoke.mjs loads playwright-core from <build>/node; reuse a preinstalled
  # copy instead of npm-installing and never download browsers.
  local pwcore="${PLAYWRIGHT_CORE_DIR:-}"
  if [ -z "$pwcore" ]; then
    for c in /opt/node-tools/node_modules/playwright-core /usr/local/lib/node_modules_global/playwright/node_modules/playwright-core; do
      [ -d "$c" ] && { pwcore="$c"; break; }
    done
  fi
  if [ -n "$pwcore" ]; then
    mkdir -p "$b/node/node_modules"
    ln -sfn "$pwcore" "$b/node/node_modules/playwright-core"
  elif [ ! -d "$b/node/node_modules/playwright-core" ]; then
    mkdir -p "$b/node"
    npm install --prefix "$b/node" playwright-core@1.63.0 --no-audit --no-fund
  fi
  : "${PLAYWRIGHT_BROWSERS_PATH:=/opt/pw-browsers}"
  export PLAYWRIGHT_BROWSERS_PATH
  timed "wasm smoke" node "$ROOT/web/run-wasm-smoke.mjs" "$b"
}

# ---------------------------------------------------------------- main ----

usage() { sed -n '2,15p' "${BASH_SOURCE[0]}" | sed 's/^# \{0,1\}//'; }

[ $# -ge 1 ] || { usage; exit 1; }
for step in "$@"; do
  case "$step" in
    deps)        cmd_deps ;;
    native)      cmd_native ;;
    test-build)  cmd_test_build ;;
    smoke)       cmd_smoke ;;
    wasm-deps)   cmd_wasm_deps ;;
    wasm)        cmd_wasm ;;
    wasm-smoke)  cmd_wasm_smoke ;;
    all)         cmd_deps; cmd_native; cmd_smoke; cmd_wasm; cmd_wasm_smoke ;;
    -h|--help|help) usage ;;
    *) usage; die "unknown subcommand: $step" ;;
  esac
done
