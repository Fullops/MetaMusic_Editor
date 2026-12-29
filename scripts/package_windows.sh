#!/usr/bin/env bash
# Construye los paquetes de Windows:
#   dist/ModificadorDeMetadatos-<ver>-windows-x64-portable/   (carpeta portable)
#   dist/ModificadorDeMetadatos-<ver>-windows-x64-portable.zip
#   dist/ModificadorDeMetadatos-<ver>-windows-x64-setup.exe   (si hay Inno Setup)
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

VERSION="$(sed -n 's/^project(ModificadorDeMetadatos VERSION \([0-9.]*\).*/\1/p' CMakeLists.txt | head -1)"
[ -n "$VERSION" ] || { echo "No se pudo leer la versión de CMakeLists.txt"; exit 1; }
echo "== Versión $VERSION"

DIST="$ROOT/dist"
STAGE="$DIST/stage"
PORTABLE="$DIST/ModificadorDeMetadatos-${VERSION}-windows-x64-portable"

# 1. Compilar
cmake -S . -B "$BUILD_DIR" -G Ninja -DCMAKE_BUILD_TYPE=Release -DCMAKE_PREFIX_PATH="$MINGW_PREFIX" >/dev/null
cmake --build "$BUILD_DIR"

# 2. Staging (sin portable.flag: es la base del instalador)
rm -rf "$STAGE" "$PORTABLE"
mkdir -p "$STAGE/data" "$STAGE/licenses"
cp "$BUILD_DIR/ModificadorDeMetadatos.exe" "$STAGE/"
cp -r data/ipadic "$STAGE/data/ipadic"
cp licenses/* "$STAGE/licenses/"
cp "$ROOT/LICENSE" "$STAGE/licenses/LICENSE.txt"

# 3. Qt (DLL, plugins, runtime del compilador)
"$QT_BIN/windeployqt.exe" --release --no-translations --no-system-d3d-compiler \
    --no-opengl-sw --compiler-runtime --dir "$STAGE" "$STAGE/ModificadorDeMetadatos.exe" > "$DIST/windeployqt.log" 2>&1 || {
        echo "windeployqt falló; ver dist/windeployqt.log"; tail -20 "$DIST/windeployqt.log"; exit 1; }

# 4. Resto de DLL necesarias (TagLib, MeCab y sus dependencias)
for dll in libtag-2.dll libmecab-2.dll libz-1.dll libiconv-2.dll \
           libgcc_s_seh-1.dll libstdc++-6.dll libwinpthread-1.dll; do
    cp "$QT_BIN/$dll" "$STAGE/"
done

# 5. Versión portable: misma carpeta + portable.flag (ajustes en settings.ini junto al .exe)
cp -r "$STAGE" "$PORTABLE"
touch "$PORTABLE/portable.flag"

# 6. ZIP portable
( cd "$DIST" && rm -f "ModificadorDeMetadatos-${VERSION}-windows-x64-portable.zip" && \
  cmake -E tar cf "ModificadorDeMetadatos-${VERSION}-windows-x64-portable.zip" --format=zip "$(basename "$PORTABLE")" )

# 7. Instalador con Inno Setup, si está disponible
if [ -z "${ISCC:-}" ]; then
    for cand in "/c/Program Files (x86)/Inno Setup 6/ISCC.exe" \
                "/c/Users/${USERNAME:-$(whoami)}/AppData/Local/Programs/Inno Setup 6/ISCC.exe"; do
        if [ -f "$cand" ]; then ISCC="$cand"; break; fi
    done
fi
if [ -n "${ISCC:-}" ] && [ -f "$ISCC" ]; then
    # MSYS2_ARG_CONV_EXCL evita que MSYS convierta /D... en una ruta Windows.
    MSYS2_ARG_CONV_EXCL='*' "$ISCC" /DMyAppVersion="$VERSION" "packaging/windows/ModificadorDeMetadatos.iss" > "$DIST/inno.log" 2>&1 || {
        echo "ISCC falló; ver dist/inno.log"; tail -20 "$DIST/inno.log"; exit 1; }
    echo "Instalador: $DIST/ModificadorDeMetadatos-${VERSION}-windows-x64-setup.exe"
else
    echo "Aviso: no se encontró Inno Setup (ISCC.exe); se omite el instalador."
fi

echo "Portable:   $PORTABLE"
echo "ZIP:        $DIST/ModificadorDeMetadatos-${VERSION}-windows-x64-portable.zip"
du -sh "$PORTABLE" 2>/dev/null || true
