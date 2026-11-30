#!/bin/sh
# Builds the export runtimes: the engine compiled for each platform against a static raylib,
# so exported games need nothing installed. The editor's Export dialog looks for them in
# runtimes/ next to its own executable (build/runtimes/ for a normal build).
#
#   tools/build-runtimes.sh [macos] [windows] [linux] [all]     (default: all)
#
# macos   needs Xcode command line tools (builds a universal arm64 + x86_64 binary).
# windows and linux build inside a container (podman or docker) from tools/runtimes/Containerfile.
set -eu

ROOT="$(cd "$(dirname "$0")/.." && pwd)"
BUILD="$ROOT/build"
OUT="${RUNTIMES_OUT:-$BUILD/runtimes}"
RAYLIB_SRC="$BUILD/raylib-src"
RAYLIB_TAG=6.0

targets="$*"
[ -z "$targets" ] || [ "$targets" = all ] && targets="macos windows linux"

if [ ! -d "$RAYLIB_SRC" ]; then
    echo "== Fetching raylib $RAYLIB_TAG"
    git clone -q --depth 1 --branch "$RAYLIB_TAG" https://github.com/raysan5/raylib.git "$RAYLIB_SRC"
fi

# Configure + build one runtime. Runs on the host (macOS) or inside the container.
#   $1 = name, $2 = build dir relative to the source root, $3 = raylib source dir, rest = cmake args
BUILD_ONE='name="$1"; dir="$2"; rl="$3"; shift 3; mkdir -p "$dir";
  { cmake -S . -B "$dir" -DCMAKE_BUILD_TYPE=Release -DLANTERNLOOM_RUNTIME_ONLY=ON -DFETCHCONTENT_SOURCE_DIR_RAYLIB="$rl" "$@" &&
    cmake --build "$dir" --target lanternloom -j 6; } > "$dir.log" 2>&1'

for t in $targets; do
    case "$t" in
    macos)
        [ "$(uname)" = Darwin ] || { echo "-- skipping macos (needs a Mac)"; continue; }
        echo "== macos (universal arm64 + x86_64)"
        cd "$ROOT"
        sh -c "$BUILD_ONE" sh macos build/rt-macos "$RAYLIB_SRC" \
            -DCMAKE_OSX_ARCHITECTURES="arm64;x86_64" -DCMAKE_OSX_DEPLOYMENT_TARGET=11.0 \
          || { echo "!! macos failed, see build/rt-macos.log"; tail -20 build/rt-macos.log; exit 1; }
        mkdir -p "$OUT/macos"
        cp build/rt-macos/lanternloom "$OUT/macos/lanternloom"
        ;;
    windows|linux)
        CT="$(command -v podman || command -v docker || true)"
        [ -n "$CT" ] || { echo "!! $t needs podman or docker"; exit 1; }
        # tagged by the Containerfile's hash, so editing it rebuilds the image
        IMAGE="lanternloom-runtimes:$(cksum < "$ROOT/tools/runtimes/Containerfile" | cut -d' ' -f1)"
        if [ -z "$("$CT" images -q "$IMAGE" 2> /dev/null)" ]; then
            echo "== Building the $IMAGE container (first time only, takes a few minutes)"
            "$CT" build -t "$IMAGE" -f "$ROOT/tools/runtimes/Containerfile" "$ROOT/tools/runtimes"
        fi
        if [ "$t" = windows ]; then plats="windows-x64"; else plats="linux-x64 linux-arm64"; fi
        for p in $plats; do
            echo "== $p"
            "$CT" run --rm -v "$ROOT:/src" -w /src "$IMAGE" sh -c "$BUILD_ONE" sh "$p" "build/rt-$p" \
                /src/build/raylib-src -DCMAKE_TOOLCHAIN_FILE="/src/tools/runtimes/$p.cmake" \
              || { echo "!! $p failed, see build/rt-$p.log"; grep -m5 -A5 -i "error" "$BUILD/rt-$p.log"; exit 1; }
            mkdir -p "$OUT/$p"
            if [ "$p" = windows-x64 ]; then cp "$BUILD/rt-$p/lanternloom.exe" "$OUT/$p/"
            else cp "$BUILD/rt-$p/lanternloom" "$OUT/$p/"; fi
        done
        ;;
    *) echo "unknown target '$t' (use macos, windows, linux or all)"; exit 1 ;;
    esac
done
echo "Runtimes in $OUT:"
ls -R "$OUT"
