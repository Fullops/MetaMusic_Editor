#pragma once

#include <QDir>
#include <QFileInfo>
#include <QString>

// Ruta para las llamadas directas a la API de Windows (TagLib incluido): sin el
// prefijo \\?\ no pasan de 260 caracteres, aunque Qt y FFmpeg si pueden.
inline QString winLongPath(const QString &path)
{
    const QString p = QDir::toNativeSeparators(QDir::cleanPath(QFileInfo(path).absoluteFilePath()));
    if (p.size() < 248 || p.startsWith(QLatin1String("\\\\?\\")))
        return p;
    if (p.startsWith(QLatin1String("\\\\"))) // recurso de red
        return QStringLiteral("\\\\?\\UNC\\") + p.mid(2);
    return QStringLiteral("\\\\?\\") + p;
}
