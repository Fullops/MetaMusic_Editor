#include "core/ArtistNormalizer.h"

#include <QRegularExpression>

#include <algorithm>

namespace ArtistNormalizer {

QList<Span> split(const QString &text)
{
    // , 、 ， / ／ ; ； & ＆ × parentesis, corchetes, feat. ft. CV. Vo.
    static const QRegularExpression separator(
        QStringLiteral("[,\\x{3001}\\x{FF0C}/\\x{FF0F};\\x{FF1B}&\\x{FF06}\\x{00D7}()\\[\\]\\x{FF08}\\x{FF09}]"
                       "|\\b(?:feat|ft|vo)\\.|\\bCV[.:\\x{FF1A}]"),
        QRegularExpression::CaseInsensitiveOption | QRegularExpression::UseUnicodePropertiesOption);

    QList<Span> spans;
    const auto add = [&](int from, int to) {
        while (from < to && text.at(from).isSpace())
            ++from;
        while (to > from && text.at(to - 1).isSpace())
            --to;
        if (to > from)
            spans.append({ from, to - from });
    };
    int from = 0;
    auto it = separator.globalMatch(text);
    while (it.hasNext()) {
        const QRegularExpressionMatch m = it.next();
        add(from, static_cast<int>(m.capturedStart()));
        from = static_cast<int>(m.capturedEnd());
    }
    add(from, static_cast<int>(text.size()));
    return spans;
}

QString key(const QString &name)
{
    const QString decomposed = name.normalized(QString::NormalizationForm_KC)
                                   .toCaseFolded()
                                   .normalized(QString::NormalizationForm_D);
    // Fuera macrones y circunflejos (ō, ô). En kana las marcas si distinguen.
    QString plain;
    bool latinBase = false;
    for (QChar ch : decomposed) {
        if (ch.category() == QChar::Mark_NonSpacing) {
            if (latinBase)
                continue;
        } else {
            latinBase = ch.script() == QChar::Script_Latin;
        }
        plain += ch;
    }

    static const QRegularExpression spaces(QStringLiteral("\\s+"));
    QStringList words = plain.normalized(QString::NormalizationForm_C).split(spaces, Qt::SkipEmptyParts);
    for (QString &word : words) {
        word.replace(QLatin1String("ou"), QLatin1String("o"));
        word.replace(QLatin1String("oo"), QLatin1String("o"));
        word.replace(QLatin1String("uu"), QLatin1String("u"));
    }
    words.sort();
    return words.join(QLatin1Char(' '));
}

bool sameNames(const QString &a, const QString &b)
{
    const QList<Span> sa = split(a);
    const QList<Span> sb = split(b);
    if (sa.isEmpty() || sa.size() != sb.size())
        return false;
    for (int i = 0; i < sa.size(); ++i) {
        if (key(a.mid(sa[i].start, sa[i].length)) != key(b.mid(sb[i].start, sb[i].length)))
            return false;
    }
    return true;
}

QList<Group> analyze(const QStringList &values, const QStringList &preferred)
{
    QList<Group> groups; // en orden de aparicion
    QHash<QString, int> byKey;
    for (const QString &value : values) {
        for (const Span &span : split(value)) {
            const QString name = value.mid(span.start, span.length);
            const QString k = key(name);
            int g = byKey.value(k, -1);
            if (g < 0) {
                g = static_cast<int>(groups.size());
                byKey.insert(k, g);
                groups.append({ k, {}, {}, false });
            }
            QList<Variant> &variants = groups[g].variants;
            const auto v = std::find_if(variants.begin(), variants.end(),
                                        [&name](const Variant &x) { return x.text == name; });
            if (v == variants.end())
                variants.append({ name, 1 });
            else
                ++v->count;
        }
    }

    QList<Group> result;
    for (Group g : std::as_const(groups)) {
        std::stable_sort(g.variants.begin(), g.variants.end(),
                         [](const Variant &a, const Variant &b) { return a.count > b.count; });
        for (const QString &name : preferred) {
            if (key(name) == g.key) {
                g.proposed = name;
                g.preferred = true;
                break;
            }
        }
        if (g.preferred) {
            if (g.variants.size() == 1 && g.variants.first().text == g.proposed)
                continue;
        } else {
            if (g.variants.size() < 2)
                continue;
            if (g.variants.at(0).count > g.variants.at(1).count)
                g.proposed = g.variants.at(0).text;
        }
        result.append(g);
    }
    return result;
}

QString apply(const QString &value, const QHash<QString, QString> &replacements)
{
    QString out = value;
    const QList<Span> spans = split(value);
    for (int i = static_cast<int>(spans.size()) - 1; i >= 0; --i) {
        const auto it = replacements.constFind(value.mid(spans[i].start, spans[i].length));
        if (it != replacements.constEnd())
            out.replace(spans[i].start, spans[i].length, it.value());
    }
    return out;
}

void remember(QStringList &preferred, const QString &name)
{
    const QString k = key(name);
    preferred.removeIf([&k](const QString &other) { return key(other) == k; });
    preferred.append(name);
}

} // namespace ArtistNormalizer
