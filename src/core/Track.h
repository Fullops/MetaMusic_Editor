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
    int loadOrder = 0;    // turno en que entro a la lista (para volver a ese orden)
    int durationMs = 0;   // duracion del audio (para emparejar con MusicBrainz)

    TrackFields original;
    TrackFields current;

    // Portada con carga diferida:
    //  - coverStored == false: la portada es la del archivo fuente y no se
    //    conservan sus bytes en memoria (se leen bajo demanda para mostrarla o
    //    al exportar/convertir).
    //  - coverStored == true: current.cover es la portada autoritativa
    //    (anadida, cambiada por MusicBrainz o eliminada si esta vacia).
    //  - coverDirty indica que la portada actual difiere de la linea base
    //    guardada (para isModified e informe de cambios).
    bool coverStored = false;
    bool coverDirty = false;

    bool converted = false;
    QHash<int, QString> preConvert; // campo (int(Field)) -> valor antes de convertir
    QStringList warnings;           // avisos de la ultima conversion

    // Instantanea previa a la primera aplicacion de MusicBrainz (para deshacer).
    bool hasPreMb = false;
    TrackFields preMbFields;
    bool preMbCoverStored = false;
    bool preMbCoverDirty = false;

    // true si la pista se ha exportado correctamente en algun momento de la
    // sesion (para mostrarla como "Guardado"; no impide volver a guardar).
    bool savedOnce = false;

    // Cache derivado (no se serializa). Se invalida al cambiar campos,
    // banderas de portada o la instantanea original.
    mutable bool m_cacheValid = false;
    mutable bool m_cacheModified = false;
    mutable quint8 m_cacheJpMask = 0;

    void invalidateCache() const { m_cacheValid = false; }

    void refreshCache() const
    {
        if (m_cacheValid)
            return;
        m_cacheModified = coverDirty || !sameFieldsIgnoringCover(current, original);
        quint8 mask = 0;
        int i = 0;
        for (Field f : Fields::kConvertible) {
            if (hasJapanese(Fields::text(current, f)))
                mask |= static_cast<quint8>(1u << i);
            ++i;
        }
        m_cacheJpMask = mask;
        m_cacheValid = true;
    }

    // Mascara de campos convertibles (indice de Fields::kConvertible) con japonés.
    quint8 jpMask() const
    {
        refreshCache();
        return m_cacheJpMask;
    }

    bool hasJapaneseInConvertible() const { return jpMask() != 0; }

    bool isModified() const
    {
        refreshCache();
        return m_cacheModified;
    }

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

inline int *numberField(TrackFields &f, Field field)
{
    switch (field) {
    case Field::Year:       return &f.year;
    case Field::Track:      return &f.track;
    case Field::TrackTotal: return &f.trackTotal;
    case Field::Disc:       return &f.disc;
    case Field::DiscTotal:  return &f.discTotal;
    default:                return nullptr;
    }
}

// El campo difiere del valor original?
inline bool fieldChanged(const Track &t, Field field)
{
    if (Fields::isText(field))
        return Fields::text(t.current, field) != Fields::text(t.original, field);
    TrackFields current = t.current;
    TrackFields original = t.original;
    const int *a = numberField(current, field);
    const int *b = numberField(original, field);
    return a && b && *a != *b;
}

// Devuelve el campo a su valor original, venga el cambio de una edicion manual,
// de la conversion a romaji o de MusicBrainz.
inline void revertField(Track &t, Field field)
{
    if (Fields::isText(field)) {
        Fields::setText(t.current, field, Fields::text(t.original, field));
    } else {
        TrackFields original = t.original;
        int *target = numberField(t.current, field);
        const int *source = numberField(original, field);
        if (target && source)
            *target = *source;
    }
    t.preConvert.remove(static_cast<int>(field));
    if (t.preConvert.isEmpty()) {
        t.converted = false;
        t.warnings.clear();
    }
    t.invalidateCache();
}

// Recupera la portada del archivo de audio (se vuelve a leer bajo demanda).
inline void revertCover(Track &t)
{
    t.current.cover.clear();
    t.current.coverMime.clear();
    t.coverStored = false;
    t.coverDirty = false;
    t.invalidateCache();
}

} // namespace TrackUtil
