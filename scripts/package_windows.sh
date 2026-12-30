#!/usr/bin/env bash
# Construye los paquetes de Windows:
#   dist/MetaMusicEditor-<ver>-windows-x64-portable/   (carpeta portable)
#   dist/MetaMusicEditor-<ver>-windows-x64-portable.zip
#   dist/MetaMusicEditor-<ver>-windows-x64-setup.exe   (si hay Inno Setup)
#
# Uso (MSYS2 UCRT64 o Git Bash con MSYS2 instalado en /ucrt64):
#   bash scripts/package_windows.sh
# Variables opcionales: MINGW_PREFIX (por defecto /ucrt64), BUILD_DIR (build), ISCC (ruta a ISCC.exe)
set -euo pipefail

ROOT="$(cd "$(dirname "$0")/.." && pwd)"
cd "$ROOT"

MINGW_PREFIX="${MINGW_PREFIX:-/ucrt64}"
BUILD_DIR="${BUILD_DIR:-build}"
QT_BIN="$MINGW_PREFIX/bin"
export PATH="$QT_BIN:/usr/bin:$PATH"

VERSION="$(sed -n 's/^project(MetaMusicEditor VERSION \([0-9.]*\).*/\1/p' CMakeLists.txt | head -1)"
[ -n "$VERSION" ] || { echo "No se pudo leer la versión de CMakeLists.txt"; exit 1; }
echo "== Versión $VERSION"

DIST="$ROOT/dist"
STAGE="$DIST/stage"
PORTABLE="$DIST/MetaMusicEditor-${VERSION}-windows-x64-portable"

# 1. Compilar (con el MeCab mantenido, no el de MSYS2)
MECAB_DIR="$ROOT/build-mecab"
bash scripts/build_mecab.sh "$MECAB_DIR"
cmake -S . -B "$BUILD_DIR" -G Ninja -DCMAKE_BUILD_TYPE=Release -DCMAKE_PREFIX_PATH="$MINGW_PREFIX" \
    -DMECAB_INCLUDE_DIR="$MECAB_DIR/include" -DMECAB_LIBRARY="$MECAB_DIR/lib/libmecab.dll.a" >/dev/null
cmake --build "$BUILD_DIR"

# 2. Staging (sin portable.flag: es la base del instalador)
rm -rf "$STAGE" "$PORTABLE"
mkdir -p "$STAGE/data" "$STAGE/licenses"
cp "$BUILD_DIR/MetaMusicEditor.exe" "$STAGE/"
cp -r data/ipadic "$STAGE/data/ipadic"
cp licenses/* "$STAGE/licenses/"
cp "$ROOT/LICENSE" "$STAGE/licenses/LICENSE.txt"

# 3. Qt (DLL, plugins, runtime del compilador)
"$QT_BIN/windeployqt.exe" --release --no-translations --no-system-d3d-compiler \
    --no-opengl-sw --compiler-runtime \
    --exclude-plugins qgif,qicns,qico,qtga,qtiff,qwbmp,qwebp,qsvg,qsvgicon --dir "$STAGE" "$STAGE/MetaMusicEditor.exe" > "$DIST/windeployqt.log" 2>&1 || {
        echo "windeployqt falló; ver dist/windeployqt.log"; tail -20 "$DIST/windeployqt.log"; exit 1; }

# 4. Resto de DLL necesarias (TagLib, MeCab y sus dependencias)
for dll in libtag-2.dll libz-1.dll libiconv-2.dll \
           libgcc_s_seh-1.dll libstdc++-6.dll libwinpthread-1.dll; do
    cp "$QT_BIN/$dll" "$STAGE/"
done
cp "$MECAB_DIR/bin/libmecab-2.dll" "$STAGE/"

# 4a. Textos de licencia de los paquetes MSYS2 cuyas DLL se distribuyen.
PACMAN="$MINGW_PREFIX/../usr/bin/pacman"
if [ -x "$PACMAN" ] || [ -x "$PACMAN.exe" ]; then
    for dll in "$STAGE"/*.dll; do
        src="$QT_BIN/$(basename "$dll")"
        [ -f "$src" ] || continue
        pkg="$("$PACMAN" -Qqo "$src" 2>/dev/null)" || continue
        short="${pkg#mingw-w64-ucrt-x86_64-}"
        if [ -d "$MINGW_PREFIX/share/licenses/$short" ]; then
            mkdir -p "$STAGE/licenses/third-party"
            cp -r "$MINGW_PREFIX/share/licenses/$short" "$STAGE/licenses/third-party/"
        else
            echo "Aviso: $short no trae texto de licencia; revisa licenses/NOTICE.md."
        fi
    done
else
    echo "Aviso: no se encontró pacman; no se copian las licencias de las dependencias."
fi

# 4b. FFmpeg incluido en tools/ffmpeg.exe (conversor de formato).
#   - Si se define FFMPEG_EXE=/ruta/ffmpeg.exe se usa ese ejecutable.
#   - Si existe tools/ffmpeg.exe en el repositorio se usa ese.
#   - Si no, se descarga la build "essentials" de Gyan (~110 MB) en dist/cache.
#     Version y suma fijadas; al actualizarlas, cambia ambas.
FFMPEG_VERSION="9.1"
FFMPEG_ZIP_SHA256="b9bbbb3acece000cbeec994f856649354e52c773807841e78908374b24d658fd"
FFMPEG_EXE="${FFMPEG_EXE:-}"
FFMPEG_LICENSE=""
if [ -z "$FFMPEG_EXE" ] && [ -f "$ROOT/tools/ffmpeg.exe" ]; then
    FFMPEG_EXE="$ROOT/tools/ffmpeg.exe"
    [ -f "$ROOT/tools/LICENSE" ] && FFMPEG_LICENSE="$ROOT/tools/LICENSE"
fi
if [ -z "$FFMPEG_EXE" ]; then
    CACHE="$DIST/cache"
    ZIP="$CACHE/ffmpeg-${FFMPEG_VERSION}-essentials_build.zip"
    EXTRACT="$CACHE/ffmpeg-extract"
    mkdir -p "$CACHE"
    if [ ! -f "$ZIP" ]; then
        echo "== Descargando FFmpeg essentials (~110 MB)…"
        curl -L --fail --retry 2 -o "$ZIP" \
            "https://github.com/GyanD/codexffmpeg/releases/download/${FFMPEG_VERSION}/ffmpeg-${FFMPEG_VERSION}-essentials_build.zip" || {
            echo "No se pudo descargar FFmpeg. Descárgalo a mano y ejecuta: FFMPEG_EXE=/ruta/ffmpeg.exe bash scripts/package_windows.sh"
            exit 1
        }
    fi
    # Se comprueba tambien la copia en cache.
    echo "$FFMPEG_ZIP_SHA256  $ZIP" | sha256sum -c - || {
        echo "La suma de $ZIP no coincide. Bórralo y vuelve a ejecutar."; exit 1; }
    rm -rf "$EXTRACT"
    mkdir -p "$EXTRACT"
    if command -v unzip >/dev/null 2>&1; then
        unzip -q -o "$ZIP" -d "$EXTRACT"
    else
        ( cd "$EXTRACT" && powershell.exe -NoProfile -Command \
            "Expand-Archive -LiteralPath '$(cygpath -w "$ZIP")' -DestinationPath '.' -Force" )
    fi
    FFMPEG_EXE="$(find "$EXTRACT" -type f -name 'ffmpeg.exe' | head -1)"
    FFMPEG_LICENSE="$(find "$EXTRACT" -type f -name 'LICENSE' | head -1)"
fi
if [ -z "$FFMPEG_EXE" ] || [ ! -f "$FFMPEG_EXE" ]; then
    echo "No se encontró ffmpeg.exe (revisa FFMPEG_EXE)."; exit 1
fi
mkdir -p "$STAGE/tools"
cp "$FFMPEG_EXE" "$STAGE/tools/ffmpeg.exe"
if [ -n "$FFMPEG_LICENSE" ] && [ -f "$FFMPEG_LICENSE" ]; then
    cp "$FFMPEG_LICENSE" "$STAGE/licenses/FFmpeg-LICENSE.txt"
else
    cp "$ROOT/licenses/GPL-3.0.txt" "$STAGE/licenses/FFmpeg-LICENSE.txt"
fi

# 5. Versión portable: misma carpeta + portable.flag (ajustes en settings.ini junto al .exe)
cp -r "$STAGE" "$PORTABLE"
touch "$PORTABLE/portable.flag"

# 6. ZIP portable
( cd "$DIST" && rm -f "MetaMusicEditor-${VERSION}-windows-x64-portable.zip" && \
  cmake -E tar cf "MetaMusicEditor-${VERSION}-windows-x64-portable.zip" --format=zip "$(basename "$PORTABLE")" )

# 7. Instalador con Inno Setup, si está disponible
if [ -z "${ISCC:-}" ]; then
    for cand in "/c/Program Files (x86)/Inno Setup 6/ISCC.exe" \
                "/c/Users/${USERNAME:-$(whoami)}/AppData/Local/Programs/Inno Setup 6/ISCC.exe"; do
        if [ -f "$cand" ]; then ISCC="$cand"; break; fi
    done
fi
if [ -n "${ISCC:-}" ] && [ -f "$ISCC" ]; then
    # MSYS2_ARG_CONV_EXCL evita que MSYS convierta /D... en una ruta Windows.
    MSYS2_ARG_CONV_EXCL='*' "$ISCC" /DMyAppVersion="$VERSION" "packaging/windows/MetaMusicEditor.iss" > "$DIST/inno.log" 2>&1 || {
        echo "ISCC falló; ver dist/inno.log"; tail -20 "$DIST/inno.log"; exit 1; }
    echo "Instalador: $DIST/MetaMusicEditor-${VERSION}-windows-x64-setup.exe"
else
    echo "Aviso: no se encontró Inno Setup (ISCC.exe); se omite el instalador."
fi

echo "Portable:   $PORTABLE"
echo "ZIP:        $DIST/MetaMusicEditor-${VERSION}-windows-x64-portable.zip"
du -sh "$PORTABLE" 2>/dev/null || true
