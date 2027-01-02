#include <QApplication>
#include <QFile>
#include <QFileInfo>
#include <QIcon>
#include <QTextStream>

#include "app/AppPaths.h"
#include "app/LanguageController.h"
#include "app/Settings.h"
#include "translit/Romanizer.h"
#include "ui/MainWindow.h"
#include "ui/UiTheme.h"

int main(int argc, char *argv[])
{
    QApplication app(argc, argv);
    QApplication::setOrganizationName(QStringLiteral("MetaMusicEditor"));
    QApplication::setApplicationName(QStringLiteral("MetaMusicEditor"));
    QApplication::setApplicationVersion(QStringLiteral(APP_VERSION));
    QApplication::setApplicationDisplayName(QStringLiteral("MetaMusic Editor"));
    QApplication::setWindowIcon(QIcon(QStringLiteral(":/icons/app.png")));

    // Si venimos de la version anterior ("Modificador de Metadatos"), migrar
    // ajustes y correcciones una sola vez (solo en modo instalado).
    AppPaths::migrateLegacyConfigIfNeeded();

    // Tema: estilo Fusion, tipografia por defecto del sistema (con respaldo CJK
    // para kanji/kana), cursor de mano y escala de fuente/iconos guardada.
    // El idioma va antes que cualquier texto en pantalla.
    LanguageController::instance().setLanguage(Settings::load().language);
    UiTheme::install();
    {
        const Settings s = Settings::load();
        UiTheme::applyAppearance(s.fontScale, s.iconScale);
    }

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

    // Si hay una copia de recuperacion de una sesion sin guardar, ofrecerla.
    window.checkRecovery();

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
