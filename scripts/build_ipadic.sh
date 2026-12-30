#!/usr/bin/env bash
# Descarga ipadic 2.7.0 (fuente) y lo compila en UTF-8 con mecab-dict-index.
# Resultado: data/ipadic/{sys.dic,unk.dic,char.bin,matrix.bin,dicrc,COPYING,AUTHORS}
#
# Requisitos: MeCab instalado (mecab-config y mecab-dict-index en el PATH) y curl/tar.
# En MSYS2 UCRT64:  export PATH=/ucrt64/bin:/ucrt64/libexec/mecab:$PATH
#                    bash scripts/build_ipadic.sh
set -euo pipefail

ROOT="$(cd "$(dirname "$0")/.." && pwd)"
OUT="$ROOT/data/ipadic"
WORK="${TMPDIR:-/tmp}/mm-ipadic-build"
MECAB_CONFIG="${MECAB_CONFIG:-$(command -v mecab-config)}"
DICT_INDEX_DIR="$(dirname "$(command -v mecab-dict-index)")"

# Commit y suma fijados (los mismos que usa el manifiesto Flatpak).
MECAB_COMMIT="61b90ba6e669dc2d7d533d4a80d206f3b31d52b1"
MECAB_SHA256="7ad44f987ae0b7fd345c72a4b67e14dbe0f4bd1669d247a8aaeb0f15218a3fd1"

mkdir -p "$WORK" "$OUT"
cd "$WORK"

SRC="mecab-$MECAB_COMMIT"
curl -sL --fail -o mecab.tar.gz "https://github.com/taku910/mecab/archive/$MECAB_COMMIT.tar.gz"
echo "$MECAB_SHA256  mecab.tar.gz" | sha256sum -c -
rm -rf "$SRC"
tar xzf mecab.tar.gz

cd "$SRC/mecab-ipadic"
export PATH="$(dirname "$MECAB_CONFIG"):$DICT_INDEX_DIR:$PATH"
./configure --with-charset=utf-8 --with-mecab-config="$MECAB_CONFIG" > configure.log 2>&1
make > make.log 2>&1

cp sys.dic unk.dic char.bin matrix.bin dicrc COPYING AUTHORS "$OUT/"
echo "Diccionario ipadic UTF-8 copiado a $OUT"
ls -la "$OUT"
