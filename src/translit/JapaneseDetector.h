#pragma once

#include <QString>

struct JapaneseInfo {
    bool hasJapanese = false; // contiene kana o kanji
    bool hasKanji = false;
    bool hasKana = false;
};

// Clasifica un texto segun la escritura japonesa que contiene.
JapaneseInfo detectJapanese(const QString &text);

inline bool hasJapanese(const QString &text)
{
    return detectJapanese(text).hasJapanese;
}

// Utilidades de clasificacion de caracteres, compartidas con el romanizador.
namespace Jp {
bool isHiragana(uint cp);
bool isKatakana(uint cp);
bool isKana(uint cp);
bool isKanji(uint cp);
bool isKanaOrKanji(uint cp);
bool isJpPunctuation(uint cp);
bool isJpTextChar(uint cp); // kana, kanji, marcas japonesas o puntuacion CJK
}
