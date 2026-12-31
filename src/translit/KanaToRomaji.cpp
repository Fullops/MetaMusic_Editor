#include "translit/KanaToRomaji.h"

#include <QHash>
#include <QSet>
#include <QStringList>

namespace {

QString h(uint cp)
{
    return QString(QChar(cp));
}

QHash<QString, QString> buildSingle(RomanizationStyle style)
{
    QHash<QString, QString> m;
    // Vocales y kana basicos (Hepburn).
    const struct { uint cp; const char *r; } rows[] = {
        {0x3042, "a"}, {0x3044, "i"}, {0x3046, "u"}, {0x3048, "e"}, {0x304A, "o"},
        {0x304B, "ka"}, {0x304D, "ki"}, {0x304F, "ku"}, {0x3051, "ke"}, {0x3053, "ko"},
        {0x304C, "ga"}, {0x304E, "gi"}, {0x3050, "gu"}, {0x3052, "ge"}, {0x3054, "go"},
        {0x3055, "sa"}, {0x3057, "shi"}, {0x3059, "su"}, {0x305B, "se"}, {0x305D, "so"},
        {0x3056, "za"}, {0x3058, "ji"}, {0x305A, "zu"}, {0x305C, "ze"}, {0x305E, "zo"},
        {0x305F, "ta"}, {0x3061, "chi"}, {0x3064, "tsu"}, {0x3066, "te"}, {0x3068, "to"},
        {0x3060, "da"}, {0x3062, "ji"}, {0x3065, "zu"}, {0x3067, "de"}, {0x3069, "do"},
        {0x306A, "na"}, {0x306B, "ni"}, {0x306C, "nu"}, {0x306D, "ne"}, {0x306E, "no"},
        {0x306F, "ha"}, {0x3072, "hi"}, {0x3075, "fu"}, {0x3078, "he"}, {0x307B, "ho"},
        {0x3070, "ba"}, {0x3073, "bi"}, {0x3076, "bu"}, {0x3079, "be"}, {0x307C, "bo"},
        {0x3071, "pa"}, {0x3074, "pi"}, {0x3077, "pu"}, {0x307A, "pe"}, {0x307D, "po"},
        {0x307E, "ma"}, {0x307F, "mi"}, {0x3080, "mu"}, {0x3081, "me"}, {0x3082, "mo"},
        {0x3084, "ya"}, {0x3086, "yu"}, {0x3088, "yo"},
        {0x3089, "ra"}, {0x308A, "ri"}, {0x308B, "ru"}, {0x308C, "re"}, {0x308D, "ro"},
        {0x308F, "wa"}, {0x3090, "i"}, {0x3091, "e"}, {0x3092, "o"}, {0x3093, "n"},
        {0x3094, "vu"},
        // Kana pequenos sueltos.
        {0x3041, "a"}, {0x3043, "i"}, {0x3045, "u"}, {0x3047, "e"}, {0x3049, "o"},
        {0x3083, "ya"}, {0x3085, "yu"}, {0x3087, "yo"}, {0x308E, "wa"},
        {0x3095, "ka"}, {0x3096, "ke"},
    };
    m.reserve(90);
    for (const auto &row : rows)
        m.insert(h(row.cp), QString::fromLatin1(row.r));

    if (style == RomanizationStyle::Kunrei) {
        m.insert(h(0x3057), QStringLiteral("si"));
        m.insert(h(0x3061), QStringLiteral("ti"));
        m.insert(h(0x3064), QStringLiteral("tu"));
        m.insert(h(0x3075), QStringLiteral("hu"));
        m.insert(h(0x3058), QStringLiteral("zi"));
        m.insert(h(0x3062), QStringLiteral("di"));
        m.insert(h(0x3065), QStringLiteral("du"));
        m.insert(h(0x3094), QStringLiteral("vu"));
    }
    return m;
}

QHash<QString, QString> buildCombos(RomanizationStyle style)
{
    QHash<QString, QString> m;
    const bool kunrei = (style == RomanizationStyle::Kunrei);
    struct Row { uint a, b; const char *hepburn; const char *kunrei; };
    const Row rows[] = {
        // Palabras nativas.
        {0x304D, 0x3083, "kya", nullptr}, {0x304D, 0x3085, "kyu", nullptr}, {0x304D, 0x3087, "kyo", nullptr},
        {0x3057, 0x3083, "sha", "sya"},   {0x3057, 0x3085, "shu", "syu"},   {0x3057, 0x3087, "sho", "syo"},
        {0x3061, 0x3083, "cha", "tya"},   {0x3061, 0x3085, "chu", "tyu"},   {0x3061, 0x3087, "cho", "tyo"},
        {0x306B, 0x3083, "nya", nullptr}, {0x306B, 0x3085, "nyu", nullptr}, {0x306B, 0x3087, "nyo", nullptr},
        {0x3072, 0x3083, "hya", nullptr}, {0x3072, 0x3085, "hyu", nullptr}, {0x3072, 0x3087, "hyo", nullptr},
        {0x307F, 0x3083, "mya", nullptr}, {0x307F, 0x3085, "myu", nullptr}, {0x307F, 0x3087, "myo", nullptr},
        {0x308A, 0x3083, "rya", nullptr}, {0x308A, 0x3085, "ryu", nullptr}, {0x308A, 0x3087, "ryo", nullptr},
        {0x304E, 0x3083, "gya", nullptr}, {0x304E, 0x3085, "gyu", nullptr}, {0x304E, 0x3087, "gyo", nullptr},
        {0x3058, 0x3083, "ja", "zya"},    {0x3058, 0x3085, "ju", "zyu"},    {0x3058, 0x3087, "jo", "zyo"},
        {0x3062, 0x3083, "ja", "dya"},    {0x3062, 0x3085, "ju", "dyu"},    {0x3062, 0x3087, "jo", "dyo"},
        {0x3073, 0x3083, "bya", nullptr}, {0x3073, 0x3085, "byu", nullptr}, {0x3073, 0x3087, "byo", nullptr},
        {0x3074, 0x3083, "pya", nullptr}, {0x3074, 0x3085, "pyu", nullptr}, {0x3074, 0x3087, "pyo", nullptr},
        // Combinaciones para palabras de origen extranjero.
        {0x3075, 0x3041, "fa", nullptr},  {0x3075, 0x3043, "fi", nullptr},  {0x3075, 0x3047, "fe", nullptr},  {0x3075, 0x3049, "fo", nullptr},
        {0x3066, 0x3043, "ti", "ti"},     {0x3067, 0x3043, "di", "di"},     {0x3068, 0x3045, "tu", "tu"},     {0x3069, 0x3045, "du", "du"},
        {0x3046, 0x3043, "wi", nullptr},  {0x3046, 0x3047, "we", nullptr},  {0x3046, 0x3049, "wo", nullptr},
        {0x3066, 0x3085, "tyu", nullptr}, {0x3067, 0x3085, "dyu", nullptr}, {0x3075, 0x3085, "fyu", nullptr},
        {0x3094, 0x3085, "vyu", nullptr},
        {0x3057, 0x3047, "she", "sye"},   {0x3058, 0x3047, "je", "zye"},    {0x3061, 0x3047, "che", "tye"},
        {0x3064, 0x3041, "tsa", nullptr}, {0x3064, 0x3043, "tsi", nullptr}, {0x3064, 0x3047, "tse", nullptr}, {0x3064, 0x3049, "tso", nullptr},
        {0x3094, 0x3041, "va", nullptr},  {0x3094, 0x3043, "vi", nullptr},  {0x3094, 0x3047, "ve", nullptr},  {0x3094, 0x3049, "vo", nullptr},
        {0x304F, 0x3041, "kwa", nullptr}, {0x304F, 0x3043, "kwi", nullptr}, {0x304F, 0x3047, "kwe", nullptr}, {0x304F, 0x3049, "kwo", nullptr},
        {0x304C, 0x3041, "gwa", nullptr}, {0x304C, 0x3043, "gwi", nullptr}, {0x304C, 0x3047, "gwe", nullptr}, {0x304C, 0x3049, "gwo", nullptr},
        {0x304D, 0x3047, "kye", nullptr}, {0x304E, 0x3047, "gye", nullptr}, {0x306B, 0x3047, "nye", nullptr},
        {0x3072, 0x3047, "hye", nullptr}, {0x3073, 0x3047, "bye", nullptr}, {0x3074, 0x3047, "pye", nullptr},
        {0x307F, 0x3047, "mye", nullptr}, {0x308A, 0x3047, "rye", nullptr},
    };
    m.reserve(110);
    for (const auto &row : rows) {
        const char *r = (kunrei && row.kunrei) ? row.kunrei : row.hepburn;
        m.insert(h(row.a) + h(row.b), QString::fromLatin1(r));
    }
    return m;
}

const QHash<QString, QString> &singleMap(RomanizationStyle style)
{
    static const QHash<QString, QString> hepburn = buildSingle(RomanizationStyle::HepburnAscii);
    static const QHash<QString, QString> kunrei = buildSingle(RomanizationStyle::Kunrei);
    return style == RomanizationStyle::Kunrei ? kunrei : hepburn;
}

const QHash<QString, QString> &comboMap(RomanizationStyle style)
{
    static const QHash<QString, QString> hepburn = buildCombos(RomanizationStyle::HepburnAscii);
    static const QHash<QString, QString> kunrei = buildCombos(RomanizationStyle::Kunrei);
    return style == RomanizationStyle::Kunrei ? kunrei : hepburn;
}

QString katakanaToHiragana(const QString &in)
{
    QString out;
    out.reserve(in.size());
    for (int i = 0; i < in.size(); ++i) {
        const ushort u = in[i].unicode();
        if (u >= 0x30A1 && u <= 0x30F6) {
            out.append(QChar(u - 0x60));
        } else if (u == 0x30F7) { // ヷ
            out.append(h(0x3094) + h(0x3041));
        } else if (u == 0x30F8) { // ヸ
            out.append(h(0x3094) + h(0x3043));
        } else if (u == 0x30F9) { // ヹ
            out.append(h(0x3094) + h(0x3047));
        } else if (u == 0x30FA) { // ヺ
            out.append(h(0x3094) + h(0x3049));
        } else {
            out.append(in[i]);
        }
    }
    return out;
}

QString romajiAt(const QString &hiragana, int i, RomanizationStyle style)
{
    const auto &combos = comboMap(style);
    if (i + 1 < hiragana.size()) {
        const QString two = hiragana.mid(i, 2);
        const auto it = combos.constFind(two);
        if (it != combos.constEnd())
            return it.value();
    }
    return singleMap(style).value(QString(hiragana[i]));
}

QString longVowel(QChar vowel, RomanizationStyle style)
{
    if (style == RomanizationStyle::HepburnAscii)
        return QString(vowel);
    const bool macron = (style == RomanizationStyle::HepburnMacron);
    switch (vowel.unicode()) {
    case 'a': return QString(QChar(macron ? 0x0101 : 0x00E2)); // ā / â
    case 'i': return QString(QChar(macron ? 0x012B : 0x00EE)); // ī / î
    case 'u': return QString(QChar(macron ? 0x016B : 0x00FB)); // ū / û
    case 'e': return QString(QChar(macron ? 0x0113 : 0x00EA)); // ē / ê
    case 'o': return QString(QChar(macron ? 0x014D : 0x00F4)); // ō / ô
    default: return QString(vowel);
    }
}

bool isVowel(QChar c)
{
    const ushort u = c.toLower().unicode();
    return u == 'a' || u == 'i' || u == 'u' || u == 'e' || u == 'o';
}

void appendWithGemination(QString &out, const QString &roma, bool &geminate, bool &geminateCh)
{
    if (!geminate) {
        out += roma;
        return;
    }
    geminate = false;
    if (roma.isEmpty())
        return;
    if (geminateCh) {
        // っち -> tchi (matcha)
        out += QLatin1Char('t');
        out += roma;
        geminateCh = false;
        return;
    }
    const QChar first = roma[0];
    if (first == 'k' || first == 's' || first == 't' || first == 'p') {
        out += first;
        out += roma;
    } else if (first == 'c') { // por si algun estilo emite "ch" sin regla propia
        out += QLatin1Char('t');
        out += roma;
    } else {
        out += roma;
    }
}

} // namespace

namespace Kana {

QString toRomaji(const QString &input, RomanizationStyle style)
{
    QString hira = katakanaToHiragana(input);
    const auto &singles = singleMap(style);
    const auto &combos = comboMap(style);

    QString out;
    out.reserve(input.size() * 2);
    bool geminate = false;
    bool geminateCh = false;
    bool justGeminable = false; // el ultimo token emitido admite っ delante

    const int n = hira.size();
    for (int i = 0; i < n; ++i) {
        const QChar ch = hira[i];
        const ushort u = ch.unicode();

        if (u == 0x3063) { // っ
            geminate = true;
            geminateCh = false;
            continue;
        }
        if (u == 0x30FC) { // ー (barra vocalica; tras katakana->hiragana no llega, pero por si acaso)
            for (int j = out.size() - 1; j >= 0; --j) {
                if (isVowel(out[j])) {
                    const QString rep = longVowel(out[j], style);
                    out.replace(j, 1, rep);
                    break;
                }
                if (!out[j].isLetter())
                    break;
            }
            continue;
        }
        if (u == 0x3093) { // ん
            bool apostrophe = false;
            if (i + 1 < n) {
                const QString next = romajiAt(hira, i + 1, style);
                if (!next.isEmpty()) {
                    const QChar f = next[0];
                    if (isVowel(f) || f == 'y')
                        apostrophe = true;
                }
            }
            out += apostrophe ? QStringLiteral("n'") : QStringLiteral("n");
            geminate = false;
            continue;
        }

        QString roma;
        int consumed = 1;
        if (i + 1 < n) {
            const QString two = hira.mid(i, 2);
            const auto it = combos.constFind(two);
            if (it != combos.constEnd()) {
                roma = it.value();
                consumed = 2;
            }
        }
        if (roma.isEmpty()) {
            const auto it = singles.constFind(QString(ch));
            if (it != singles.constEnd())
                roma = it.value();
        }

        if (roma.isEmpty()) {
            // No es kana: se conserva tal cual.
            out += ch;
            geminate = false;
            continue;
        }

        if (geminate) {
            geminateCh = roma.startsWith(QLatin1String("ch"));
        }
        appendWithGemination(out, roma, geminate, geminateCh);
        geminateCh = false;
        justGeminable = true;
        Q_UNUSED(justGeminable);
        i += consumed - 1;
    }
    Q_UNUSED(singles);
    return out;
}

QString applyCapitalization(const QString &text, Capitalization mode)
{
    if (mode == Capitalization::None || text.isEmpty())
        return text;
    QString out = text;
    if (mode == Capitalization::FirstLetter) {
        for (int i = 0; i < out.size(); ++i) {
            if (out[i].isLetter()) {
                out[i] = out[i].toUpper();
                break;
            }
        }
        return out;
    }
    // Cada palabra. Las particulas japonesas se dejan en minuscula salvo que
    // sean la primera (o unica) palabra: "Yoru ni Kakeru".
    static const QSet<QString> particles = [] {
        const QString list = QStringLiteral("no ni wa ga o wo to de mo e he ya kara made yori");
        const QStringList words = list.split(QLatin1Char(' '));
        return QSet<QString>(words.begin(), words.end());
    }();
    bool boundary = true;
    bool firstWord = true;
    for (int i = 0; i < out.size(); ++i) {
        const QChar ch = out[i];
        if (ch.isLetter()) {
            if (boundary) {
                int end = i;
                while (end < out.size() && out[end].isLetter())
                    ++end;
                if (firstWord || !particles.contains(out.mid(i, end - i)))
                    out[i] = ch.toUpper();
                firstWord = false;
            }
            boundary = false;
        } else if (ch == QLatin1Char('\'') || ch == QChar(0x2019)) {
            // El apostrofo no abre una palabra nueva: shin'you -> Shin'you.
        } else {
            boundary = true;
        }
    }
    return out;
}

} // namespace Kana
