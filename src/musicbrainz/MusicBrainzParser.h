#pragma once

#include <QJsonArray>
#include <QJsonObject>

#include "musicbrainz/MusicBrainzTypes.h"

// Conversion de las respuestas JSON del Web Service de MusicBrainz (v2) a los
// tipos propios. Funciones puras, sin red, faciles de probar con fixtures.
namespace MbParse {

QList<MbArtistCredit> artistCredits(const QJsonArray &arr);

// Sirve tanto para resultados de busqueda (sin pistas) como para lookups
// completos con inc=recordings+artist-credits+labels+release-groups+media.
MbRelease releaseFromJson(const QJsonObject &o);

QList<MbRelease> releaseSearchFromJson(const QJsonObject &o);

QList<MbRecording> recordingSearchFromJson(const QJsonObject &o);

} // namespace MbParse
