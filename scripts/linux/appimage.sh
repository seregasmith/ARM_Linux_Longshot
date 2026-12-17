#!/bin/bash
# Package the self-contained setup AppImage after build_docker.sh setup has built its parts.
set -euo pipefail
cd "$(dirname "$0")/../.."
ROOT=$PWD
B=$ROOT/build-linux
DEPS=${DEPS:-$B/deps}
TOOLS=${LONGSHOT_APPIMAGE_TOOLS:?set LONGSHOT_APPIMAGE_TOOLS to the setup tools directory}
BUILDER=${LONGSHOT_SETUP_BUILDER:?set LONGSHOT_SETUP_BUILDER to the native longshot-builder}
TARGET=${LONGSHOT_RUST_TARGET:?set LONGSHOT_RUST_TARGET to the prebuilt game Rust library directory}
ARCH=$(uname -m)
VERSION=${LONGSHOT_VERSION:-$(git describe --tags --long --always --match "v[0-9]*" 2>/dev/null || echo dev)}
mkdir -p "$B"
APPDIR=$(mktemp -d "$B/setup-appdir.XXXXXX")
trap 'rm -rf "$APPDIR"' EXIT
T=$APPDIR/usr/share/longshot
mkdir -p "$T" "$APPDIR/usr/bin"
cp -a "$TOOLS/usr/." "$APPDIR/usr/"
cp -a "$DEPS/python" "$APPDIR/usr/python"
install -m 755 "$BUILDER" "$APPDIR/usr/bin/longshot-builder"

# The Rust builder consumes the source tree and the target's prebuilt Rust library.
# Setup passes this tree by path. The builder checks its module ABI in a64.h
# and copies both display font notices when it installs the game.
git ls-files -z -- Cargo.toml Cargo.lock host game gpu third_party longshot-rs assets LICENSE tools.lock builder/crates/gen-shaders \
    builder/rt/a64.h builder/rt/a64_config.h \
    builder/crates/ui/fonts/LongshotDisplay-{OFL.txt,SOURCE.md} |
    tar --null -T - -cf - | tar -xf - -C "$T"
while IFS= read -r line; do
    case "$line" in
        'out  '*)
            shader=${line#'out  '}
            install -D -m 644 "$shader" "$T/$shader"
            ;;
    esac
done < gen/shaders/STAMP
install -D -m 644 gen/shaders/STAMP "$T/gen/shaders/STAMP"
mkdir -p "$T/longshot-rs/prebuilt"
cp -a "$TARGET" "$T/longshot-rs/prebuilt/"
mkdir -p "$T/builder/linux/setup_ui"
cp builder/linux/setup_ui/build_game.py "$T/builder/linux/setup_ui/"
cp builder/linux/longshot builder/linux/longshot-launch "$T/builder/linux/"
printf '%s\n' "$VERSION" > "$T/VERSION"

install -m 755 builder/linux/AppRun "$APPDIR/AppRun"
cat > "$APPDIR/longshot-setup.desktop" <<'DESKTOP'
[Desktop Entry]
Type=Application
Name=Longshot Setup
Exec=AppRun
Icon=longshot
Categories=Game;
Terminal=false
DESKTOP
cp assets/longshot.png "$APPDIR/longshot.png"
OUT=$B/Longshot-$VERSION-$ARCH.AppImage
ARCH=$ARCH APPIMAGE_EXTRACT_AND_RUN=1 "$DEPS/appimagetool" --runtime-file "$DEPS/runtime-$ARCH" --comp zstd "$APPDIR" "$OUT"
echo "$OUT: $(du -h "$OUT" | cut -f1)"
