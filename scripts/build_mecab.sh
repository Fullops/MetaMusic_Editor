#!/usr/bin/env bash
# Compila la libreria MeCab que se distribuye con la aplicacion: el fork
# mantenido shogo82148/mecab (el original, 0.996, ya no recibe correcciones).
#
# Uso:  bash scripts/build_mecab.sh [carpeta_destino]     (por defecto build-mecab)
# Deja en el destino include/, lib/ y, en Windows, bin/libmecab-2.dll.
# Requisitos: g++, make, curl, tar. En Windows, ejecutar en MSYS2 UCRT64.
# MECAB_TARBALL=/ruta/mecab-<ver>.tar.gz evita volver a descargarlo.
set -euo pipefail

ROOT="$(cd "$(dirname "$0")/.." && pwd)"
OUT="${1:-$ROOT/build-mecab}"
VERSION="0.996.16"
SHA256="50a9faa1d98a1d1691439aeabe23cd8e0869a64926cb3534630bab0445f6112a"

if [ "$(cat "$OUT/VERSION" 2>/dev/null || true)" = "$VERSION" ]; then
    echo "MeCab $VERSION ya está en $OUT"
    exit 0
fi

# Se compila en una carpeta temporal: autotools no admite rutas con espacios.
WORK="$(mktemp -d)"
trap 'rm -rf "$WORK"' EXIT

TARBALL="${MECAB_TARBALL:-$WORK/mecab.tar.gz}"
[ -f "$TARBALL" ] || curl -sL --fail -o "$TARBALL" \
    "https://github.com/shogo82148/mecab/releases/download/v${VERSION}/mecab-${VERSION}.tar.gz"
echo "$SHA256  $TARBALL" | sha256sum -c -
tar xzf "$TARBALL" -C "$WORK"

cd "$WORK/mecab-$VERSION"
./configure --prefix="$WORK/inst" --enable-utf8-only --disable-static > "$WORK/configure.log" 2>&1 ||
    { tail -30 "$WORK/configure.log"; exit 1; }
{ make -j"$(nproc)" && make install; } > "$WORK/make.log" 2>&1 || { tail -30 "$WORK/make.log"; exit 1; }

rm -rf "$OUT"
mkdir -p "$OUT"
cp -a "$WORK/inst/include" "$WORK/inst/lib" "$OUT/"
if ls "$WORK/inst/bin/"*.dll >/dev/null 2>&1; then
    mkdir -p "$OUT/bin"
    cp "$WORK/inst/bin/"*.dll "$OUT/bin/"
fi
echo "$VERSION" > "$OUT/VERSION"
echo "MeCab $VERSION instalado en $OUT"
