#include "core/TrackFields.h"

#include "app/I18n.h"

bool TrackFields::hasAnyMbId() const
{
    return !mbRecordingId.isEmpty() || !mbReleaseTrackId.isEmpty() || !mbReleaseId.isEmpty()
        || !mbArtistId.isEmpty() || !mbAlbumArtistId.isEmpty() || !mbReleaseGroupId.isEmpty();
}

bool TrackFields::operator==(const TrackFields &o) const
{
    return title == o.title && artist == o.artist && album == o.album
        && albumArtist == o.albumArtist && composer == o.composer
        && genre == o.genre && comment == o.comment && lyrics == o.lyrics
        && year == o.year && track == o.track && trackTotal == o.trackTotal
        && disc == o.disc && discTotal == o.discTotal
        && cover == o.cover && coverMime == o.coverMime
        && mbRecordingId == o.mbRecordingId && mbReleaseTrackId == o.mbReleaseTrackId
        && mbReleaseId == o.mbReleaseId && mbArtistId == o.mbArtistId
        && mbAlbumArtistId == o.mbAlbumArtistId && mbReleaseGroupId == o.mbReleaseGroupId;
}

namespace Fields {

QString label(Field field)
{
    switch (field) {
    case Field::Title:       return I18n::t("Título");
    case Field::Artist:      return I18n::t("Artista");
    case Field::Album:       return I18n::t("Álbum");
    case Field::AlbumArtist: return I18n::t("Álbum artist");
    case Field::Composer:    return I18n::t("Compositor");
    case Field::Genre:       return I18n::t("Género");
    case Field::Year:        return I18n::t("Año");
    case Field::Track:       return I18n::t("Pista");
    case Field::TrackTotal:  return I18n::t("Total pistas");
    case Field::Disc:        return I18n::t("Disco");
    case Field::DiscTotal:   return I18n::t("Total discos");
    case Field::Comment:     return I18n::t("Comentario");
    case Field::Lyrics:      return I18n::t("Letra");
    }
    return {};
}

QString key(Field field)
{
    switch (field) {
    case Field::Title:       return QStringLiteral("title");
    case Field::Artist:      return QStringLiteral("artist");
    case Field::Album:       return QStringLiteral("album");
    case Field::AlbumArtist: return QStringLiteral("albumArtist");
    case Field::Composer:    return QStringLiteral("composer");
    case Field::Genre:       return QStringLiteral("genre");
    case Field::Year:        return QStringLiteral("year");
    case Field::Track:       return QStringLiteral("track");
    case Field::TrackTotal:  return QStringLiteral("trackTotal");
    case Field::Disc:        return QStringLiteral("disc");
    case Field::DiscTotal:   return QStringLiteral("discTotal");
    case Field::Comment:     return QStringLiteral("comment");
    case Field::Lyrics:      return QStringLiteral("lyrics");
    }
    return {};
}

bool isText(Field field)
{
    switch (field) {
    case Field::Year:
    case Field::Track:
    case Field::TrackTotal:
    case Field::Disc:
    case Field::DiscTotal:
        return false;
    default:
        return true;
    }
}

int convertibleIndex(Field field)
{
    int i = 0;
    for (Field f : Fields::kConvertible) {
        if (f == field)
            return i;
        ++i;
    }
    return -1;
}

QString text(const TrackFields &f, Field field)
{
    switch (field) {
    case Field::Title:       return f.title;
    case Field::Artist:      return f.artist;
    case Field::Album:       return f.album;
    case Field::AlbumArtist: return f.albumArtist;
    case Field::Composer:    return f.composer;
    case Field::Genre:       return f.genre;
    case Field::Comment:     return f.comment;
    case Field::Lyrics:      return f.lyrics;
    default:                 return {};
    }
}

void setText(TrackFields &f, Field field, const QString &value)
{
    switch (field) {
    case Field::Title:       f.title = value; break;
    case Field::Artist:      f.artist = value; break;
    case Field::Album:       f.album = value; break;
    case Field::AlbumArtist: f.albumArtist = value; break;
    case Field::Composer:    f.composer = value; break;
    case Field::Genre:       f.genre = value; break;
    case Field::Comment:     f.comment = value; break;
    case Field::Lyrics:      f.lyrics = value; break;
    default: break;
    }
}

} // namespace Fields

namespace {

// Compara todos los campos salvo portada (bytes/mime).
bool sameContentIgnoringCover(const TrackFields &a, const TrackFields &b)
{
    return a.title == b.title && a.artist == b.artist && a.album == b.album
        && a.albumArtist == b.albumArtist && a.composer == b.composer
        && a.genre == b.genre && a.comment == b.comment && a.lyrics == b.lyrics
        && a.year == b.year && a.track == b.track && a.trackTotal == b.trackTotal
        && a.disc == b.disc && a.discTotal == b.discTotal
        && a.mbRecordingId == b.mbRecordingId && a.mbReleaseTrackId == b.mbReleaseTrackId
        && a.mbReleaseId == b.mbReleaseId && a.mbArtistId == b.mbArtistId
        && a.mbAlbumArtistId == b.mbAlbumArtistId && a.mbReleaseGroupId == b.mbReleaseGroupId;
}

} // namespace

bool sameFieldsIgnoringCover(const TrackFields &a, const TrackFields &b)
{
    return sameContentIgnoringCover(a, b);
}

QStringList changedFieldLabels(const TrackFields &a, const TrackFields &b,
                               bool ignoreCover, bool coverChanged)
{
    QStringList out;
    for (Field f : Fields::kText) {
        if (Fields::text(a, f) != Fields::text(b, f))
            out << Fields::label(f);
    }
    if (a.year != b.year) out << Fields::label(Field::Year);
    if (a.track != b.track) out << Fields::label(Field::Track);
    if (a.trackTotal != b.trackTotal) out << Fields::label(Field::TrackTotal);
    if (a.disc != b.disc) out << Fields::label(Field::Disc);
    if (a.discTotal != b.discTotal) out << Fields::label(Field::DiscTotal);
    if (coverChanged || (!ignoreCover && (a.cover != b.cover || a.coverMime != b.coverMime)))
        out << I18n::t("Portada");
    if (a.mbRecordingId != b.mbRecordingId || a.mbReleaseTrackId != b.mbReleaseTrackId
        || a.mbReleaseId != b.mbReleaseId || a.mbArtistId != b.mbArtistId
        || a.mbAlbumArtistId != b.mbAlbumArtistId || a.mbReleaseGroupId != b.mbReleaseGroupId)
        out << I18n::t("IDs de MusicBrainz");
    return out;
}
