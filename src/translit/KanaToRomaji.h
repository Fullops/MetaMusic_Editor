#pragma once

#include <QString>

#include "translit/RomanizationTypes.h"

namespace Kana {

// Convierte una cadena de kana (hiragana y/o katakana, p. ej. la lectura que
// devuelve MeCab) a romaji. Los caracteres que no son kana se conservan.
QString toRomaji(const QString &kana, RomanizationStyle style);

QString applyCapitalization(const QString &text, Capitalization mode);

} // namespace Kana
