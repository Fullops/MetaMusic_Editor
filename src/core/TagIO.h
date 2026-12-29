#pragma once

#include <QString>
#include <QStringList>

#include "core/TrackFields.h"

// Lectura y escritura de etiquetas mediante TagLib.
namespace TagIO {

// Extensiones soportadas (en minusculas y sin punto).
QStringList supportedExtensions();
bool isSupportedExtension(const QString &suffix);

// Lee las etiquetas del archivo indicado. Devuelve false si el formato no es
// valido o el archivo no se puede abrir. Si durationMs no es nulo, recibe la
// duracion del audio en milisegundos (0 si no se conoce). Con includeCover en
// false no se copian los bytes de la portada (carga diferida).
bool read(const QString &path, const QString &suffix, TrackFields *out, QString *error = nullptr,
          int *durationMs = nullptr, bool includeCover = true);

// Lee solo la portada del archivo (bajo demanda). Devuelve false en errores de
// formato/lectura; si el archivo no tiene portada devuelve true con datos vacios.
bool readCover(const QString &path, const QString &suffix, QByteArray *outData,
               QString *outMime = nullptr, QString *error = nullptr);

// Escribe TODOS los campos del modelo en el archivo indicado (que debe ser
// una copia de trabajo, nunca el original).
bool write(const QString &path, const QString &suffix, const TrackFields &fields,
           QString *error = nullptr);

} // namespace TagIO
