#include "app/AppPaths.h"

#include <QCoreApplication>
#include <QDir>
#include <QFileInfo>
#include <QStandardPaths>

namespace AppPaths {

QString appDir()
{
    return QCoreApplication::applicationDirPath();
}

bool isPortable()
{
    return QFileInfo::exists(QDir(appDir()).filePath(QStringLiteral("portable.flag")));
}

QString configDir()
{
    QString dir;
    if (isPortable()) {
        dir = appDir();
    } else {
        dir = QStandardPaths::writableLocation(QStandardPaths::AppConfigLocation);
        if (dir.isEmpty())
            dir = QDir::home().filePath(QStringLiteral(".config/ModificadorDeMetadatos"));
        QDir().mkpath(dir);
    }
    return dir;
}

QString settingsFile()
{
    return QDir(configDir()).filePath(QStringLiteral("settings.ini"));
}

QString correctionsFile()
{
    return QDir(configDir()).filePath(QStringLiteral("corrections.json"));
}

QStringList dictionaryCandidates()
{
    const QString base = appDir();
    QStringList list;
    const QByteArray env = qgetenv("MODIFICADOR_METADATOS_DICT");
    if (!env.isEmpty())
        list << QString::fromLocal8Bit(env);
    list << QDir(base).filePath(QStringLiteral("data/ipadic"));
    list << QDir(base).filePath(QStringLiteral("ipadic"));
    list << QDir::cleanPath(QDir(base).filePath(QStringLiteral("../share/ModificadorDeMetadatos/ipadic")));
    list << QDir::cleanPath(QDir(base).filePath(QStringLiteral("../Resources/ipadic")));
    // Flatpak / AppImage (por si el ejecutable esta en otro sitio).
    list << QStringLiteral("/app/share/ModificadorDeMetadatos/ipadic");
    list << QStringLiteral("/usr/share/ModificadorDeMetadatos/ipadic");
    list << QStringLiteral("/usr/local/share/ModificadorDeMetadatos/ipadic");
    return list;
}

bool isValidDictionary(const QString &dir)
{
    if (dir.isEmpty())
        return false;
    const QDir d(dir);
    return QFileInfo::exists(d.filePath(QStringLiteral("sys.dic")))
        && QFileInfo::exists(d.filePath(QStringLiteral("unk.dic")))
        && QFileInfo::exists(d.filePath(QStringLiteral("dicrc")));
}

QString resolveDictionary(const QString &customDir)
{
    if (!customDir.isEmpty() && isValidDictionary(customDir))
        return QDir::cleanPath(customDir);
    const QStringList candidates = dictionaryCandidates();
    for (const QString &c : candidates) {
        if (isValidDictionary(c))
            return QDir::cleanPath(c);
    }
    return {};
}

QString version()
{
    return QCoreApplication::applicationVersion();
}

} // namespace AppPaths
