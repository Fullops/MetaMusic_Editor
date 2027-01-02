#pragma once

#include <QList>
#include <QPair>
#include <QString>
#include <QStringList>

#include "core/ArtistNormalizer.h"

// Cuando dos correcciones o dos nombres preferidos son el mismo.
namespace Duplicates {

// El texto original, sin distinguir ancho completo y medio (Romanizer tampoco).
inline QString correctionKey(const QString &from)
{
    return from.normalized(QString::NormalizationForm_KC).trimmed();
}

// Posicion de la correccion de ese texto, o -1.
inline int findCorrection(const QList<QPair<QString, QString>> &list, const QString &from)
{
    const QString key = correctionKey(from);
    for (int i = 0; !key.isEmpty() && i < list.size(); ++i) {
        if (correctionKey(list.at(i).first) == key)
            return i;
    }
    return -1;
}

// Posicion del mismo autor, o -1: no cuentan mayusculas, orden de las palabras
// ni vocales largas (como al importar nombres).
inline int findName(const QStringList &names, const QString &name)
{
    const QString key = ArtistNormalizer::key(name);
    for (int i = 0; !key.isEmpty() && i < names.size(); ++i) {
        if (ArtistNormalizer::key(names.at(i)) == key)
            return i;
    }
    return -1;
}

} // namespace Duplicates
