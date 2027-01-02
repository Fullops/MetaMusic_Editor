#include "translit/Romanizer.h"

#include <QByteArray>
#include <QDir>
#include <QFile>
#include <QFileInfo>
#include <QRegularExpression>

#include <mecab.h>

#include <algorithm>

#include "translit/JapaneseDetector.h"
#include "app/I18n.h"
#include "translit/KanaToRomaji.h"

namespace {

bool isOpenBracket(uint cp)
{
    switch (cp) {
    case 0x3008: case 0x300A: case 0x300C: case 0x300E: case 0x3010: case 0x3014:
    case 0x3016: case 0x3018: case 0x301A: case 0x301D: case 0xFF08: case 0xFF3B:
    case 0xFF5B: case 0xFF5F: case 0xFF62: case 0x301F: case 0x3004:
        return true;
    default:
        return false;
    }
}

bool isAllPunctuation(const QString &s)
{
    if (s.isEmpty())
        return false;
    const auto ucs4 = s.toUcs4();
    for (uint cp : ucs4) {
        if (!Jp::isJpPunctuation(cp))
            return false;
    }
    return true;
}

bool isOpenPunctuation(const QString &s)
{
    const auto ucs4 = s.toUcs4();
    for (uint cp : ucs4) {
        if (!isOpenBracket(cp))
            return false;
    }
    return true;
}

// La puntuacion japonesa se convierte a su equivalente ASCII al romanizar:
// «それはきっと、恋だった。」 -> "Sore wa kitto, koidatta."
QString mapJpPunctuation(const QString &s)
{
    QString out;
    out.reserve(s.size() + 2);
    for (QChar ch : s) {
        switch (ch.unicode()) {
        case 0x3001: out += QStringLiteral(", "); break;  // 、
        case 0x3002: out += QStringLiteral(". "); break;  // 。
        case 0xFF01: out += QLatin1Char('!'); break;
        case 0xFF1F: out += QLatin1Char('?'); break;
        case 0xFF0C: out += QStringLiteral(", "); break;
        case 0xFF0E: out += QLatin1Char('.'); break;
        case 0x30FB: out += QLatin1Char(' '); break;      // ・
        case 0x301C: case 0xFF5E: out += QLatin1Char('~'); break;
        case 0x3000: out += QLatin1Char(' '); break;
        case 0x2015: case 0x2014: out += QLatin1Char('-'); break;
        default: out += ch; break;
        }
    }
    return out;
}

// El japones no separa con espacios antes de un parentesis ni tras "CV.":
// "ZINGS(…/CV.Imai" -> "ZINGS (…/CV. Imai".
QString fixSpacing(QString s)
{
    static const QRegularExpression beforeOpen(QStringLiteral("(?<=[\\p{L}\\p{N}.!?])(?=[(\\[])"));
    static const QRegularExpression afterClose(QStringLiteral("(?<=[)\\]])(?=[\\p{L}\\p{N}])"));
    static const QRegularExpression afterComma(QStringLiteral(",(?=\\p{L})"));
    static const QRegularExpression afterAbbreviation(
        QStringLiteral("\\b((?:cv|vo|feat|ft|prod)\\.)(?=\\p{L})"),
        QRegularExpression::CaseInsensitiveOption);
    s.replace(beforeOpen, QStringLiteral(" "));
    s.replace(afterClose, QStringLiteral(" "));
    s.replace(afterComma, QStringLiteral(", "));
    s.replace(afterAbbreviation, QStringLiteral("\\1 "));
    return s;
}

bool isKatakana(const QString &s)
{
    for (QChar ch : s) {
        if (ch.unicode() < 0x30A1 || ch.unicode() > 0x30FC)
            return false;
    }
    return !s.isEmpty();
}

bool isWordChar(const QString &s, int index)
{
    if (index < 0 || index >= s.size())
        return false;
    return s[index].isLetterOrNumber();
}

enum class SegKind { Raw, Japanese };

struct Segment {
    QString text;
    SegKind kind = SegKind::Raw;
};

} // namespace

Romanizer::Romanizer() = default;

Romanizer::~Romanizer()
{
    delete m_tagger;
    m_tagger = nullptr;
}

bool Romanizer::init(const QString &dictionaryDir, QString *error)
{
    delete m_tagger;
    m_tagger = nullptr;
    m_dictDir.clear();

    const QDir dir(dictionaryDir);
    if (dictionaryDir.isEmpty() || !QFileInfo::exists(dir.filePath(QStringLiteral("sys.dic")))) {
        if (error)
            *error = I18n::t("No se encontró el diccionario de MeCab en «%1» (falta sys.dic).")
                         .arg(dictionaryDir);
        return false;
    }

    // MeCab busca mecabrc junto a su DLL (o en rutas de compilacion). Si la DLL
    // viaja junto a la aplicacion eso falla, asi que le pasamos siempre un
    // rcfile explicito con -r: el del diccionario si existe o uno minimo
    // generado en la carpeta temporal.
    QString rcPath = dir.filePath(QStringLiteral("mecabrc"));
    if (!QFileInfo::exists(rcPath)) {
        rcPath = QDir(QDir::tempPath()).filePath(QStringLiteral("metamusic-editor-mecabrc"));
        QFile rc(rcPath);
        if (!rc.exists() && rc.open(QIODevice::WriteOnly | QIODevice::Truncate)) {
            rc.write("; rcfile minimo para MetaMusic Editor\n");
            rc.close();
        }
    }

    // Se pasan los argumentos como argv para que las rutas con espacios funcionen.
    QByteArray arg0 = QByteArrayLiteral("mecab");
    QByteArray arg1 = QByteArrayLiteral("-r");
    QByteArray arg2 = rcPath.toUtf8();
    QByteArray arg3 = QByteArrayLiteral("-d");
    QByteArray arg4 = QDir::cleanPath(dictionaryDir).toUtf8();
    char *argv[] = { arg0.data(), arg1.data(), arg2.data(), arg3.data(), arg4.data(), nullptr };
    m_tagger = MeCab::Tagger::create(5, argv);
    if (!m_tagger) {
        if (error)
            *error = I18n::t("MeCab no pudo cargar el diccionario de «%1».").arg(dictionaryDir);
        return false;
    }
    m_dictDir = QDir::cleanPath(dictionaryDir);
    return true;
}

QString Romanizer::transliterateRun(const QString &run, RomanizationStyle style,
                                    QStringList *warnings)
{
    if (m_backend) {
        QString romaji;
        if (!m_backend(run, &romaji)) {
            if (warnings && !warnings->contains(run))
                warnings->append(run);
            return run;
        }
        return mapJpPunctuation(romaji).simplified();
    }
    if (!m_tagger)
        return run;

    const QByteArray utf8 = run.toUtf8();
    const char *parsed = m_tagger->parse(utf8.constData());
    if (!parsed)
        return run;

    enum Kind { Word = 0, Open = 1, Close = 2, Space = 3 };
    struct Tok {
        QString out;
        QString pos0;
        QString pos1;
        Kind kind;
        bool katakanaTail = false; // un solo katakana pegado a otro katakana
    };
    QList<Tok> toks;
    // MeCab a veces separa la っ geminante en su propio token (だっ + た):
    // se arrastra al siguiente token japones para obtener "datta".
    bool pendingGeminate = false;
    bool prevKatakana = false;

    const QList<QByteArray> lines = QByteArray(parsed).split('\n');
    for (QByteArray rawLine : lines) {
        if (rawLine.endsWith('\r'))
            rawLine.chop(1);
        if (rawLine.isEmpty())
            continue;
        if (rawLine == "EOS")
            break;
        const int tab = rawLine.indexOf('\t');
        const QByteArray surfB = tab >= 0 ? rawLine.left(tab) : rawLine;
        const QByteArray featB = tab >= 0 ? rawLine.mid(tab + 1) : QByteArray();
        const QString surface = QString::fromUtf8(surfB);
        const QStringList feats = QString::fromUtf8(featB).split(QLatin1Char(','));
        const QString pos0 = feats.value(0);
        const QString pos1 = feats.value(1);

        if (surface.isEmpty())
            continue;
        if (surface.trimmed().isEmpty()
            || (pos0 == QStringLiteral("記号") && pos1 == QStringLiteral("空白"))) {
            toks.append({ QStringLiteral(" "), pos0, pos1, Space });
            pendingGeminate = false;
            continue;
        }
        if (isAllPunctuation(surface)) {
            const Kind k = isOpenPunctuation(surface) ? Open : Close;
            toks.append({ mapJpPunctuation(surface), pos0, pos1, k });
            continue;
        }

        QString out;
        bool endsWithSmallTsu = false;
        const JapaneseInfo ji = detectJapanese(surface);
        if (!ji.hasJapanese) {
            // Letras latinas, digitos, simbolos: se conservan tal cual.
            out = surface;
            pendingGeminate = false;
        } else {
            const QString reading = feats.value(7).trimmed();
            const QString pron = feats.value(8).trimmed();
            const auto validReading = [](const QString &r) {
                if (r.isEmpty() || r == QLatin1String("*"))
                    return false;
                const auto ucs4 = r.toUcs4();
                for (uint cp : ucs4) {
                    if (Jp::isKanji(cp))
                        return false;
                }
                return detectJapanese(r).hasKana;
            };

            QString source;
            if (validReading(pron))
                source = pron;
            else if (validReading(reading))
                source = reading;
            else if (!ji.hasKanji)
                source = surface; // solo kana: se puede convertir directamente

            if (source.isEmpty()) {
                // Kanji sin lectura fiable: se deja el original y se avisa.
                if (warnings && !warnings->contains(surface))
                    warnings->append(surface);
                out = surface;
            } else {
                out = Kana::toRomaji(source, style);
                endsWithSmallTsu = source.endsWith(QChar(0x30C3)) || source.endsWith(QChar(0x3063));
            }
        }

        if (pendingGeminate && !out.isEmpty()) {
            if (out.startsWith(QLatin1String("ch")))
                out = QLatin1Char('t') + out;
            else if (out[0] == QLatin1Char('k') || out[0] == QLatin1Char('s')
                     || out[0] == QLatin1Char('t') || out[0] == QLatin1Char('p'))
                out = out[0] + out;
        }
        pendingGeminate = endsWithSmallTsu;

        toks.append({ out, pos0, pos1, Word, prevKatakana && surface.size() == 1 && isKatakana(surface) });
        prevKatakana = isKatakana(surface);
    }

    QString result;
    Kind prevKind = Word;
    bool hasPrev = false;
    QString prevPos0, prevPos1;
    for (const Tok &t : toks) {
        if (t.out.isEmpty())
            continue;
        if (t.kind == Space) {
            if (!result.isEmpty() && !result.endsWith(QLatin1Char(' ')))
                result += QLatin1Char(' ');
            prevKind = Space;
            hasPrev = true;
            continue;
        }

        bool space = false;
        if (!result.isEmpty() && hasPrev) {
            if (t.kind == Close)
                space = false; // 。、」 etc. van pegados a lo anterior
            else if (prevKind == Open)
                space = false; // nada de espacio tras 「
            else if (t.kind == Open)
                space = (prevKind == Close); // tras cierre puede ir espacio; tras palabra no
            else if (prevKind == Space)
                space = false;
            else if (prevKind == Close)
                space = true;
            else {
                // palabra tras palabra
                const bool prevAttach = (prevPos0 == QStringLiteral("接頭詞"));
                const bool curAttach = (t.pos0 == QStringLiteral("助動詞")
                                        || t.pos0 == QStringLiteral("接尾")
                                        || t.pos0 == QStringLiteral("接続助詞")
                                        || t.pos1 == QStringLiteral("接尾")
                                        || t.pos1 == QStringLiteral("接続助詞")
                                        || t.pos1 == QStringLiteral("助動詞"));
                space = !(prevAttach || curAttach || t.katakanaTail);
            }
        }
        if (space && !result.endsWith(QLatin1Char(' ')))
            result += QLatin1Char(' ');
        result += t.out;
        prevKind = t.kind;
        prevPos0 = t.pos0;
        prevPos1 = t.pos1;
        hasPrev = true;
    }

    // Limpieza de espacios duplicados o al borde.
    while (result.contains(QLatin1String("  ")))
        result.replace(QLatin1String("  "), QLatin1String(" "));
    return result.trimmed();
}

QString Romanizer::romanize(const QString &text, const RomanizerOptions &options,
                            QStringList *warnings)
{
    if (text.isEmpty())
        return text;

    // NFKC: katakana de ancho medio -> ancho completo, ASCII de ancho completo
    // -> ASCII, numeros circulares -> digitos, etc.
    const QString s = text.normalized(QString::NormalizationForm_KC);

    // Correcciones del usuario, normalizadas igual, ordenadas por longitud.
    QList<QPair<QString, QString>> corrections;
    corrections.reserve(options.corrections.size());
    for (const auto &c : options.corrections) {
        const QString key = c.first.normalized(QString::NormalizationForm_KC);
        if (!key.isEmpty())
            corrections.append({ key, c.second });
    }
    std::stable_sort(corrections.begin(), corrections.end(),
                     [](const auto &a, const auto &b) { return a.first.size() > b.first.size(); });

    QList<Segment> segments;
    QStringList applied; // correcciones usadas, en orden de aparicion
    auto appendRaw = [&segments](const QString &chunk) {
        if (chunk.isEmpty())
            return;
        if (!segments.isEmpty() && segments.last().kind == SegKind::Raw)
            segments.last().text += chunk;
        else
            segments.append({ chunk, SegKind::Raw });
    };
    auto appendJapanese = [&segments](const QString &chunk) {
        if (!chunk.isEmpty())
            segments.append({ chunk, SegKind::Japanese });
    };

    const int n = s.size();
    int i = 0;
    while (i < n) {
        // 1) Correccion del usuario en esta posicion (la mas larga primero).
        const QPair<QString, QString> *match = nullptr;
        for (const auto &c : corrections) {
            if (s.mid(i, c.first.size()) == c.first) {
                match = &c;
                break;
            }
        }
        if (match) {
            appendJapanese(match->second);
            applied.append(match->second);
            i += match->first.size();
            continue;
        }

        // 2) Tramo japones (kana, kanji o puntuacion CJK).
        const uint cp = s[i].unicode();
        if (cp != 0x3000 && Jp::isJpTextChar(cp)) {
            int j = i;
            while (j < n) {
                // Una correccion puede empezar en medio del tramo.
                bool startsCorrection = false;
                for (const auto &c : corrections) {
                    if (s.mid(j, c.first.size()) == c.first) {
                        startsCorrection = true;
                        break;
                    }
                }
                if (startsCorrection)
                    break;
                const uint c2 = s[j].unicode();
                if (c2 == 0x3000 || !Jp::isJpTextChar(c2))
                    break;
                ++j;
            }
            const QString run = s.mid(i, j - i);
            if (detectJapanese(run).hasJapanese)
                appendJapanese(transliterateRun(run, options.style, warnings));
            else
                appendRaw(run);
            i = j;
            continue;
        }

        // 3) Texto no japones: se conserva intacto.
        int j = i + 1;
        while (j < n) {
            const uint c2 = s[j].unicode();
            if (c2 != 0x3000 && Jp::isJpTextChar(c2))
                break;
            bool startsCorrection = false;
            for (const auto &c : corrections) {
                if (s.mid(j, c.first.size()) == c.first) {
                    startsCorrection = true;
                    break;
                }
            }
            if (startsCorrection)
                break;
            ++j;
        }
        appendRaw(s.mid(i, j - i));
        i = j;
    }

    QString result;
    bool romanized = false;
    for (int k = 0; k < segments.size(); ++k) {
        romanized = romanized || segments[k].kind == SegKind::Japanese;
        const Segment &seg = segments[k];
        if (seg.text.isEmpty())
            continue;
        if (!result.isEmpty()) {
            const bool prevJp = segments[k - 1].kind == SegKind::Japanese;
            const bool curJp = seg.kind == SegKind::Japanese;
            if ((prevJp || curJp) && isWordChar(result, result.size() - 1) && seg.text[0].isLetterOrNumber())
                result += QLatin1Char(' ');
            // Si el tramo anterior era japones y termino en espacio, no se duplica.
        }
        result += seg.text;
    }

    // Un texto que no tenia japones se deja como estaba.
    if (romanized)
        result = fixSpacing(result);
    result = Kana::applyCapitalization(result, options.capitalization);

    // Las correcciones mandan: quedan exactamente como se escribieron, sin que
    // las cambien los ajustes de mayusculas o de espaciado.
    int from = 0;
    for (const QString &value : std::as_const(applied)) {
        const QString shown = romanized ? fixSpacing(value) : value;
        const int at = result.indexOf(shown, from, Qt::CaseInsensitive);
        if (value.isEmpty() || at < 0)
            continue;
        result.replace(at, shown.size(), value);
        from = at + value.size();
    }
    return result;
}
