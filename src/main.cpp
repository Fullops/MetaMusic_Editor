#include <QApplication>
#include <QFile>
#include <QFileInfo>
#include <QFont>
#include <QIcon>
#include <QStyleFactory>
#include <QTextStream>

#include "app/AppPaths.h"
#include "translit/Romanizer.h"
#include "ui/MainWindow.h"

int main(int argc, char *argv[])
{
    QApplication app(argc, argv);
    QApplication::setOrganizationName(QStringLiteral("MetaMusicEditor"));
    QApplication::setApplicationName(QStringLiteral("MetaMusicEditor"));
    QApplication::setApplicationVersion(QStringLiteral(APP_VERSION));
    QApplication::setApplicationDisplayName(QStringLiteral("MetaMusic Editor"));
    QApplication::setWindowIcon(QIcon(QStringLiteral(":/icons/app.png")));

    // Estilo Fusion: aspecto consistente en Windows y Linux.
    if (QStyle *fusion = QStyleFactory::create(QStringLiteral("Fusion")))
        QApplication::setStyle(fusion);

    // Familias de respaldo para mostrar kanji y kana aunque la fuente principal
    // de la interfaz no los incluya (Windows, Linux y Flatpak).
    {
        QFont font = QApplication::font();
        QStringList families = font.families();
        if (families.isEmpty() && !font.family().isEmpty())
            families << font.family();
        const QStringList fallbacks = {
            QStringLiteral("Segoe UI"), QStringLiteral("Yu Gothic UI"), QStringLiteral("Meiryo"),
            QStringLiteral("MS Gothic"), QStringLiteral("Noto Sans CJK JP"),
            QStringLiteral("Noto Sans JP"), QStringLiteral("Noto Sans"), QStringLiteral("DejaVu Sans")
        };
        for (const QString &f : fallbacks) {
            if (!families.contains(f))
                families << f;
        }
        font.setFamilies(families);
        QApplication::setFont(font);
    }

    // Si venimos de la version anterior ("Modificador de Metadatos"), migrar
    // ajustes y correcciones una sola vez (solo en modo instalado).
    AppPaths::migrateLegacyConfigIfNeeded();

    if (qEnvironmentVariableIsSet("MM_DIAG")) {
        QFile f(qEnvironmentVariable("MM_DIAG"));
        if (f.open(QIODevice::WriteOnly | QIODevice::Truncate)) {
            QTextStream ts(&f);
            ts << "appDir=" << AppPaths::appDir() << "\n";
            ts << "portable=" << AppPaths::isPortable() << "\n";
            ts << "configDir=" << AppPaths::configDir() << "\n";
            ts << "settings=" << AppPaths::settingsFile() << "\n";
            const QStringList cands = AppPaths::dictionaryCandidates();
            for (const QString &c : cands)
                ts << "cand: [" << c << "] valid=" << AppPaths::isValidDictionary(c) << "\n";
            const QString d = AppPaths::resolveDictionary(QString());
            ts << "resolved=[" << d << "]\n";
            Romanizer r;
            QString err;
            const bool ok = r.init(d, &err);
            ts << "init=" << ok << " err=[" << err << "]\n";
            ts.flush();
        }
    }

    MainWindow window;
    window.show();

    // Archivos o carpetas pasados por linea de comandos.
    QStringList paths;
    const QStringList args = QApplication::arguments().mid(1);
    for (const QString &arg : args) {
        if (!arg.startsWith(QLatin1Char('-')) && QFileInfo::exists(arg))
            paths << arg;
    }
    if (!paths.isEmpty())
        window.appendPaths(paths);

    return app.exec();
}
