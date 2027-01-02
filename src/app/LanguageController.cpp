#include "app/LanguageController.h"

#include <QDir>
#include <QFile>
#include <QLocale>
#include <QMap>
#include <QRegularExpression>
#include <QStringDecoder>

#include "app/AppPaths.h"
#include "app/I18n.h"

namespace {

// Fila especial con el nombre del idioma ("English", "Français"...).
const char kNameKey[] = "_idioma";

// En los CSV los saltos de linea se escriben como \n, para que cada texto
// ocupe una sola celda de una linea.
QString unescape(QString text)
{
    return text.replace(QLatin1String("\\n"), QLatin1String("\n"));
}

} // namespace

namespace I18n {
QString t(const char *spanish)
{
    return LanguageController::instance().translate(spanish);
}
} // namespace I18n

LanguageController &LanguageController::instance()
{
    static LanguageController controller;
    return controller;
}

QStringList LanguageController::folders()
{
    return { QStringLiteral(":/i18n"),
             QDir(AppPaths::appDir()).filePath(QStringLiteral("i18n")),
             QDir(AppPaths::configDir()).filePath(QStringLiteral("i18n")) };
}

bool LanguageController::isValidCode(const QString &code)
{
    static const QRegularExpression re(QStringLiteral("^[a-z]{2,3}(_[A-Z]{2})?$"));
    return re.match(code).hasMatch();
}

QHash<QString, QString> LanguageController::load(const QString &code)
{
    QHash<QString, QString> texts;
    for (const QString &folder : folders()) {
        QFile file(QDir(folder).filePath(code + QStringLiteral(".csv")));
        if (file.size() > 4 * 1024 * 1024 || !file.open(QIODevice::ReadOnly))
            continue;
        // Los ultimos archivos mandan, texto a texto.
        texts.insert(parseCsv(file.readAll()));
    }
    return texts;
}

QList<LanguageController::Language> LanguageController::available() const
{
    QMap<QString, QString> found;
    for (const QString &folder : folders()) {
        const QStringList files = QDir(folder).entryList({ QStringLiteral("*.csv") }, QDir::Files);
        for (const QString &file : files) {
            const QString code = file.chopped(4);
            if (!isValidCode(code) || code == QLatin1String("es"))
                continue;
            QString name = load(code).value(QLatin1String(kNameKey));
            if (name.isEmpty())
                name = QLocale(code).nativeLanguageName();
            found.insert(code, name.isEmpty() ? code : name);
        }
    }
    QList<Language> languages { { QStringLiteral("es"), QStringLiteral("Español") } };
    for (auto it = found.cbegin(); it != found.cend(); ++it)
        languages << Language { it.key(), it.value() };
    return languages;
}

QString LanguageController::match(const QString &system, const QStringList &codes)
{
    if (codes.contains(system))
        return system;
    const QString base = system.section(QLatin1Char('_'), 0, 0);
    if (codes.contains(base))
        return base;
    return codes.contains(QStringLiteral("en")) ? QStringLiteral("en") : QStringLiteral("es");
}

void LanguageController::setLanguage(const QString &preference)
{
    QStringList codes;
    for (const Language &language : available())
        codes << language.code;
    m_current = codes.contains(preference) ? preference : match(QLocale::system().name(), codes);
    m_texts = m_current == QLatin1String("es") ? QHash<QString, QString>() : load(m_current);
}

QString LanguageController::translate(const char *spanish) const
{
    const QString source = QString::fromUtf8(spanish);
    if (m_texts.isEmpty())
        return source;
    const QString translated = m_texts.value(source);
    // Sin traduccion, o con los huecos cambiados, se deja el original.
    if (translated.isEmpty() || placeholders(translated) != placeholders(source))
        return source;
    return translated;
}

QStringList LanguageController::placeholders(const QString &text)
{
    static const QRegularExpression re(QStringLiteral("%(\\d+|v|m)|\\{[a-z]+(:\\d+)?\\}"));
    QStringList out;
    for (auto it = re.globalMatch(text); it.hasNext();)
        out << it.next().captured(0);
    out.sort();
    return out;
}

QHash<QString, QString> LanguageController::parseCsv(const QByteArray &data)
{
    // UTF-8; si una hoja de calculo lo guardo de otra forma, la del sistema.
    QStringDecoder utf8(QStringDecoder::Utf8);
    QString text = utf8(data);
    if (utf8.hasError())
        text = QString::fromLocal8Bit(data);
    if (text.startsWith(QChar(0xFEFF)))
        text.remove(0, 1);

    const QString header = text.section(QLatin1Char('\n'), 0, 0);
    const QChar separator = header.contains(QLatin1Char(';')) ? QLatin1Char(';') : QLatin1Char(',');

    QHash<QString, QString> out;
    QStringList row;
    QString field;
    bool quoted = false;
    bool first = true;
    const auto endRow = [&]() {
        row << field;
        field.clear();
        if (!first && row.size() >= 2 && !row.at(0).isEmpty() && !row.at(1).isEmpty())
            out.insert(unescape(row.at(0)), unescape(row.at(1)));
        first = false; // la primera fila son los titulos de las columnas
        row.clear();
    };
    for (qsizetype i = 0; i < text.size(); ++i) {
        const QChar c = text.at(i);
        if (quoted) {
            if (c != QLatin1Char('"'))
                field += c;
            else if (i + 1 < text.size() && text.at(i + 1) == QLatin1Char('"'))
                field += text.at(++i);
            else
                quoted = false;
        } else if (c == QLatin1Char('"') && field.isEmpty()) {
            quoted = true;
        } else if (c == separator) {
            row << field;
            field.clear();
        } else if (c == QLatin1Char('\n')) {
            endRow();
        } else if (c != QLatin1Char('\r')) {
            field += c;
        }
    }
    if (!field.isEmpty() || !row.isEmpty())
        endRow();
    return out;
}
