#!/bin/sh
# Builds and packages Lanternloom releases: the editor + engine for each desktop platform,
# with every export runtime, the sample game and the docs.
#
#   tools/dist.sh build   [macos] [windows-x64] [linux-x64] [linux-arm64] [all]
#       Editor + engine (static raylib) into build/dist-bin/<platform>/.
#       macos builds on a Mac (universal arm64 + x86_64); the others in the
#       tools/runtimes container (podman or docker), like tools/build-runtimes.sh.
#
#   tools/dist.sh package <version> [platforms...|all]
#       Assembles dist/Lanternloom-<version>-<platform>.zip (.tar.gz for Linux) from
#       build/dist-bin/ and build/runtimes/ (all four runtimes must be built; set
#       ALLOW_MISSING_RUNTIMES=1 to package without some), plus dist/SHA256SUMS.
#       The macOS package is an ad-hoc signed Lanternloom.app and must be made on a Mac.
#
# Typical local release:  tools/build-runtimes.sh all && tools/dist.sh build all && tools/dist.sh package 0.1.0 all
set -eu

ROOT="$(cd "$(dirname "$0")/.." && pwd)"
BUILD="$ROOT/build"
BIN="$BUILD/dist-bin"
RUNTIMES="${RUNTIMES_OUT:-$BUILD/runtimes}"
DIST="$ROOT/dist"
RAYLIB_SRC="$BUILD/raylib-src"
RAYLIB_TAG=6.0
ALL="macos windows-x64 linux-x64 linux-arm64"

expand() {
    out=""
    for t in "$@"; do
        case "$t" in
        all) out="$out $ALL" ;;
        windows) out="$out windows-x64" ;;
        linux) out="$out linux-x64 linux-arm64" ;;
        macos|windows-x64|linux-x64|linux-arm64) out="$out $t" ;;
        *) echo "unknown platform '$t' (use: $ALL, windows, linux or all)" >&2; exit 1 ;;
        esac
    done
    [ -n "$out" ] || out="$ALL"
    echo $out
}

exe() { case "$1" in windows-*) echo "$2.exe" ;; *) echo "$2" ;; esac; }

# ---------------------------------------------------------------- build

build() {
    plats="$(expand "$@")"
    if [ ! -d "$RAYLIB_SRC" ]; then
        echo "== Fetching raylib $RAYLIB_TAG"
        git clone -q --depth 1 --branch "$RAYLIB_TAG" https://github.com/raysan5/raylib.git "$RAYLIB_SRC"
    fi
    # $1 = build dir relative to the source root, $2 = raylib source dir, rest = cmake args
    BUILD_ONE='dir="$1"; rl="$2"; shift 2; mkdir -p "$dir";
      { cmake -S . -B "$dir" -DCMAKE_BUILD_TYPE=Release -DLANTERNLOOM_DIST=ON -DFETCHCONTENT_SOURCE_DIR_RAYLIB="$rl" "$@" &&
        cmake --build "$dir" --target lanternloom-editor -j 6; } > "$dir.log" 2>&1'

    for p in $plats; do
        echo "== editor: $p"
        if [ "$p" = macos ]; then
            [ "$(uname)" = Darwin ] || { echo "!! macos needs a Mac"; exit 1; }
            (cd "$ROOT" && sh -c "$BUILD_ONE" sh build/dist-macos "$RAYLIB_SRC" \
                -DCMAKE_OSX_ARCHITECTURES="arm64;x86_64" -DCMAKE_OSX_DEPLOYMENT_TARGET=11.0) \
              || { echo "!! failed, see build/dist-macos.log"; tail -30 "$BUILD/dist-macos.log"; exit 1; }
        else
            CT="$(command -v podman || command -v docker || true)"
            [ -n "$CT" ] || { echo "!! $p needs podman or docker"; exit 1; }
            IMAGE="lanternloom-runtimes:$(cksum < "$ROOT/tools/runtimes/Containerfile" | cut -d' ' -f1)"
            if [ -z "$("$CT" images -q "$IMAGE" 2> /dev/null)" ]; then
                echo "== Building the $IMAGE container (first time only, takes a few minutes)"
                "$CT" build -t "$IMAGE" -f "$ROOT/tools/runtimes/Containerfile" "$ROOT/tools/runtimes"
            fi
            "$CT" run --rm -v "$ROOT:/src" -w /src "$IMAGE" sh -c "$BUILD_ONE" sh "build/dist-$p" \
                /src/build/raylib-src -DCMAKE_TOOLCHAIN_FILE="/src/tools/runtimes/$p.cmake" \
              || { echo "!! failed, see build/dist-$p.log"; grep -m5 -A5 -i "error" "$BUILD/dist-$p.log"; exit 1; }
        fi
        rm -rf "$BIN/$p"
        mkdir -p "$BIN/$p"
        for t in lanternloom-editor lanternloom; do cp "$BUILD/dist-$p/$(exe "$p" "$t")" "$BIN/$p/"; done
    done
    echo "Built:"
    ls -R "$BIN"
}

# ---------------------------------------------------------------- package

copy_common() {   # $1 = folder that gets sample/ and runtimes/
    mkdir -p "$1/sample" "$1/runtimes"
    for d in data maps tilesets sprites audio; do cp -R "$ROOT/assets/$d" "$1/sample/"; done
    for r in macos windows-x64 linux-x64 linux-arm64; do
        if [ -d "$RUNTIMES/$r" ]; then cp -R "$RUNTIMES/$r" "$1/runtimes/"
        elif [ "${ALLOW_MISSING_RUNTIMES:-0}" = 1 ]; then echo "   (no $r runtime: that export target will be greyed out)"
        else echo "!! missing runtime $RUNTIMES/$r (run tools/build-runtimes.sh, or set ALLOW_MISSING_RUNTIMES=1)"; exit 1
        fi
    done
    # exported games must stay runnable (CI artifacts lose the executable bit)
    find "$1/runtimes" -type f -name lanternloom -exec chmod 755 {} +
}

copy_docs() {   # $1 = top folder of the package
    mkdir -p "$1/docs"
    cp "$ROOT/README.md" "$1/"
    cp "$ROOT/docs/AGENT_GUIDE.md" "$1/docs/"
    [ -f "$ROOT/LICENSE" ] && cp "$ROOT/LICENSE" "$1/" || true
}

package() {
    version="$1"; shift
    plats="$(expand "$@")"
    mkdir -p "$DIST"
    for p in $plats; do
        [ -d "$BIN/$p" ] || { echo "!! $BIN/$p missing: run tools/dist.sh build $p first"; exit 1; }
        name="Lanternloom-$version-$p"
        stage="$BUILD/stage/$p"
        top="$stage/Lanternloom"
        rm -rf "$stage"
        mkdir -p "$top"
        echo "== package: $name"
        case "$p" in
        macos)
            [ "$(uname)" = Darwin ] || { echo "!! the macOS package needs a Mac (codesign, ditto)"; exit 1; }
            app="$top/Lanternloom.app"
            mkdir -p "$app/Contents/MacOS" "$app/Contents/Resources"
            cp "$BIN/macos/lanternloom-editor" "$BIN/macos/lanternloom" "$app/Contents/MacOS/"
            chmod 755 "$app/Contents/MacOS/"*
            copy_common "$app/Contents/Resources"
            cat > "$app/Contents/Info.plist" <<EOF
<?xml version="1.0" encoding="UTF-8"?>
<!DOCTYPE plist PUBLIC "-//Apple//DTD PLIST 1.0//EN" "http://www.apple.com/DTDs/PropertyList-1.0.dtd">
<plist version="1.0">
<dict>
  <key>CFBundleName</key><string>Lanternloom</string>
  <key>CFBundleDisplayName</key><string>Lanternloom</string>
  <key>CFBundleIdentifier</key><string>com.lanternloom.editor</string>
  <key>CFBundleExecutable</key><string>lanternloom-editor</string>
  <key>CFBundlePackageType</key><string>APPL</string>
  <key>CFBundleShortVersionString</key><string>$version</string>
  <key>CFBundleVersion</key><string>$version</string>
  <key>LSMinimumSystemVersion</key><string>11.0</string>
  <key>LSApplicationCategoryType</key><string>public.app-category.developer-tools</string>
  <key>NSHighResolutionCapable</key><true/>
</dict>
</plist>
EOF
            codesign --force --deep --sign - "$app"
            copy_docs "$top"
            (cd "$stage" && ditto -c -k --sequesterRsrc --keepParent Lanternloom "$DIST/$name.zip")
            ;;
        windows-*)
            cp "$BIN/$p/lanternloom-editor.exe" "$BIN/$p/lanternloom.exe" "$top/"
            copy_common "$top"
            copy_docs "$top"
            rm -f "$DIST/$name.zip"
            (cd "$stage" && zip -qr -X "$DIST/$name.zip" Lanternloom)
            ;;
        linux-*)
            cp "$BIN/$p/lanternloom-editor" "$BIN/$p/lanternloom" "$top/"
            chmod 755 "$top/lanternloom-editor" "$top/lanternloom"
            copy_common "$top"
            copy_docs "$top"
            (cd "$stage" && COPYFILE_DISABLE=1 tar -czf "$DIST/$name.tar.gz" Lanternloom)
            ;;
        esac
    done
    (cd "$DIST" && { command -v sha256sum > /dev/null && sha256sum Lanternloom-* || shasum -a 256 Lanternloom-*; } > SHA256SUMS)
    echo "Packages in $DIST:"
    ls -l "$DIST"
}

cmd="${1:-}"
[ $# -gt 0 ] && shift
case "$cmd" in
build) build "$@" ;;
package) [ $# -ge 1 ] || { echo "usage: tools/dist.sh package <version> [platforms]"; exit 1; }; package "$@" ;;
*) sed -n '2,17p' "$0" | sed 's/^# \{0,1\}//'; exit 1 ;;
esac
