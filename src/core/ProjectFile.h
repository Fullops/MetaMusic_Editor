#pragma once

#include <QList>
#include <QString>
#include <QStringList>

#include "core/Track.h"

// Archivo de proyecto de MetaMusic Editor (.mmproj): formato binario
// versionado con QDataStream y escritura atomica (QSaveFile). Guarda la lista
// de pistas con sus metadatos originales/actuales, estado de edicion y solo
// las portadas almacenadas (modificadas o eliminadas); las portadas originales
// se leen bajo demanda de los archivos fuente.
namespace ProjectFile {

constexpr quint32 kFormatVersion = 1;
constexpr quint32 kMagic = 0x4D4D5052; // "MMPR"

QString fileFilter();

bool save(const QString &path, const QList<Track> &tracks, int selectedRow,
          QString *error = nullptr);

// Carga en `tracks` solo si el archivo es valido (no modifica nada si falla).
// `missingFiles` (opcional) recibe las rutas de origen que ya no existen.
bool load(const QString &path, QList<Track> *tracks, int *selectedRow = nullptr,
          QStringList *missingFiles = nullptr, QString *error = nullptr);

} // namespace ProjectFile
