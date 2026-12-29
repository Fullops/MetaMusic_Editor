#pragma once

#include <QFileInfo>
#include <QHash>
#include <QString>
#include <QStringList>

#include "core/TrackFields.h"
#include "translit/JapaneseDetector.h"

// Pista cargada en la aplicacion: valores originales (los del archivo) y
// valores actuales (editados o convertidos en memoria, aun sin guardar).
struct Track {
    QString filePath;
    QString rootDir;      // carpeta cargada (vacia si se cargo el archivo suelto)
    QString suffix;       // extension en minusculas sin punto
    int durationMs = 0;   // duracion del audio (para emparejar con MusicBrainz)

    TrackFields original;
    TrackFields current;

    bool converted = false;
    QHash<int, QString> preConvert; // campo (int(Field)) -> valor antes de convertir
    QStringList warnings;           // avisos de la ultima conversion

    // Instantanea previa a la primera aplicacion de MusicBrainz (para deshacer).
    bool hasPreMb = false;
    TrackFields preMbFields;

    // true si la pista se ha exportado correctamente en algun momento de la
    // sesion (para mostrarla como "Guardado"; no impide volver a guardar).
    bool savedOnce = false;

    bool isModified() const { return current != original; }
    QString fileName() const { return QFileInfo(filePath).fileName(); }
};

namespace TrackUtil {

inline bool fieldHasJapanese(const TrackFields &f, Field field)
{
    return Fields::isText(field) && hasJapanese(Fields::text(f, field));
}

// Hay japones en alguno de los campos convertibles (incluido el comentario)?
inline bool hasJapaneseInConvertible(const TrackFields &f)
{
    for (Field field : Fields::kConvertible) {
        if (fieldHasJapanese(f, field))
            return true;
    }
    return false;
}

} // namespace TrackUtil
