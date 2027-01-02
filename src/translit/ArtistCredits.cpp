#include "translit/ArtistCredits.h"

#include <QRegularExpression>

#include "core/ArtistNormalizer.h"
#include "translit/JapaneseDetector.h"

namespace ArtistCredits {

namespace {

// «CV.», «CV:», «CV：», «CV » o «CV» seguido de un nombre japones.
const QString kMarker = QStringLiteral("(?<![A-Za-z])[Cc][Vv](?![A-Za-z])\\s*[.:\\x{FF1A}\\x{FF0E}]?\\s*");
// Lo que separa un nombre del siguiente (fuera de un parentesis de CV).
const QString kBreak = QStringLiteral(",\\x{3001}\\x{FF0C}/\\x{FF0F};\\x{FF1B}&\\x{FF06}\\x{00D7}");

int spanAt(const QList<ArtistNormalizer::Span> &spans, int position)
{
    for (int i = 0; i < spans.size(); ++i) {
        if (position >= spans[i].start && position <= spans[i].start + spans[i].length)
            return i;
    }
    return -1;
}

} // namespace

QString nameAt(const QString &credit, int position)
{
    const QList<ArtistNormalizer::Span> spans = ArtistNormalizer::split(credit);
    const int i = spanAt(spans, position);
    return i < 0 ? QString() : credit.mid(spans[i].start, spans[i].length);
}

QString japaneseName(const QString &source, const QString &current, int position)
{
    const QString name = nameAt(current, position);
    if (name.isEmpty() || hasJapanese(name))
        return name;
    // Por posicion: solo si ambos textos tienen los mismos artistas.
    const QString original = performers(source);
    const QList<ArtistNormalizer::Span> from = ArtistNormalizer::split(original);
    const QList<ArtistNormalizer::Span> to = ArtistNormalizer::split(current);
    if (from.size() != to.size())
        return QString();
    const int i = spanAt(to, position);
    const QString found = original.mid(from[i].start, from[i].length);
    return hasJapanese(found) ? found : QString();
}

QString performers(const QString &credit)
{
    static const QRegularExpression marker(kMarker);
    if (!credit.contains(marker))
        return credit;

    // nombre + (personajes/CV. interpretes)
    static const QRegularExpression block(
        QStringLiteral("([^%1()\\[\\]\\x{FF08}\\x{FF09}\\x{3010}\\x{3011}]*?)\\s*"
                       "[(\\[\\x{FF08}\\x{3010}]([^()\\[\\]\\x{FF08}\\x{FF09}\\x{3010}\\x{3011}]*?)%2"
                       "([^()\\[\\]\\x{FF08}\\x{FF09}\\x{3010}\\x{3011}]*)[)\\]\\x{FF09}\\x{3011}]")
            .arg(kBreak, kMarker));
    static const QRegularExpression several(QStringLiteral("[%1]").arg(kBreak));

    QString out;
    qsizetype from = 0;
    auto it = block.globalMatch(credit);
    while (it.hasNext()) {
        const QRegularExpressionMatch m = it.next();
        out += credit.mid(from, m.capturedStart() - from);
        from = m.capturedEnd();
        QString name = m.captured(1);
        const QString characters = m.captured(2).trimmed();
        QString voices = m.captured(3);
        voices.remove(marker); // «CV.A、CV.B»
        voices = voices.trimmed();

        // El espacio que separaba este bloque del anterior se conserva.
        qsizetype lead = 0;
        while (lead < name.size() && name.at(lead).isSpace())
            ++lead;
        out += name.left(lead);
        name = name.mid(lead).trimmed();

        // Con personajes dentro, o con varios interpretes, lo de fuera es el
        // grupo; con uno solo, lo de fuera es el personaje.
        const bool group = !name.isEmpty() && (!characters.isEmpty() || voices.contains(several));
        out += group ? QStringLiteral("%1 (%2)").arg(name, voices) : voices;
    }
    out += credit.mid(from);

    // «Personaje CV:Interprete», sin parentesis.
    static const QRegularExpression bare(
        QStringLiteral("(^|[%1(\\[\\x{FF08}]\\s*)[^%1()\\[\\]\\x{FF08}\\x{FF09}]*?%2")
            .arg(kBreak, kMarker));
    out.replace(bare, QStringLiteral("\\1"));
    return out.trimmed();
}

} // namespace ArtistCredits
