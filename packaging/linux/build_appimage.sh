#!/usr/bin/env bash
# Construye un AppImage portable de MetaMusic Editor (Linux x86_64).
#
# Requisitos (probado en Ubuntu 24.04; Qt >= 6.4):
#   sudo apt install build-essential cmake ninja-build qt6-base-dev qt6-base-dev-tools \
#        libmecab-dev mecab libutfcpp-dev patchelf zlib1g-dev file curl
#   - El diccionario debe estar compilado en data/ipadic (scripts/build_ipadic.sh).
#   - Acceso a GitHub para descargar TagLib 2.x, linuxdeploy y linuxdeploy-plugin-qt.
#
# Uso:  bash packaging/linux/build_appimage.sh
# Resultado: dist/MetaMusicEditor-<version>-x86_64.AppImage
set -euo pipefail

ROOT="$(cd "$(dirname "$0")/../.." && pwd)"
cd "$ROOT"

VERSION="$(sed -n 's/^project(MetaMusicEditor VERSION \([0-9.]*\).*/\1/p' CMakeLists.txt | head -1)"
BUILD="$ROOT/build-appimage"
APPDIR="$BUILD/AppDir"
PREFIX="$BUILD/taglib-prefix"
TOOLS="$BUILD/tools"
TAGLIB_VERSION="2.3.2"
mkdir -p "$BUILD" "$TOOLS" "$ROOT/dist"

if [ ! -f data/ipadic/sys.dic ]; then
    echo "Falta el diccionario data/ipadic/sys.dic. Ejecuta antes: bash scripts/build_ipadic.sh"
    exit 1
fi
for t in cmake ninja g++ qmake6 patchelf curl; do
    command -v "$t" >/dev/null || { echo "Falta '$t'. Instala los requisitos (ver cabecera del script)."; exit 1; }
done
export QMAKE="$(command -v qmake6)"

# 1. TagLib 2.x en un prefijo local (Ubuntu 24.04 solo empaqueta 1.13/1.14).
if [ ! -f "$PREFIX/lib/libtag.so.2" ]; then
    echo "== Compilando TagLib $TAGLIB_VERSION en $PREFIX"
    rm -rf "$BUILD/taglib-src" "$BUILD/taglib-build"
    mkdir -p "$BUILD/taglib-src"
    curl -sL "https://github.com/taglib/taglib/archive/refs/tags/v${TAGLIB_VERSION}.tar.gz" \
        | tar xz -C "$BUILD/taglib-src" --strip-components=1
    cmake -S "$BUILD/taglib-src" -B "$BUILD/taglib-build" -G Ninja \
        -DCMAKE_BUILD_TYPE=Release -DCMAKE_INSTALL_PREFIX="$PREFIX" \
        -DCMAKE_INSTALL_LIBDIR=lib \
        -DBUILD_SHARED_LIBS=ON -DBUILD_TESTING=OFF -DBUILD_BINDINGS=OFF -DBUILD_EXAMPLES=OFF
    cmake --build "$BUILD/taglib-build"
    cmake --install "$BUILD/taglib-build"
fi

# 2. Aplicacion (el install de CMake en Linux incluye binario, diccionario,
#    .desktop, metainfo e icono bajo /usr).
echo "== Compilando la aplicación"
rm -rf "$BUILD/app-build" "$APPDIR"
cmake -S . -B "$BUILD/app-build" -G Ninja -DCMAKE_BUILD_TYPE=Release \
    -DCMAKE_PREFIX_PATH="$PREFIX" -DBUILD_TESTING=OFF
cmake --build "$BUILD/app-build"
DESTDIR="$APPDIR" cmake --install "$BUILD/app-build" --prefix /usr

# 2b. FFmpeg incluido en usr/bin (el conversor de formato lo necesita).
#   Se puede indicar otro binario con FFMPEG_BIN=/ruta/ffmpeg (p. ej. uno estatico).
FFMPEG_BIN="${FFMPEG_BIN:-$(command -v ffmpeg || true)}"
if [ -z "$FFMPEG_BIN" ] || [ ! -x "$FFMPEG_BIN" ]; then
    echo "Falta ffmpeg (instala ffmpeg o define FFMPEG_BIN=/ruta/ffmpeg)."
    exit 1
fi
install -D -m 755 "$FFMPEG_BIN" "$APPDIR/usr/bin/ffmpeg"

# 3. linuxdeploy + plugin de Qt
[ -f "$TOOLS/linuxdeploy-x86_64.AppImage" ] || curl -sL -o "$TOOLS/linuxdeploy-x86_64.AppImage" \
    https://github.com/linuxdeploy/linuxdeploy/releases/download/continuous/linuxdeploy-x86_64.AppImage
[ -f "$TOOLS/linuxdeploy-plugin-qt-x86_64.AppImage" ] || curl -sL -o "$TOOLS/linuxdeploy-plugin-qt-x86_64.AppImage" \
    https://github.com/linuxdeploy/linuxdeploy-plugin-qt/releases/download/continuous/linuxdeploy-plugin-qt-x86_64.AppImage
chmod +x "$TOOLS/linuxdeploy-x86_64.AppImage" "$TOOLS/linuxdeploy-plugin-qt-x86_64.AppImage"

export APPIMAGE_EXTRACT_AND_RUN=1   # construir sin FUSE
export OUTPUT="MetaMusicEditor-${VERSION}-x86_64.AppImage"
export LD_LIBRARY_PATH="$PREFIX/lib${LD_LIBRARY_PATH:+:$LD_LIBRARY_PATH}"
( cd "$ROOT/dist" && "$TOOLS/linuxdeploy-x86_64.AppImage" --appdir "$APPDIR" --plugin qt --output appimage )

echo "AppImage: $ROOT/dist/$OUTPUT"
