#include "app/I18n.h"

#include <QHash>
#include <QLocale>

#include "app/I18nEn.h"

namespace I18n {
namespace {
// Sin llamada a setLanguage() (pruebas y herramientas) queda en español.
bool g_english = false;
}

QString systemLanguage()
{
    return QLocale::system().language() == QLocale::Spanish ? QStringLiteral("es")
                                                            : QStringLiteral("en");
}

void setLanguage(const QString &preference)
{
    const QString language = preference.isEmpty() ? systemLanguage() : preference;
    g_english = language == QLatin1String("en");
}

bool isSpanish()
{
    return !g_english;
}

QString t(const char *spanish)
{
    if (g_english) {
        static const QHash<QString, QString> table = [] {
            QHash<QString, QString> out;
            for (const auto &entry : kEnglish)
                out.insert(QString::fromUtf8(entry[0]), QString::fromUtf8(entry[1]));
            return out;
        }();
        const auto it = table.constFind(QString::fromUtf8(spanish));
        if (it != table.constEnd())
            return it.value();
    }
    return QString::fromUtf8(spanish);
}

} // namespace I18n
