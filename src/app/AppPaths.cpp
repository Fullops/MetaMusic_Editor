#include "app/AppPaths.h"

#include <QCoreApplication>
#include <QDir>
#include <QFile>
#include <QFileInfo>
#include <QStandardPaths>

namespace AppPaths {

namespace {

QString g_configDirOverride;

// Carpeta de ajustes que usaba la version anterior (Qt la construye como
// <GenericConfigLocation>/<Organizacion>/<Aplicacion>).
QString legacyConfigDir()
{
    const QString base = QStandardPaths::writableLocation(QStandardPaths::GenericConfigLocation);
    if (base.isEmpty())
        return {};
    return QDir(base).filePath(QStringLiteral("ModificadorDeMetadatos/ModificadorDeMetadatos"));
}

} // namespace

bool migrateLegacyConfigIfNeeded()
{
    if (isPortable() || !g_configDirOverride.isEmpty())
        return false;
    const QString legacy = legacyConfigDir();
    if (legacy.isEmpty())
        return false;
    const QString oldSettings = QDir(legacy).filePath(QStringLiteral("settings.ini"));
    const QString oldCorrections = QDir(legacy).filePath(QStringLiteral("corrections.json"));
    if (!QFileInfo::exists(oldSettings) && !QFileInfo::exists(oldCorrections))
        return false;

    const QString newDir = configDir();
    const QString newSettings = QDir(newDir).filePath(QStringLiteral("settings.ini"));
    const QString newCorrections = QDir(newDir).filePath(QStringLiteral("corrections.json"));
    bool migrated = false;
    if (!QFileInfo::exists(newSettings) && QFileInfo::exists(oldSettings))
        migrated = QFile::copy(oldSettings, newSettings) || migrated;
    if (!QFileInfo::exists(newCorrections) && QFileInfo::exists(oldCorrections))
        migrated = QFile::copy(oldCorrections, newCorrections) || migrated;
    return migrated;
}

QString appDir()
{
    return QCoreApplication::applicationDirPath();
}

bool isPortable()
{
    return QFileInfo::exists(QDir(appDir()).filePath(QStringLiteral("portable.flag")));
}

void setConfigDirOverride(const QString &dir)
{
    g_configDirOverride = dir;
}

QString configDir()
{
    if (!g_configDirOverride.isEmpty())
        return g_configDirOverride;
    QString dir;
    if (isPortable()) {
        dir = appDir();
    } else {
        dir = QStandardPaths::writableLocation(QStandardPaths::AppConfigLocation);
        if (dir.isEmpty())
            dir = QDir::home().filePath(QStringLiteral(".config/MetaMusicEditor"));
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

QString recoveryFile()
{
    return QDir(configDir()).filePath(QStringLiteral("recuperacion.mmproj"));
}

QStringList dictionaryCandidates()
{
    const QString base = appDir();
    QStringList list;
    for (const char *envName : { "METAMUSIC_EDITOR_DICT", "MODIFICADOR_METADATOS_DICT" }) {
        const QByteArray env = qgetenv(envName);
        if (!env.isEmpty())
            list << QString::fromLocal8Bit(env);
    }
    list << QDir(base).filePath(QStringLiteral("data/ipadic"));
    list << QDir(base).filePath(QStringLiteral("ipadic"));
    list << QDir::cleanPath(QDir(base).filePath(QStringLiteral("../share/MetaMusicEditor/ipadic")));
    // Rutas antiguas (antes del cambio de nombre), por compatibilidad.
    list << QDir::cleanPath(QDir(base).filePath(QStringLiteral("../share/ModificadorDeMetadatos/ipadic")));
    list << QDir::cleanPath(QDir(base).filePath(QStringLiteral("../Resources/ipadic")));
    // Flatpak / AppImage (por si el ejecutable esta en otro sitio).
    list << QStringLiteral("/app/share/MetaMusicEditor/ipadic");
    list << QStringLiteral("/app/share/ModificadorDeMetadatos/ipadic");
    list << QStringLiteral("/usr/share/MetaMusicEditor/ipadic");
    list << QStringLiteral("/usr/share/ModificadorDeMetadatos/ipadic");
    list << QStringLiteral("/usr/local/share/MetaMusicEditor/ipadic");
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
