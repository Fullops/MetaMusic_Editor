#pragma once

#include <QByteArray>
#include <QString>
#include <QStringList>

// Campos de metadatos que maneja la aplicacion.
enum class Field {
    Title,
    Artist,
    Album,
    AlbumArtist,
    Composer,
    Genre,
    Year,
    Track,
    TrackTotal,
    Disc,
    DiscTotal,
    Comment,
    Lyrics
};

// Valores de los campos de una pista. Se usa tanto para los valores
// originales como para los editados.
struct TrackFields {
    QString title;
    QString artist;
    QString album;
    QString albumArtist;
    QString composer;
    QString genre;
    QString comment;
    QString lyrics;
    int year = 0;
    int track = 0;
    int trackTotal = 0;
    int disc = 0;
    int discTotal = 0;
    QByteArray cover;
    QString coverMime;

    // Identificadores de MusicBrainz (compatibles con Picard). Varios artistas
    // se separan con '; '.
    QString mbRecordingId;    // grabacion (MusicBrainz Track Id)
    QString mbReleaseTrackId; // pista dentro de la edicion
    QString mbReleaseId;      // edicion (Album Id)
    QString mbArtistId;       // artista de la pista
    QString mbAlbumArtistId;  // artista del album
    QString mbReleaseGroupId; // grupo de ediciones

    bool hasAnyMbId() const;

    bool operator==(const TrackFields &other) const;
    bool operator!=(const TrackFields &other) const { return !(*this == other); }
};

namespace Fields {

// Campos de texto que se pueden convertir a romaji (la letra queda fuera).
inline constexpr Field kConvertible[] = {
    Field::Title, Field::Artist, Field::Album,
    Field::AlbumArtist, Field::Composer, Field::Comment
};

// Todos los campos de texto, en el orden de la interfaz.
inline constexpr Field kText[] = {
    Field::Title, Field::Artist, Field::Album, Field::AlbumArtist,
    Field::Composer, Field::Genre, Field::Comment, Field::Lyrics
};

QString label(Field field);
QString key(Field field);            // clave estable para QSettings / JSON
bool isText(Field field);
QString text(const TrackFields &fields, Field field);
void setText(TrackFields &fields, Field field, const QString &value);

} // namespace Fields

// Etiquetas (en espanol) de los campos que difieren entre dos estados.
QStringList changedFieldLabels(const TrackFields &a, const TrackFields &b);
