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

mkdir -p "$WORK" "$OUT"
cd "$WORK"

if [ ! -d mecab-master/mecab-ipadic ]; then
    echo "Descargando fuentes de MeCab/ipadic..."
    curl -sL -o mecab.tar.gz https://github.com/taku910/mecab/archive/refs/heads/master.tar.gz
    tar xzf mecab.tar.gz
fi

cd mecab-master/mecab-ipadic
export PATH="$(dirname "$MECAB_CONFIG"):$DICT_INDEX_DIR:$PATH"
./configure --with-charset=utf-8 --with-mecab-config="$MECAB_CONFIG" > configure.log 2>&1
make > make.log 2>&1

cp sys.dic unk.dic char.bin matrix.bin dicrc COPYING AUTHORS "$OUT/"
echo "Diccionario ipadic UTF-8 copiado a $OUT"
ls -la "$OUT"
