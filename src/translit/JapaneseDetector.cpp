#include "translit/JapaneseDetector.h"

#include <QList>

namespace Jp {

bool isHiragana(uint cp)
{
    // 3041-3096: letras hiragana; 309D-309F: iteraciones.
    return (cp >= 0x3041 && cp <= 0x3096) || (cp >= 0x309D && cp <= 0x309F);
}

bool isKatakana(uint cp)
{
    // 30A1-30FA letras, 30FC barra vocalica, 30FD-30FF iteraciones,
    // 31F0-31FF extensiones foneticas, FF66-FF9D katakana de ancho medio.
    if (cp == 0x30FC) return true;
    if (cp >= 0x30A1 && cp <= 0x30FA) return true;
    if (cp >= 0x30FD && cp <= 0x30FF) return true;
    if (cp >= 0x31F0 && cp <= 0x31FF) return true;
    if (cp >= 0xFF66 && cp <= 0xFF9D) return true;
    return false;
}

bool isKana(uint cp)
{
    return isHiragana(cp) || isKatakana(cp);
}

bool isKanji(uint cp)
{
    if (cp == 0x3005 || cp == 0x3006 || cp == 0x3007) // 々 〆 〇
        return true;
    return (cp >= 0x4E00 && cp <= 0x9FFF)     // CJK Unified Ideographs
        || (cp >= 0x3400 && cp <= 0x4DBF)     // Extension A
        || (cp >= 0x20000 && cp <= 0x2A6DF)   // Extension B
        || (cp >= 0x2A700 && cp <= 0x2EBEF)   // Extensiones C-F
        || (cp >= 0x2F800 && cp <= 0x2FA1F)   // Compatibility Ideographs Supplement
        || (cp >= 0xF900 && cp <= 0xFAFF);    // Compatibility Ideographs
}

bool isKanaOrKanji(uint cp)
{
    return isKana(cp) || isKanji(cp);
}

bool isJpPunctuation(uint cp)
{
    // Puntuacion y simbolos CJK usados en japones.
    if (cp >= 0x3001 && cp <= 0x303F && cp != 0x3005 && cp != 0x3006 && cp != 0x3007)
        return true; // 、。〈〉《》「」『』【】〒〓〔〕〖〗etc.
    switch (cp) {
    case 0xFF01: case 0xFF1F: case 0xFF0C: case 0xFF0E: case 0xFF1A: case 0xFF1B:
    case 0xFF08: case 0xFF09: case 0xFF3B: case 0xFF3D: case 0xFF5B: case 0xFF5D:
    case 0xFF5E: case 0xFF3F: case 0xFF0F: case 0xFF5C: case 0x301C: case 0x2015:
    case 0x2018: case 0x2019: case 0x201C: case 0x201D: case 0x2026: case 0x2025:
        return true;
    default:
        return false;
    }
}

bool isJpTextChar(uint cp)
{
    return isKanaOrKanji(cp) || isJpPunctuation(cp);
}

} // namespace Jp

namespace {

template <typename Visitor>
inline bool forEachCodePoint(const QString &text, Visitor &&visit)
{
    const QChar *data = text.constData();
    const int n = text.size();
    for (int i = 0; i < n; ++i) {
        const ushort unit = data[i].unicode();
        uint cp = unit;
        if (unit >= 0xD800 && unit <= 0xDBFF && i + 1 < n) {
            const ushort low = data[i + 1].unicode();
            if (low >= 0xDC00 && low <= 0xDFFF) {
                cp = QChar::surrogateToUcs4(data[i], data[i + 1]);
                ++i;
            }
        }
        if (visit(cp))
            return true;
    }
    return false;
}

} // namespace

bool hasJapanese(const QString &text)
{
    return forEachCodePoint(text, [](uint cp) { return Jp::isKanaOrKanji(cp); });
}

JapaneseInfo detectJapanese(const QString &text)
{
    JapaneseInfo info;
    forEachCodePoint(text, [&info](uint cp) {
        if (Jp::isKana(cp)) {
            info.hasKana = true;
            info.hasJapanese = true;
        } else if (Jp::isKanji(cp)) {
            info.hasKanji = true;
            info.hasJapanese = true;
        }
        return info.hasKana && info.hasKanji;
    });
    return info;
}
