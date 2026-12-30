#!/usr/bin/env bash
# Construye un AppImage portable de MetaMusic Editor (Linux x86_64).
#
# Requisitos (probado en Ubuntu 24.04; Qt >= 6.4):
#   sudo apt install build-essential cmake ninja-build qt6-base-dev qt6-base-dev-tools \
#        libmecab-dev mecab make libutfcpp-dev patchelf zlib1g-dev file curl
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
TAGLIB_SHA256="cda2d6dac7f12a84e46fbb0907bb1a1ec0679e4722b5237576be5563e295244e"
LINUXDEPLOY_TAG="1-alpha-20251107-1"
LINUXDEPLOY_SHA256="c20cd71e3a4e3b80c3483cef793cda3f4e990aca14014d23c544ca3ce1270b4d"
# El plugin no publica sumas en sus versiones etiquetadas: se usa "continuous"
# con la suma fijada. Si publican una nueva, la comprobacion fallara; revisala
# y actualiza la suma.
PLUGIN_QT_SHA256="cfc1055b2b9dbc08412b579f20990b7b41a17b61beaa5847dc9477c96c9e9617"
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
    curl -sL --fail -o "$BUILD/taglib.tar.gz" \
        "https://github.com/taglib/taglib/archive/refs/tags/v${TAGLIB_VERSION}.tar.gz"
    echo "$TAGLIB_SHA256  $BUILD/taglib.tar.gz" | sha256sum -c -
    tar xzf "$BUILD/taglib.tar.gz" -C "$BUILD/taglib-src" --strip-components=1
    cmake -S "$BUILD/taglib-src" -B "$BUILD/taglib-build" -G Ninja \
        -DCMAKE_BUILD_TYPE=Release -DCMAKE_INSTALL_PREFIX="$PREFIX" \
        -DCMAKE_INSTALL_LIBDIR=lib \
        -DBUILD_SHARED_LIBS=ON -DBUILD_TESTING=OFF -DBUILD_BINDINGS=OFF -DBUILD_EXAMPLES=OFF
    cmake --build "$BUILD/taglib-build"
    cmake --install "$BUILD/taglib-build"
fi

# 1b. MeCab mantenido (el de la distribucion es el original sin mantenimiento).
MECAB_DIR="$BUILD/mecab"
bash scripts/build_mecab.sh "$MECAB_DIR"

# 2. Aplicacion (el install de CMake en Linux incluye binario, diccionario,
#    .desktop, metainfo e icono bajo /usr).
echo "== Compilando la aplicación"
rm -rf "$BUILD/app-build" "$APPDIR"
cmake -S . -B "$BUILD/app-build" -G Ninja -DCMAKE_BUILD_TYPE=Release \
    -DCMAKE_PREFIX_PATH="$PREFIX" -DBUILD_TESTING=OFF \
    -DMECAB_INCLUDE_DIR="$MECAB_DIR/include" -DMECAB_LIBRARY="$MECAB_DIR/lib/libmecab.so"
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
# fetch <archivo> <url> <sha256>: descarga si falta y comprueba siempre la suma.
fetch() {
    [ -f "$1" ] || curl -sL --fail -o "$1" "$2"
    echo "$3  $1" | sha256sum -c - || { echo "La suma de $1 no coincide."; rm -f "$1"; exit 1; }
}
fetch "$TOOLS/linuxdeploy-x86_64.AppImage" \
    "https://github.com/linuxdeploy/linuxdeploy/releases/download/$LINUXDEPLOY_TAG/linuxdeploy-x86_64.AppImage" \
    "$LINUXDEPLOY_SHA256"
fetch "$TOOLS/linuxdeploy-plugin-qt-x86_64.AppImage" \
    "https://github.com/linuxdeploy/linuxdeploy-plugin-qt/releases/download/continuous/linuxdeploy-plugin-qt-x86_64.AppImage" \
    "$PLUGIN_QT_SHA256"
chmod +x "$TOOLS/linuxdeploy-x86_64.AppImage" "$TOOLS/linuxdeploy-plugin-qt-x86_64.AppImage"

export APPIMAGE_EXTRACT_AND_RUN=1   # construir sin FUSE
export OUTPUT="MetaMusicEditor-${VERSION}-x86_64.AppImage"
export LD_LIBRARY_PATH="$PREFIX/lib:$MECAB_DIR/lib${LD_LIBRARY_PATH:+:$LD_LIBRARY_PATH}"
( cd "$ROOT/dist" && "$TOOLS/linuxdeploy-x86_64.AppImage" --appdir "$APPDIR" --plugin qt --output appimage )

echo "AppImage: $ROOT/dist/$OUTPUT"
