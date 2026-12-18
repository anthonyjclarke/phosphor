#!/usr/bin/env bash
# Builds the browser simulator: the firmware's own sources, compiled to WebAssembly with Emscripten, plus the
# stand-ins for the board in sim/shim and sim/src. The result is a folder of static files, sim/build/site.
#
#   sim/build.sh           build what changed
#   sim/build.sh clean     throw the build away first
#
# Needs: Emscripten (emcc on the PATH, or the emsdk in ~/emsdk), python3 with Pillow (for the asset pack, as
# build.sh), and the U8g2 library in the version build.sh pins. U8g2 is taken from U8G2_DIR, from a PlatformIO build
# of this project (.pio/libdeps) or from the Arduino libraries folder, where build.sh installs it.
set -euo pipefail
cd "$(cd "$(dirname "$0")" && pwd)/.."

U8G2_VERSION="2.36.18"  # as build.sh
OUT="sim/build"
OBJ="$OUT/obj"
SITE="$OUT/site"

[[ "${1:-}" == "clean" ]] && rm -rf "$OUT"

if ! command -v emcc >/dev/null && [[ -f "$HOME/emsdk/emsdk_env.sh" ]]; then
  # shellcheck disable=SC1091
  EMSDK_QUIET=1 source "$HOME/emsdk/emsdk_env.sh"
fi
command -v emcc >/dev/null || { echo "emcc not found: install the Emscripten SDK (https://emscripten.org/docs/getting_started/downloads.html)"; exit 1; }

U8G2=""
for dir in "${U8G2_DIR:-}" .pio/libdeps/phosphor/U8g2 "$HOME/Documents/Arduino/libraries/U8g2" "$HOME/Arduino/libraries/U8g2"; do
  if [[ -n "$dir" && -f "$dir/library.properties" ]] && grep -q "^version=${U8G2_VERSION}$" "$dir/library.properties"; then
    U8G2="$dir/src"
    break
  fi
done
[[ -n "$U8G2" ]] || { echo "U8g2 ${U8G2_VERSION} not found: run 'pio pkg install' or 'arduino-cli lib install U8g2@${U8G2_VERSION}', or set U8G2_DIR"; exit 1; }

VERSION="${PHOSPHOR_VERSION:-$(git describe --tags --always 2>/dev/null || echo dev)}-sim"
mkdir -p "$OBJ" "$SITE"

GADGET="firmware/src/boards/touch349"
# The firmware, unchanged. Left out are only the files that are nothing but hardware or network server; sim/src has
# their browser versions: net, Audio, UpdateCheck, Improv, hw/*, gadget/Radio, and the panel driver in ExternLib.
FIRMWARE=(firmware/firmware.ino firmware/src/core/Assets.cpp "$GADGET"/*.cpp)
for f in "$GADGET"/gadget/*.cpp; do
  [[ "$f" == */Radio.cpp ]] || FIRMWARE+=("$f")
done
SIM=(sim/src/*.cpp)
LIBS=(libraries/QRCode/src/ricmoo_qrcode.c "$U8G2"/U8g2lib.cpp "$U8G2"/clib/*.c)

INCLUDES=(-Isim/shim -I"$U8G2" -I"$U8G2/clib" -Ilibraries/QRCode/src)
DEFINES=(-DBOARD_TOUCH349 -DARDUINO=10819 -DU8X8_NO_HW_SPI -DU8X8_NO_HW_I2C)
OPT=(-O2)
CXX=(-std=gnu++20 -Wno-c++11-narrowing -Wno-deprecated-volatile -Wno-deprecated-enum-enum-conversion)

# One object per source, rebuilt when the source or any header of ours is newer, or the version changed.
NEWEST_HEADER="$(find firmware/src sim/shim sim/build.sh -name '*.h' -o -name 'build.sh' | xargs ls -t | sed -n 1p)"
[[ -f "$OUT/version" && "$(cat "$OUT/version")" == "$VERSION" ]] || echo "$VERSION" > "$OUT/version"

compile() {
  local src="$1" obj="$2"
  shift 2
  if [[ ! -f "$obj" || "$src" -nt "$obj" ]] || { [[ "$src" != "$U8G2"/* ]] && [[ "$NEWEST_HEADER" -nt "$obj" || "$OUT/version" -nt "$obj" ]]; }; then
    echo "  $src"
    emcc "${OPT[@]}" "${DEFINES[@]}" "${INCLUDES[@]}" "$@" -c "$src" -o "$obj"
  fi
}

objname() { echo "$OBJ/$(echo "$1" | sed 's#[/ ]#_#g').o"; }

echo "Compiling ($VERSION) ..."
OBJECTS=()
PIDS=()
JOBS="$(sysctl -n hw.ncpu 2>/dev/null || nproc 2>/dev/null || echo 4)"
wait_all() {
  for pid in "${PIDS[@]:-}"; do
    [[ -n "$pid" ]] && { wait "$pid" || exit 1; }
  done
  PIDS=()
}
for src in "${FIRMWARE[@]}" "${SIM[@]}" "${LIBS[@]}"; do
  obj="$(objname "$src")"
  OBJECTS+=("$obj")
  case "$src" in
    *.ino) compile "$src" "$obj" -x c++ -include Arduino.h "${CXX[@]}" "-DFW_VERSION=\"$VERSION\"" & ;;
    *.cpp) compile "$src" "$obj" "${CXX[@]}" "-DFW_VERSION=\"$VERSION\"" & ;;
    *) compile "$src" "$obj" & ;;
  esac
  PIDS+=($!)
  [[ ${#PIDS[@]} -ge $JOBS ]] && wait_all
done
wait_all

# The asset pack, as build.sh makes it for the board; again only when a picture or the version changed.
if [[ ! -f "$OUT/assets.bin" || "$OUT/version" -nt "$OUT/assets.bin" || -n "$(find assets tools/pack_assets.py -newer "$OUT/assets.bin" | sed -n 1p)" ]]; then
  python3 tools/pack_assets.py assets "$OUT/assets.bin" "$VERSION"
fi

# Linking takes most of a minute, so only when an object or the asset pack is newer than the program.
RELINK=""
[[ -f "$SITE/phosphor.wasm" && "$OUT/assets.bin" -ot "$SITE/phosphor.wasm" ]] || RELINK=1
for obj in "${OBJECTS[@]}"; do
  [[ -n "$RELINK" || "$obj" -nt "$SITE/phosphor.wasm" ]] && { RELINK=1; break; }
done
if [[ -n "$RELINK" ]]; then
  echo "Linking ..."
  em++ "${OPT[@]}" "${OBJECTS[@]}" -o "$SITE/phosphor.js" \
    -sASYNCIFY -sASYNCIFY_STACK_SIZE=262144 -sSTACK_SIZE=1048576 \
    -sINITIAL_MEMORY=67108864 -sALLOW_MEMORY_GROWTH \
    -sENVIRONMENT=web -sEXIT_RUNTIME=0 \
    "-sDEFAULT_LIBRARY_FUNCS_TO_INCLUDE=\$stringToNewUTF8" \
    --embed-file "$OUT/assets.bin@/assets.bin"
fi

cp sim/web/* "$SITE/"
echo "Built: $SITE (run sim/run.sh, or serve that folder with any web server)"
