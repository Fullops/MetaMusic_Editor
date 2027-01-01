#include "core/TagIO.h"
#include "core/ArtistNormalizer.h"
#include "core/WinPath.h"

#include <QDir>
#include <QFile>
#include <QFileInfo>

#include <taglib/tfile.h>
#include <taglib/audioproperties.h>
#include <taglib/tstring.h>
#include <taglib/tstringlist.h>
#include <taglib/tbytevector.h>
#include <taglib/tiostream.h>
#include <taglib/mpegfile.h>
#include <taglib/apetag.h>
#include <taglib/id3v1tag.h>
#include <taglib/id3v2tag.h>
#include <taglib/id3v2header.h>
#include <taglib/id3v2frame.h>
#include <taglib/textidentificationframe.h>
#include <taglib/attachedpictureframe.h>
#include <taglib/commentsframe.h>
#include <taglib/unsynchronizedlyricsframe.h>
#include <taglib/uniquefileidentifierframe.h>
#include <taglib/flacfile.h>
#include <taglib/flacpicture.h>
#include <taglib/xiphcomment.h>
#include <taglib/vorbisfile.h>
#include <taglib/opusfile.h>
#include <taglib/mp4file.h>
#include <taglib/mp4tag.h>
#include <taglib/mp4item.h>
#include <taglib/mp4coverart.h>
#include <taglib/wavfile.h>

namespace {

#ifdef Q_OS_WIN
#define MM_FILE_ARG(path) TagLib::FileName(reinterpret_cast<const wchar_t *>(winLongPath(path).utf16()))
#else
#define MM_FILE_ARG(path) TagLib::FileName(QFile::encodeName(path).constData())
#endif

QString fromTag(const TagLib::String &s)
{
    if (s.isEmpty())
        return {};
    return QString::fromUtf8(s.toCString(true));
}

TagLib::String toTag(const QString &s)
{
    const QByteArray utf8 = s.toUtf8();
    return TagLib::String(utf8.constData(), TagLib::String::UTF8);
}

TagLib::ByteVector toBV(const QByteArray &b)
{
    return TagLib::ByteVector(b.constData(), static_cast<unsigned int>(b.size()));
}

QByteArray fromBV(const TagLib::ByteVector &v)
{
    return QByteArray(v.data(), static_cast<qsizetype>(v.size()));
}

int parseFirstInt(const QString &s)
{
    const QString t = s.trimmed();
    int i = 0;
    while (i < t.size() && !t[i].isDigit())
        ++i;
    int j = i;
    while (j < t.size() && t[j].isDigit())
        ++j;
    if (j == i)
        return 0;
    return t.mid(i, j - i).toInt();
}

void parseNumberPair(const QString &s, int &number, int &total)
{
    const int slash = s.indexOf(QLatin1Char('/'));
    if (slash < 0) {
        number = parseFirstInt(s);
        return;
    }
    number = parseFirstInt(s.left(slash));
    total = parseFirstInt(s.mid(slash + 1));
}

int parseYear(const QString &s)
{
    const QString t = s.trimmed();
    if (t.isEmpty())
        return 0;
    // Busca el primer grupo de 4 digitos (fechas tipo 2020-05-01).
    for (int i = 0; i + 4 <= t.size(); ++i) {
        bool ok = true;
        for (int k = 0; k < 4; ++k) {
            if (!t[i + k].isDigit()) {
                ok = false;
                break;
            }
        }
        if (ok)
            return t.mid(i, 4).toInt();
    }
    return parseFirstInt(t);
}

// Nombres estandar de Picard para los identificadores de MusicBrainz.
constexpr char kMbIdTxxxRecording[] = "MusicBrainz Track Id";
constexpr char kMbIdTxxxReleaseTrack[] = "MusicBrainz Release Track Id";
constexpr char kMbIdTxxxRelease[] = "MusicBrainz Album Id";
constexpr char kMbIdTxxxArtist[] = "MusicBrainz Artist Id";
constexpr char kMbIdTxxxAlbumArtist[] = "MusicBrainz Album Artist Id";
constexpr char kMbIdTxxxReleaseGroup[] = "MusicBrainz Release Group Id";
constexpr char kMbUfidOwner[] = "http://musicbrainz.org";

constexpr char kMbIdXiphRecording[] = "MUSICBRAINZ_TRACKID";
constexpr char kMbIdXiphReleaseTrack[] = "MUSICBRAINZ_RELEASETRACKID";
constexpr char kMbIdXiphRelease[] = "MUSICBRAINZ_ALBUMID";
constexpr char kMbIdXiphArtist[] = "MUSICBRAINZ_ARTISTID";
constexpr char kMbIdXiphAlbumArtist[] = "MUSICBRAINZ_ALBUMARTISTID";
constexpr char kMbIdXiphReleaseGroup[] = "MUSICBRAINZ_RELEASEGROUPID";

constexpr char kMbIdMp4Recording[] = "----:com.apple.iTunes:MusicBrainz Track Id";
constexpr char kMbIdMp4ReleaseTrack[] = "----:com.apple.iTunes:MusicBrainz Release Track Id";
constexpr char kMbIdMp4Release[] = "----:com.apple.iTunes:MusicBrainz Album Id";
constexpr char kMbIdMp4Artist[] = "----:com.apple.iTunes:MusicBrainz Artist Id";
constexpr char kMbIdMp4AlbumArtist[] = "----:com.apple.iTunes:MusicBrainz Album Artist Id";
constexpr char kMbIdMp4ReleaseGroup[] = "----:com.apple.iTunes:MusicBrainz Release Group Id";

QString numberPairText(int number, int total)
{
    if (number <= 0 && total <= 0)
        return {};
    if (total > 0)
        return QStringLiteral("%1/%2").arg(number).arg(total);
    return QString::number(number);
}

QString cleanCoverMime(const QString &mime)
{
    const QString m = mime.trimmed().toLower();
    if (m == QLatin1String("image/jpg") || m == QLatin1String("image/pjpeg"))
        return QStringLiteral("image/jpeg");
    if (m.isEmpty())
        return QStringLiteral("image/jpeg");
    return m;
}

// ----------------------------------------------------------------------------
// ID3v2 (MP3 y WAV)
// ----------------------------------------------------------------------------

void readId3v2MbIds(TagLib::ID3v2::Tag *tag, TrackFields &f)
{
    const auto &map = tag->frameListMap();
    const auto ufIt = map.find(TagLib::ByteVector("UFID", 4));
    if (ufIt != map.end()) {
        for (TagLib::ID3v2::Frame *fr : ufIt->second) {
            auto *uf = dynamic_cast<TagLib::ID3v2::UniqueFileIdentifierFrame *>(fr);
            if (!uf)
                continue;
            if (fromTag(uf->owner()).compare(QString::fromLatin1(kMbUfidOwner), Qt::CaseInsensitive) == 0) {
                const TagLib::ByteVector id = uf->identifier();
                f.mbRecordingId = QString::fromUtf8(id.data(), static_cast<qsizetype>(id.size())).trimmed();
                break;
            }
        }
    }
    const auto txIt = map.find(TagLib::ByteVector("TXXX", 4));
    if (txIt != map.end()) {
        for (TagLib::ID3v2::Frame *fr : txIt->second) {
            auto *tf = dynamic_cast<TagLib::ID3v2::UserTextIdentificationFrame *>(fr);
            if (!tf)
                continue;
            const QString desc = fromTag(tf->description()).trimmed();
            const TagLib::StringList fields = tf->fieldList();
            QString value;
            if (fields.size() >= 2)
                value = fromTag(fields[1]); // fields[0] es la descripcion
            else if (fields.size() == 1 && fromTag(fields[0]).compare(desc, Qt::CaseInsensitive) != 0)
                value = fromTag(fields[0]);
            if (value.isEmpty())
                continue;
            const auto setIf = [&value](QString &target, const char *name, const QString &d) {
                if (d.compare(QLatin1String(name), Qt::CaseInsensitive) == 0 && target.isEmpty())
                    target = value;
            };
            setIf(f.mbRecordingId, kMbIdTxxxRecording, desc);
            setIf(f.mbReleaseTrackId, kMbIdTxxxReleaseTrack, desc);
            setIf(f.mbReleaseId, kMbIdTxxxRelease, desc);
            setIf(f.mbArtistId, kMbIdTxxxArtist, desc);
            setIf(f.mbAlbumArtistId, kMbIdTxxxAlbumArtist, desc);
            setIf(f.mbReleaseGroupId, kMbIdTxxxReleaseGroup, desc);
        }
    }
}

void writeId3v2MbIds(TagLib::ID3v2::Tag *tag, const TrackFields &f)
{
    // UFID (id de grabacion, como Picard).
    const auto ufIt = tag->frameListMap().find(TagLib::ByteVector("UFID", 4));
    if (ufIt != tag->frameListMap().end()) {
        TagLib::ID3v2::FrameList remove;
        for (TagLib::ID3v2::Frame *fr : ufIt->second) {
            auto *uf = dynamic_cast<TagLib::ID3v2::UniqueFileIdentifierFrame *>(fr);
            if (uf && fromTag(uf->owner()).compare(QString::fromLatin1(kMbUfidOwner), Qt::CaseInsensitive) == 0)
                remove.append(fr);
        }
        for (TagLib::ID3v2::Frame *fr : remove)
            tag->removeFrame(fr, true);
    }
    if (!f.mbRecordingId.isEmpty()) {
        const QByteArray id = f.mbRecordingId.toUtf8();
        tag->addFrame(new TagLib::ID3v2::UniqueFileIdentifierFrame(
            TagLib::String(kMbUfidOwner, TagLib::String::Latin1),
            TagLib::ByteVector(id.constData(), static_cast<unsigned int>(id.size()))));
    }

    // TXXX: resto de identificadores (se reescriben todos).
    const auto txIt = tag->frameListMap().find(TagLib::ByteVector("TXXX", 4));
    if (txIt != tag->frameListMap().end()) {
        TagLib::ID3v2::FrameList remove;
        const char *const names[] = { kMbIdTxxxRecording, kMbIdTxxxReleaseTrack, kMbIdTxxxRelease,
                                      kMbIdTxxxArtist, kMbIdTxxxAlbumArtist, kMbIdTxxxReleaseGroup };
        for (TagLib::ID3v2::Frame *fr : txIt->second) {
            auto *tf = dynamic_cast<TagLib::ID3v2::UserTextIdentificationFrame *>(fr);
            if (!tf)
                continue;
            const QString d = fromTag(tf->description()).trimmed();
            for (const char *name : names) {
                if (d.compare(QLatin1String(name), Qt::CaseInsensitive) == 0) {
                    remove.append(fr);
                    break;
                }
            }
        }
        for (TagLib::ID3v2::Frame *fr : remove)
            tag->removeFrame(fr, true);
    }
    const auto addTxxx = [tag](const char *desc, const QString &value) {
        if (value.isEmpty())
            return;
        TagLib::StringList values;
        values.append(toTag(value));
        tag->addFrame(new TagLib::ID3v2::UserTextIdentificationFrame(
            toTag(QString::fromLatin1(desc)), values, TagLib::String::UTF16));
    };
    addTxxx(kMbIdTxxxRecording, f.mbRecordingId);
    addTxxx(kMbIdTxxxReleaseTrack, f.mbReleaseTrackId);
    addTxxx(kMbIdTxxxRelease, f.mbReleaseId);
    addTxxx(kMbIdTxxxArtist, f.mbArtistId);
    addTxxx(kMbIdTxxxAlbumArtist, f.mbAlbumArtistId);
    addTxxx(kMbIdTxxxReleaseGroup, f.mbReleaseGroupId);
}

// Comentarios/letras que otros programas usan para datos internos.
bool isTechnicalDescription(const QString &d)
{
    return d.startsWith(QLatin1String("iTun"), Qt::CaseInsensitive)
        || d.startsWith(QLatin1String("MusicMatch_"), Qt::CaseInsensitive);
}

// El frame COMM/USLT que la aplicacion muestra: el de descripcion vacia y, si
// no hay, el primero que no sea tecnico.
template <class FrameT>
FrameT *mainTextFrame(TagLib::ID3v2::Tag *tag, const char *id)
{
    FrameT *fallback = nullptr;
    for (TagLib::ID3v2::Frame *frame : tag->frameList(id)) {
        auto *f = dynamic_cast<FrameT *>(frame);
        if (!f)
            continue;
        const QString d = fromTag(f->description());
        if (d.isEmpty())
            return f;
        if (!fallback && !isTechnicalDescription(d))
            fallback = f;
    }
    return fallback;
}

// La imagen que la aplicacion muestra: la portada frontal o, si no hay, la primera.
TagLib::ID3v2::AttachedPictureFrame *mainPictureFrame(TagLib::ID3v2::Tag *tag)
{
    TagLib::ID3v2::AttachedPictureFrame *fallback = nullptr;
    for (TagLib::ID3v2::Frame *frame : tag->frameList("APIC")) {
        auto *pic = dynamic_cast<TagLib::ID3v2::AttachedPictureFrame *>(frame);
        if (!pic || pic->picture().isEmpty())
            continue;
        if (pic->type() == TagLib::ID3v2::AttachedPictureFrame::FrontCover)
            return pic;
        if (!fallback)
            fallback = pic;
    }
    return fallback;
}

bool coverDiffers(const TrackFields &old, const TrackFields &f)
{
    return old.cover != f.cover || (!f.cover.isEmpty() && cleanCoverMime(f.coverMime) != old.coverMime);
}

bool mbIdsDiffer(const TrackFields &a, const TrackFields &b)
{
    return a.mbRecordingId != b.mbRecordingId || a.mbReleaseTrackId != b.mbReleaseTrackId
        || a.mbReleaseId != b.mbReleaseId || a.mbArtistId != b.mbArtistId
        || a.mbAlbumArtistId != b.mbAlbumArtistId || a.mbReleaseGroupId != b.mbReleaseGroupId;
}

void readId3v2(TagLib::ID3v2::Tag *tag, TrackFields &f, bool includeCover)
{
    if (!tag)
        return;

    const auto frameText = [tag](const char *id) -> QString {
        const TagLib::ByteVector key(id, 4);
        const auto it = tag->frameListMap().find(key);
        if (it == tag->frameListMap().end() || it->second.isEmpty())
            return {};
        return fromTag(it->second.front()->toString());
    };

    f.title = frameText("TIT2");
    f.artist = frameText("TPE1");
    f.album = frameText("TALB");
    f.albumArtist = frameText("TPE2");
    f.composer = frameText("TCOM");
    f.genre = frameText("TCON").trimmed();
    if (auto *c = mainTextFrame<TagLib::ID3v2::CommentsFrame>(tag, "COMM"))
        f.comment = fromTag(c->text());
    if (auto *l = mainTextFrame<TagLib::ID3v2::UnsynchronizedLyricsFrame>(tag, "USLT"))
        f.lyrics = fromTag(l->text());
    QString date = frameText("TDRC");
    if (date.isEmpty())
        date = frameText("TYER");
    f.year = parseYear(date);
    parseNumberPair(frameText("TRCK"), f.track, f.trackTotal);
    parseNumberPair(frameText("TPOS"), f.disc, f.discTotal);

    if (includeCover) {
        if (auto *pic = mainPictureFrame(tag)) {
            f.cover = fromBV(pic->picture());
            f.coverMime = cleanCoverMime(fromTag(pic->mimeType()));
        }
    }

    readId3v2MbIds(tag, f);
}

// Sustituye el texto del comentario/letra que se muestra; al borrarlo se quitan
// todos salvo los tecnicos.
template <class FrameT>
void writeMainText(TagLib::ID3v2::Tag *tag, const char *id, const QString &value)
{
    if (value.isEmpty()) {
        const TagLib::ID3v2::FrameList frames = tag->frameList(id); // copia: se borra al recorrer
        for (TagLib::ID3v2::Frame *frame : frames) {
            auto *f = dynamic_cast<FrameT *>(frame);
            if (f && !isTechnicalDescription(fromTag(f->description())))
                tag->removeFrame(f, true);
        }
        return;
    }
    FrameT *frame = mainTextFrame<FrameT>(tag, id);
    if (!frame) {
        frame = new FrameT(TagLib::String::UTF16);
        frame->setLanguage("eng");
        tag->addFrame(frame);
    }
    frame->setTextEncoding(TagLib::String::UTF16);
    frame->setText(toTag(value));
}

// Escribe unicamente los campos que difieren de 'old' (lo que hay en el
// archivo), para no perder nada de lo que la aplicacion no edita.
void writeId3v2(TagLib::ID3v2::Tag *tag, const TrackFields &old, const TrackFields &f)
{
    using namespace TagLib;
    const String::Type enc = String::UTF16; // UTF-16 con BOM (valido en 2.3 y 2.4)

    const auto setText = [tag, enc](const char *id, const QString &value) {
        tag->removeFrames(id);
        if (value.isEmpty())
            return;
        auto *frame = new ID3v2::TextIdentificationFrame(id, enc);
        frame->setText(toTag(value));
        tag->addFrame(frame);
    };

    if (f.title != old.title) setText("TIT2", f.title);
    if (f.artist != old.artist) setText("TPE1", f.artist);
    if (f.album != old.album) setText("TALB", f.album);
    if (f.albumArtist != old.albumArtist) setText("TPE2", f.albumArtist);
    if (f.composer != old.composer) setText("TCOM", f.composer);
    if (f.genre != old.genre) setText("TCON", f.genre);
    if (f.year != old.year) {
        tag->removeFrames("TYER");
        tag->removeFrames("TDAT");
        // Al guardar como 2.3, TagLib convierte TDRC en TYER.
        setText("TDRC", f.year > 0 ? QString::number(f.year) : QString());
    }
    if (f.track != old.track || f.trackTotal != old.trackTotal)
        setText("TRCK", numberPairText(f.track, f.trackTotal));
    if (f.disc != old.disc || f.discTotal != old.discTotal)
        setText("TPOS", numberPairText(f.disc, f.discTotal));

    if (f.comment != old.comment)
        writeMainText<ID3v2::CommentsFrame>(tag, "COMM", f.comment);
    if (f.lyrics != old.lyrics)
        writeMainText<ID3v2::UnsynchronizedLyricsFrame>(tag, "USLT", f.lyrics);

    if (coverDiffers(old, f)) {
        if (f.cover.isEmpty()) {
            tag->removeFrames("APIC"); // "Quitar portada": sin imagenes
        } else {
            ID3v2::AttachedPictureFrame *frame = mainPictureFrame(tag);
            if (!frame) {
                frame = new ID3v2::AttachedPictureFrame();
                frame->setType(ID3v2::AttachedPictureFrame::FrontCover);
                tag->addFrame(frame);
            }
            frame->setMimeType(toTag(cleanCoverMime(f.coverMime)));
            frame->setPicture(toBV(f.cover));
        }
    }

    if (mbIdsDiffer(old, f))
        writeId3v2MbIds(tag, f);
}

// Mantiene al dia una etiqueta secundaria ya existente (ID3v1, APE, RIFF INFO)
// para que no contradiga a la principal.
void syncBasicTag(TagLib::Tag *tag, const TrackFields &old, const TrackFields &f, bool latin1Only)
{
    if (!tag)
        return;
    const auto text = [latin1Only](const QString &v) {
        if (latin1Only) {
            for (const QChar ch : v) {
                if (ch.unicode() > 0xFF)
                    return TagLib::String(); // no representable: mejor vacio que basura
            }
        }
        return toTag(v);
    };
    if (f.title != old.title) tag->setTitle(text(f.title));
    if (f.artist != old.artist) tag->setArtist(text(f.artist));
    if (f.album != old.album) tag->setAlbum(text(f.album));
    if (f.genre != old.genre) tag->setGenre(text(f.genre));
    if (f.comment != old.comment) tag->setComment(text(f.comment));
    if (f.year != old.year) tag->setYear(static_cast<unsigned int>(qMax(0, f.year)));
    if (f.track != old.track) tag->setTrack(static_cast<unsigned int>(qMax(0, f.track)));
}

// Se respeta ID3v2.4 si el archivo ya lo usaba; en otro caso se escribe 2.3.
TagLib::ID3v2::Version saveVersion(bool hadTag, const TagLib::ID3v2::Tag *tag)
{
    return hadTag && tag->header()->majorVersion() == 4 ? TagLib::ID3v2::v4 : TagLib::ID3v2::v3;
}

// ----------------------------------------------------------------------------
// Vorbis comments (FLAC, Ogg Vorbis, Opus)
// ----------------------------------------------------------------------------

QString xiphGet(TagLib::Ogg::XiphComment *tag, const char *key)
{
    if (!tag)
        return {};
    const QString want = QString::fromLatin1(key).toUpper();
    for (const auto &entry : tag->fieldListMap()) {
        if (fromTag(entry.first).toUpper() == want && !entry.second.isEmpty())
            return fromTag(entry.second.front());
    }
    return {};
}

void xiphSet(TagLib::Ogg::XiphComment *tag, const char *key, const QString &value)
{
    const QString want = QString::fromLatin1(key).toUpper();
    QStringList existing;
    for (const auto &entry : tag->fieldListMap()) {
        const QString k = fromTag(entry.first);
        if (k.toUpper() == want)
            existing << k;
    }
    for (const QString &k : existing)
        tag->removeFields(toTag(k));
    if (!value.isEmpty())
        tag->addField(TagLib::String(key, TagLib::String::Latin1), toTag(value));
}

void readXiph(TagLib::Ogg::XiphComment *tag, const TagLib::List<TagLib::FLAC::Picture *> &pictures,
              TrackFields &f, bool includeCover)
{
    if (!tag)
        return;
    f.title = xiphGet(tag, "TITLE");
    f.artist = xiphGet(tag, "ARTIST");
    f.album = xiphGet(tag, "ALBUM");
    f.albumArtist = xiphGet(tag, "ALBUMARTIST");
    if (f.albumArtist.isEmpty())
        f.albumArtist = xiphGet(tag, "ALBUM ARTIST");
    f.composer = xiphGet(tag, "COMPOSER");
    f.genre = xiphGet(tag, "GENRE");
    f.year = parseYear(xiphGet(tag, "DATE"));
    if (f.year == 0)
        f.year = parseYear(xiphGet(tag, "YEAR"));
    parseNumberPair(xiphGet(tag, "TRACKNUMBER"), f.track, f.trackTotal);
    const int trackTotal = parseFirstInt(xiphGet(tag, "TRACKTOTAL"));
    if (trackTotal > 0)
        f.trackTotal = trackTotal;
    else if (f.trackTotal == 0)
        f.trackTotal = parseFirstInt(xiphGet(tag, "TOTALTRACKS"));
    parseNumberPair(xiphGet(tag, "DISCNUMBER"), f.disc, f.discTotal);
    const int discTotal = parseFirstInt(xiphGet(tag, "DISCTOTAL"));
    if (discTotal > 0)
        f.discTotal = discTotal;
    else if (f.discTotal == 0)
        f.discTotal = parseFirstInt(xiphGet(tag, "TOTALDISCS"));
    f.comment = xiphGet(tag, "COMMENT");
    if (f.comment.isEmpty())
        f.comment = xiphGet(tag, "DESCRIPTION");
    f.lyrics = xiphGet(tag, "LYRICS");
    if (f.lyrics.isEmpty())
        f.lyrics = xiphGet(tag, "UNSYNCEDLYRICS");

    if (includeCover) {
        for (TagLib::FLAC::Picture *pic : pictures) {
            if (!pic || pic->data().isEmpty())
                continue;
            const bool front = (pic->type() == TagLib::FLAC::Picture::FrontCover);
            if (front || f.cover.isEmpty()) {
                f.cover = fromBV(pic->data());
                f.coverMime = cleanCoverMime(fromTag(pic->mimeType()));
            }
            if (front)
                break;
        }
    }

    f.mbRecordingId = xiphGet(tag, kMbIdXiphRecording);
    f.mbReleaseTrackId = xiphGet(tag, kMbIdXiphReleaseTrack);
    f.mbReleaseId = xiphGet(tag, kMbIdXiphRelease);
    f.mbArtistId = xiphGet(tag, kMbIdXiphArtist);
    f.mbAlbumArtistId = xiphGet(tag, kMbIdXiphAlbumArtist);
    f.mbReleaseGroupId = xiphGet(tag, kMbIdXiphReleaseGroup);
}

void writeXiph(TagLib::Ogg::XiphComment *tag, const TrackFields &old, const TrackFields &f)
{
    const auto number = [](int v) { return v > 0 ? QString::number(v) : QString(); };
    // Solo se tocan los campos que cambian: asi se conservan, por ejemplo, los
    // varios valores de ARTIST. Al cambiar uno se limpian sus claves
    // alternativas para no dejar valores contradictorios.
    if (f.title != old.title) xiphSet(tag, "TITLE", f.title);
    if (f.artist != old.artist) xiphSet(tag, "ARTIST", f.artist);
    if (f.album != old.album) xiphSet(tag, "ALBUM", f.album);
    if (f.albumArtist != old.albumArtist) {
        xiphSet(tag, "ALBUMARTIST", f.albumArtist);
        xiphSet(tag, "ALBUM ARTIST", QString());
    }
    if (f.composer != old.composer) xiphSet(tag, "COMPOSER", f.composer);
    if (f.genre != old.genre) xiphSet(tag, "GENRE", f.genre);
    if (f.year != old.year) {
        xiphSet(tag, "DATE", number(f.year));
        xiphSet(tag, "YEAR", QString());
    }
    if (f.track != old.track || f.trackTotal != old.trackTotal) {
        xiphSet(tag, "TRACKNUMBER", number(f.track));
        xiphSet(tag, "TRACKTOTAL", number(f.trackTotal));
        xiphSet(tag, "TOTALTRACKS", QString());
    }
    if (f.disc != old.disc || f.discTotal != old.discTotal) {
        xiphSet(tag, "DISCNUMBER", number(f.disc));
        xiphSet(tag, "DISCTOTAL", number(f.discTotal));
        xiphSet(tag, "TOTALDISCS", QString());
    }
    if (f.comment != old.comment) {
        // DESCRIPTION solo es el comentario cuando no hay COMMENT.
        const bool hadComment = !xiphGet(tag, "COMMENT").isEmpty();
        xiphSet(tag, "COMMENT", f.comment);
        if (!hadComment || f.comment.isEmpty())
            xiphSet(tag, "DESCRIPTION", QString());
    }
    if (f.lyrics != old.lyrics) {
        xiphSet(tag, "LYRICS", f.lyrics);
        xiphSet(tag, "UNSYNCEDLYRICS", QString());
    }
    if (mbIdsDiffer(old, f)) {
        xiphSet(tag, kMbIdXiphRecording, f.mbRecordingId);
        xiphSet(tag, kMbIdXiphReleaseTrack, f.mbReleaseTrackId);
        xiphSet(tag, kMbIdXiphRelease, f.mbReleaseId);
        xiphSet(tag, kMbIdXiphArtist, f.mbArtistId);
        xiphSet(tag, kMbIdXiphAlbumArtist, f.mbAlbumArtistId);
        xiphSet(tag, kMbIdXiphReleaseGroup, f.mbReleaseGroupId);
    }
}

TagLib::FLAC::Picture *makePicture(const TrackFields &f)
{
    auto *pic = new TagLib::FLAC::Picture();
    pic->setType(TagLib::FLAC::Picture::FrontCover);
    pic->setMimeType(toTag(cleanCoverMime(f.coverMime)));
    pic->setDescription({});
    pic->setData(toBV(f.cover));
    return pic;
}

// Sustituye los datos de la imagen que se muestra, conservando las demas.
// Devuelve false si no habia ninguna.
bool replaceMainPicture(const TagLib::List<TagLib::FLAC::Picture *> &pictures, const TrackFields &f)
{
    TagLib::FLAC::Picture *target = nullptr;
    for (TagLib::FLAC::Picture *pic : pictures) {
        if (!pic || pic->data().isEmpty())
            continue;
        if (pic->type() == TagLib::FLAC::Picture::FrontCover) {
            target = pic;
            break;
        }
        if (!target)
            target = pic;
    }
    if (!target)
        return false;
    target->setMimeType(toTag(cleanCoverMime(f.coverMime)));
    target->setData(toBV(f.cover));
    target->setWidth(0);
    target->setHeight(0);
    target->setColorDepth(0);
    target->setNumColors(0);
    return true;
}

// Portada de Ogg Vorbis y Opus (va dentro del bloque de comentarios).
void writeOggCover(TagLib::Ogg::XiphComment *tag, const TrackFields &old, const TrackFields &f)
{
    if (!coverDiffers(old, f))
        return;
    if (f.cover.isEmpty())
        tag->removeAllPictures();
    else if (!replaceMainPicture(tag->pictureList(), f))
        tag->addPicture(makePicture(f));
}

// ----------------------------------------------------------------------------
// MP4 / M4A
// ----------------------------------------------------------------------------

const char *const kMp4Title = "\xA9" "nam";
const char *const kMp4Artist = "\xA9" "ART";
const char *const kMp4Album = "\xA9" "alb";
const char *const kMp4Comment = "\xA9" "cmt";
const char *const kMp4Genre = "\xA9" "gen";
const char *const kMp4Day = "\xA9" "day";
const char *const kMp4Composer = "\xA9" "wrt";
const char *const kMp4Lyrics = "\xA9" "lyr";

TagLib::String mp4Key(const char *latin1)
{
    return TagLib::String(latin1, TagLib::String::Latin1);
}

QString mp4Get(TagLib::MP4::Tag *tag, const char *key)
{
    const TagLib::String k = mp4Key(key);
    if (!tag->contains(k))
        return {};
    const TagLib::MP4::Item item = tag->item(k);
    if (item.type() != TagLib::MP4::Item::Type::StringList)
        return {};
    const TagLib::StringList list = item.toStringList();
    return list.isEmpty() ? QString() : fromTag(list.front());
}

void readMp4(TagLib::MP4::Tag *tag, TrackFields &f, bool includeCover)
{
    if (!tag)
        return;
    f.title = mp4Get(tag, kMp4Title);
    f.artist = mp4Get(tag, kMp4Artist);
    f.album = mp4Get(tag, kMp4Album);
    f.albumArtist = mp4Get(tag, "aART");
    f.composer = mp4Get(tag, kMp4Composer);
    f.genre = mp4Get(tag, kMp4Genre);
    f.comment = mp4Get(tag, kMp4Comment);
    f.lyrics = mp4Get(tag, kMp4Lyrics);
    f.year = parseYear(mp4Get(tag, kMp4Day));

    if (tag->contains("trkn")) {
        const TagLib::MP4::Item item = tag->item("trkn");
        if (item.type() == TagLib::MP4::Item::Type::IntPair) {
            const auto pair = item.toIntPair();
            f.track = pair.first;
            f.trackTotal = pair.second;
        }
    }
    if (tag->contains("disk")) {
        const TagLib::MP4::Item item = tag->item("disk");
        if (item.type() == TagLib::MP4::Item::Type::IntPair) {
            const auto pair = item.toIntPair();
            f.disc = pair.first;
            f.discTotal = pair.second;
        }
    }
    if (includeCover && tag->contains("covr")) {
        const TagLib::MP4::Item item = tag->item("covr");
        if (item.type() == TagLib::MP4::Item::Type::CoverArtList) {
            const TagLib::MP4::CoverArtList list = item.toCoverArtList();
            if (!list.isEmpty()) {
                const TagLib::MP4::CoverArt &art = list.front();
                f.cover = fromBV(art.data());
                f.coverMime = (art.format() == TagLib::MP4::CoverArt::PNG)
                                  ? QStringLiteral("image/png")
                                  : QStringLiteral("image/jpeg");
            }
        }
    }

    f.mbRecordingId = mp4Get(tag, kMbIdMp4Recording);
    f.mbReleaseTrackId = mp4Get(tag, kMbIdMp4ReleaseTrack);
    f.mbReleaseId = mp4Get(tag, kMbIdMp4Release);
    f.mbArtistId = mp4Get(tag, kMbIdMp4Artist);
    f.mbAlbumArtistId = mp4Get(tag, kMbIdMp4AlbumArtist);
    f.mbReleaseGroupId = mp4Get(tag, kMbIdMp4ReleaseGroup);
}

bool isPng(const QByteArray &data)
{
    return data.size() >= 8 && static_cast<uchar>(data[0]) == 0x89
        && data[1] == 'P' && data[2] == 'N' && data[3] == 'G';
}

void writeMp4(TagLib::MP4::Tag *tag, const TrackFields &old, const TrackFields &f)
{
    using namespace TagLib;

    const auto setStr = [tag](const char *key, const QString &value) {
        const String k = mp4Key(key);
        if (value.isEmpty())
            tag->removeItem(k);
        else
            tag->setItem(k, MP4::Item(StringList(toTag(value))));
    };

    // Solo se tocan los atomos cuyo campo cambia.
    if (f.title != old.title) setStr(kMp4Title, f.title);
    if (f.artist != old.artist) setStr(kMp4Artist, f.artist);
    if (f.album != old.album) setStr(kMp4Album, f.album);
    if (f.albumArtist != old.albumArtist) setStr("aART", f.albumArtist);
    if (f.composer != old.composer) setStr(kMp4Composer, f.composer);
    if (f.genre != old.genre) setStr(kMp4Genre, f.genre);
    if (f.comment != old.comment) setStr(kMp4Comment, f.comment);
    if (f.lyrics != old.lyrics) setStr(kMp4Lyrics, f.lyrics);
    if (f.year != old.year) setStr(kMp4Day, f.year > 0 ? QString::number(f.year) : QString());

    if (f.track != old.track || f.trackTotal != old.trackTotal) {
        if (f.track > 0 || f.trackTotal > 0)
            tag->setItem("trkn", MP4::Item(f.track, f.trackTotal));
        else
            tag->removeItem("trkn");
    }

    if (f.disc != old.disc || f.discTotal != old.discTotal) {
        if (f.disc > 0 || f.discTotal > 0)
            tag->setItem("disk", MP4::Item(f.disc, f.discTotal));
        else
            tag->removeItem("disk");
    }

    if (coverDiffers(old, f)) {
        if (f.cover.isEmpty()) {
            tag->removeItem("covr");
        } else {
            MP4::CoverArtList list;
            const MP4::CoverArt::Format format = isPng(f.cover) ? MP4::CoverArt::PNG : MP4::CoverArt::JPEG;
            list.append(MP4::CoverArt(format, toBV(f.cover)));
            // Se sustituye la primera imagen; las demas se conservan.
            const MP4::CoverArtList previous = tag->item("covr").toCoverArtList();
            bool first = true;
            for (const MP4::CoverArt &art : previous) {
                if (!first)
                    list.append(art);
                first = false;
            }
            tag->setItem("covr", MP4::Item(list));
        }
    }

    // Identificadores de MusicBrainz como atomos libres (compatibles con Picard).
    if (mbIdsDiffer(old, f)) {
        setStr(kMbIdMp4Recording, f.mbRecordingId);
        setStr(kMbIdMp4ReleaseTrack, f.mbReleaseTrackId);
        setStr(kMbIdMp4Release, f.mbReleaseId);
        setStr(kMbIdMp4Artist, f.mbArtistId);
        setStr(kMbIdMp4AlbumArtist, f.mbAlbumArtistId);
        setStr(kMbIdMp4ReleaseGroup, f.mbReleaseGroupId);
    }
}

// ----------------------------------------------------------------------------
// Utilidades
// ----------------------------------------------------------------------------

bool fail(QString *error, const QString &message)
{
    if (error)
        *error = message;
    return false;
}

} // namespace

namespace TagIO {

QStringList supportedExtensions()
{
    return { QStringLiteral("mp3"), QStringLiteral("flac"), QStringLiteral("wav"),
             QStringLiteral("ogg"), QStringLiteral("opus"), QStringLiteral("m4a"),
             QStringLiteral("mp4") };
}

bool isSupportedExtension(const QString &suffix)
{
    return supportedExtensions().contains(suffix.toLower());
}

bool read(const QString &path, const QString &suffix, TrackFields *out, QString *error, int *durationMs,
          bool includeCover)
{
    if (!out)
        return fail(error, QStringLiteral("Destino de lectura nulo."));
    *out = TrackFields();
    if (durationMs)
        *durationMs = 0;
    const QString ext = suffix.toLower();
    if (!QFileInfo::exists(path))
        return fail(error, QStringLiteral("El archivo no existe."));

    const auto setDuration = [durationMs](const TagLib::AudioProperties *props) {
        if (durationMs && props)
            *durationMs = static_cast<int>(props->lengthInMilliseconds());
    };

    try {
        if (ext == QLatin1String("mp3")) {
            TagLib::MPEG::File file(MM_FILE_ARG(path));
            if (!file.isValid())
                return fail(error, QStringLiteral("No es un MP3 válido."));
            readId3v2(file.ID3v2Tag(), *out, includeCover);
            setDuration(file.audioProperties());
        } else if (ext == QLatin1String("flac")) {
            TagLib::FLAC::File file(MM_FILE_ARG(path));
            if (!file.isValid())
                return fail(error, QStringLiteral("No es un FLAC válido."));
            const TagLib::List<TagLib::FLAC::Picture *> noPictures;
            readXiph(file.xiphComment(), includeCover ? file.pictureList() : noPictures, *out, includeCover);
            setDuration(file.audioProperties());
        } else if (ext == QLatin1String("ogg")) {
            TagLib::Ogg::Vorbis::File file(MM_FILE_ARG(path));
            if (!file.isValid())
                return fail(error, QStringLiteral("No es un Ogg Vorbis válido."));
            TagLib::Ogg::XiphComment *tag = file.tag();
            const TagLib::List<TagLib::FLAC::Picture *> pics =
                (includeCover && tag) ? tag->pictureList() : TagLib::List<TagLib::FLAC::Picture *>();
            readXiph(tag, pics, *out, includeCover);
            setDuration(file.audioProperties());
        } else if (ext == QLatin1String("opus")) {
            TagLib::Ogg::Opus::File file(MM_FILE_ARG(path));
            if (!file.isValid())
                return fail(error, QStringLiteral("No es un Opus válido."));
            TagLib::Ogg::XiphComment *tag = file.tag();
            const TagLib::List<TagLib::FLAC::Picture *> pics =
                (includeCover && tag) ? tag->pictureList() : TagLib::List<TagLib::FLAC::Picture *>();
            readXiph(tag, pics, *out, includeCover);
            setDuration(file.audioProperties());
        } else if (ext == QLatin1String("m4a") || ext == QLatin1String("mp4")) {
            TagLib::MP4::File file(MM_FILE_ARG(path));
            if (!file.isValid())
                return fail(error, QStringLiteral("No es un M4A/MP4 válido."));
            readMp4(file.tag(), *out, includeCover);
            setDuration(file.audioProperties());
        } else if (ext == QLatin1String("wav")) {
            TagLib::RIFF::WAV::File file(MM_FILE_ARG(path));
            if (!file.isValid())
                return fail(error, QStringLiteral("No es un WAV válido."));
            readId3v2(file.ID3v2Tag(), *out, includeCover);
            setDuration(file.audioProperties());
        } else {
            return fail(error, QStringLiteral("Formato no soportado: .%1").arg(ext));
        }
    } catch (const std::exception &e) {
        return fail(error, QStringLiteral("Error al leer etiquetas: %1").arg(QString::fromUtf8(e.what())));
    } catch (...) {
        return fail(error, QStringLiteral("Error desconocido al leer etiquetas."));
    }
    return true;
}

bool readCover(const QString &path, const QString &suffix, QByteArray *outData, QString *outMime,
               QString *error)
{
    if (outData)
        outData->clear();
    if (outMime)
        outMime->clear();
    TrackFields fields;
    if (!read(path, suffix, &fields, error, nullptr, true))
        return false;
    if (outData)
        *outData = fields.cover;
    if (outMime)
        *outMime = fields.coverMime;
    return true;
}

bool write(const QString &path, const QString &suffix, const TrackFields &fields, QString *error)
{
    const QString ext = suffix.toLower();
    if (!QFileInfo::exists(path))
        return fail(error, QStringLiteral("El archivo no existe."));

    // Lo que hay ahora en el archivo: solo se escribira lo que difiera.
    TrackFields old;
    if (!read(path, suffix, &old, error, nullptr, true))
        return false;

    try {
        if (ext == QLatin1String("mp3")) {
            TagLib::MPEG::File file(MM_FILE_ARG(path));
            if (!file.isValid())
                return fail(error, QStringLiteral("No es un MP3 válido."));
            const bool hadId3v2 = file.hasID3v2Tag();
            TagLib::ID3v2::Tag *tag = file.ID3v2Tag(true);
            if (!tag)
                return fail(error, QStringLiteral("No se pudo crear la etiqueta ID3v2."));
            const TagLib::ID3v2::Version version = saveVersion(hadId3v2, tag);
            writeId3v2(tag, old, fields);
            int tags = TagLib::MPEG::File::ID3v2;
            if (file.hasID3v1Tag()) {
                syncBasicTag(file.ID3v1Tag(), old, fields, true);
                tags |= TagLib::MPEG::File::ID3v1;
            }
            if (file.hasAPETag()) {
                syncBasicTag(file.APETag(), old, fields, false);
                tags |= TagLib::MPEG::File::APE;
            }
            if (!file.save(tags, TagLib::File::StripNone, version, TagLib::File::DoNotDuplicate))
                return fail(error, QStringLiteral("TagLib no pudo guardar el MP3."));
        } else if (ext == QLatin1String("flac")) {
            TagLib::FLAC::File file(MM_FILE_ARG(path));
            if (!file.isValid())
                return fail(error, QStringLiteral("No es un FLAC válido."));
            TagLib::Ogg::XiphComment *tag = file.xiphComment(true);
            if (!tag)
                return fail(error, QStringLiteral("No se pudo crear el bloque de comentarios."));
            writeXiph(tag, old, fields);
            if (coverDiffers(old, fields)) {
                if (fields.cover.isEmpty())
                    file.removePictures();
                else if (!replaceMainPicture(file.pictureList(), fields))
                    file.addPicture(makePicture(fields));
            }
            if (!file.save())
                return fail(error, QStringLiteral("TagLib no pudo guardar el FLAC."));
        } else if (ext == QLatin1String("ogg")) {
            TagLib::Ogg::Vorbis::File file(MM_FILE_ARG(path));
            if (!file.isValid())
                return fail(error, QStringLiteral("No es un Ogg Vorbis válido."));
            TagLib::Ogg::XiphComment *tag = file.tag();
            if (!tag)
                return fail(error, QStringLiteral("El Ogg no tiene bloque de comentarios."));
            writeXiph(tag, old, fields);
            writeOggCover(tag, old, fields);
            if (!file.save())
                return fail(error, QStringLiteral("TagLib no pudo guardar el Ogg."));
        } else if (ext == QLatin1String("opus")) {
            TagLib::Ogg::Opus::File file(MM_FILE_ARG(path));
            if (!file.isValid())
                return fail(error, QStringLiteral("No es un Opus válido."));
            TagLib::Ogg::XiphComment *tag = file.tag();
            if (!tag)
                return fail(error, QStringLiteral("El Opus no tiene bloque de comentarios."));
            writeXiph(tag, old, fields);
            writeOggCover(tag, old, fields);
            if (!file.save())
                return fail(error, QStringLiteral("TagLib no pudo guardar el Opus."));
        } else if (ext == QLatin1String("m4a") || ext == QLatin1String("mp4")) {
            TagLib::MP4::File file(MM_FILE_ARG(path));
            if (!file.isValid())
                return fail(error, QStringLiteral("No es un M4A/MP4 válido."));
            TagLib::MP4::Tag *tag = file.tag();
            if (!tag)
                return fail(error, QStringLiteral("El MP4 no tiene etiqueta."));
            writeMp4(tag, old, fields);
            if (!file.save())
                return fail(error, QStringLiteral("TagLib no pudo guardar el M4A."));
        } else if (ext == QLatin1String("wav")) {
            TagLib::RIFF::WAV::File file(MM_FILE_ARG(path));
            if (!file.isValid())
                return fail(error, QStringLiteral("No es un WAV válido."));
            const bool hadId3v2 = file.hasID3v2Tag();
            TagLib::ID3v2::Tag *tag = file.ID3v2Tag();
            if (!tag)
                return fail(error, QStringLiteral("No se pudo preparar la etiqueta ID3v2 del WAV."));
            const TagLib::ID3v2::Version version = saveVersion(hadId3v2, tag);
            writeId3v2(tag, old, fields);
            auto tags = TagLib::RIFF::WAV::File::ID3v2;
            if (file.hasInfoTag()) {
                syncBasicTag(file.InfoTag(), old, fields, false);
                tags = TagLib::RIFF::WAV::File::AllTags;
            }
            if (!file.save(tags, TagLib::File::StripNone, version))
                return fail(error, QStringLiteral("TagLib no pudo guardar el WAV."));
        } else {
            return fail(error, QStringLiteral("Formato no soportado: .%1").arg(ext));
        }
    } catch (const std::exception &e) {
        return fail(error, QStringLiteral("Error al escribir etiquetas: %1").arg(QString::fromUtf8(e.what())));
    } catch (...) {
        return fail(error, QStringLiteral("Error desconocido al escribir etiquetas."));
    }
    return true;
}

namespace {

struct Picture {
    TagLib::ByteVector data;
    QString mime;
    int type = 0; // tipos de imagen de ID3v2 / FLAC
};

struct Extras {
    TagLib::StringList artist, albumArtist, composer, genre;
    QList<Picture> pictures;  // todas
    int mainPicture = -1;     // la que la aplicacion muestra como portada
};

void addPictureTo(Extras &e, const TagLib::ByteVector &data, const QString &mime, int type)
{
    if (data.isEmpty())
        return;
    const int frontCover = static_cast<int>(TagLib::FLAC::Picture::FrontCover);
    if (e.mainPicture < 0 || (type == frontCover && e.pictures.at(e.mainPicture).type != frontCover))
        e.mainPicture = static_cast<int>(e.pictures.size());
    e.pictures.append({ data, cleanCoverMime(mime), type });
}

void extrasFromId3v2(TagLib::ID3v2::Tag *tag, Extras &e)
{
    const auto values = [tag](const char *id) {
        for (TagLib::ID3v2::Frame *frame : tag->frameList(id)) {
            if (auto *t = dynamic_cast<TagLib::ID3v2::TextIdentificationFrame *>(frame))
                return t->fieldList();
        }
        return TagLib::StringList();
    };
    e.artist = values("TPE1");
    e.albumArtist = values("TPE2");
    e.composer = values("TCOM");
    e.genre = values("TCON");
    for (TagLib::ID3v2::Frame *frame : tag->frameList("APIC")) {
        if (auto *p = dynamic_cast<TagLib::ID3v2::AttachedPictureFrame *>(frame))
            addPictureTo(e, p->picture(), fromTag(p->mimeType()), static_cast<int>(p->type()));
    }
}

void extrasFromXiph(TagLib::Ogg::XiphComment *tag,
                    const TagLib::List<TagLib::FLAC::Picture *> &pictures, Extras &e)
{
    if (tag) {
        const auto &map = tag->fieldListMap();
        const auto values = [&map](const char *key) {
            return map.contains(key) ? map[key] : TagLib::StringList();
        };
        e.artist = values("ARTIST");
        e.albumArtist = values("ALBUMARTIST");
        e.composer = values("COMPOSER");
        e.genre = values("GENRE");
    }
    for (TagLib::FLAC::Picture *p : pictures) {
        if (p)
            addPictureTo(e, p->data(), fromTag(p->mimeType()), static_cast<int>(p->type()));
    }
}

void extrasFromMp4(TagLib::MP4::Tag *tag, Extras &e)
{
    if (!tag)
        return;
    const auto values = [tag](const char *key) {
        return tag->contains(key) ? tag->item(key).toStringList() : TagLib::StringList();
    };
    e.artist = values(kMp4Artist);
    e.albumArtist = values("aART");
    e.composer = values(kMp4Composer);
    e.genre = values(kMp4Genre);
    // MP4 no tiene tipos de imagen: la primera es la portada.
    for (const TagLib::MP4::CoverArt &art : tag->item("covr").toCoverArtList()) {
        addPictureTo(e, art.data(),
                     art.format() == TagLib::MP4::CoverArt::PNG ? QStringLiteral("image/png")
                                                                : QStringLiteral("image/jpeg"),
                     e.pictures.isEmpty() ? static_cast<int>(TagLib::FLAC::Picture::FrontCover)
                                          : static_cast<int>(TagLib::FLAC::Picture::Other));
    }
}

bool readExtras(const QString &path, const QString &ext, Extras &e)
{
    if (ext == QLatin1String("mp3")) {
        TagLib::MPEG::File file(MM_FILE_ARG(path));
        if (file.isValid() && file.hasID3v2Tag())
            extrasFromId3v2(file.ID3v2Tag(), e);
        return file.isValid();
    }
    if (ext == QLatin1String("wav")) {
        TagLib::RIFF::WAV::File file(MM_FILE_ARG(path));
        if (file.isValid() && file.hasID3v2Tag())
            extrasFromId3v2(file.ID3v2Tag(), e);
        return file.isValid();
    }
    if (ext == QLatin1String("flac")) {
        TagLib::FLAC::File file(MM_FILE_ARG(path));
        if (file.isValid())
            extrasFromXiph(file.xiphComment(), file.pictureList(), e);
        return file.isValid();
    }
    if (ext == QLatin1String("ogg")) {
        TagLib::Ogg::Vorbis::File file(MM_FILE_ARG(path));
        if (file.isValid() && file.tag())
            extrasFromXiph(file.tag(), file.tag()->pictureList(), e);
        return file.isValid();
    }
    if (ext == QLatin1String("opus")) {
        TagLib::Ogg::Opus::File file(MM_FILE_ARG(path));
        if (file.isValid() && file.tag())
            extrasFromXiph(file.tag(), file.tag()->pictureList(), e);
        return file.isValid();
    }
    if (ext == QLatin1String("m4a") || ext == QLatin1String("mp4")) {
        TagLib::MP4::File file(MM_FILE_ARG(path));
        if (file.isValid())
            extrasFromMp4(file.tag(), e);
        return file.isValid();
    }
    return false;
}

TagLib::FLAC::Picture *flacPicture(const Picture &p)
{
    auto *pic = new TagLib::FLAC::Picture;
    pic->setType(static_cast<TagLib::FLAC::Picture::Type>(p.type));
    pic->setMimeType(toTag(p.mime));
    pic->setData(p.data);
    return pic;
}

void extrasToId3v2(TagLib::ID3v2::Tag *tag, const Extras &e)
{
    const auto set = [tag](const char *id, const TagLib::StringList &values) {
        if (values.size() < 2)
            return;
        tag->removeFrames(id);
        auto *frame = new TagLib::ID3v2::TextIdentificationFrame(id, TagLib::String::UTF16);
        frame->setText(values);
        tag->addFrame(frame);
    };
    set("TPE1", e.artist);
    set("TPE2", e.albumArtist);
    set("TCOM", e.composer);
    set("TCON", e.genre);
    for (const Picture &p : e.pictures) {
        auto *frame = new TagLib::ID3v2::AttachedPictureFrame;
        frame->setType(static_cast<TagLib::ID3v2::AttachedPictureFrame::Type>(p.type));
        frame->setMimeType(toTag(p.mime));
        // Dos APIC no pueden compartir descripcion.
        frame->setDescription(toTag(QString::number(tag->frameList("APIC").size())));
        frame->setPicture(p.data);
        tag->addFrame(frame);
    }
}

void extrasToXiph(TagLib::Ogg::XiphComment *tag, const Extras &e)
{
    const auto set = [tag](const char *key, const TagLib::StringList &values) {
        if (values.size() < 2)
            return;
        tag->removeFields(key);
        for (const TagLib::String &v : values)
            tag->addField(key, v, false);
    };
    set("ARTIST", e.artist);
    set("ALBUMARTIST", e.albumArtist);
    set("COMPOSER", e.composer);
    set("GENRE", e.genre);
}

void extrasToMp4(TagLib::MP4::Tag *tag, const Extras &e)
{
    const auto set = [tag](const char *key, const TagLib::StringList &values) {
        if (values.size() >= 2)
            tag->setItem(key, TagLib::MP4::Item(values));
    };
    set(kMp4Artist, e.artist);
    set("aART", e.albumArtist);
    set(kMp4Composer, e.composer);
    set(kMp4Genre, e.genre);
    if (!e.pictures.isEmpty()) {
        TagLib::MP4::CoverArtList list = tag->item("covr").toCoverArtList();
        for (const Picture &p : e.pictures) {
            const bool png = p.mime == QLatin1String("image/png");
            list.append(TagLib::MP4::CoverArt(png ? TagLib::MP4::CoverArt::PNG
                                                  : TagLib::MP4::CoverArt::JPEG, p.data));
        }
        tag->setItem("covr", TagLib::MP4::Item(list));
    }
}

bool writeExtras(const QString &path, const QString &ext, const Extras &e)
{
    if (ext == QLatin1String("mp3")) {
        TagLib::MPEG::File file(MM_FILE_ARG(path));
        if (!file.isValid())
            return false;
        extrasToId3v2(file.ID3v2Tag(true), e);
        return file.save(TagLib::MPEG::File::ID3v2, TagLib::File::StripNone, TagLib::ID3v2::v3,
                         TagLib::File::DoNotDuplicate);
    }
    if (ext == QLatin1String("wav")) {
        TagLib::RIFF::WAV::File file(MM_FILE_ARG(path));
        if (!file.isValid())
            return false;
        extrasToId3v2(file.ID3v2Tag(), e);
        return file.save(TagLib::RIFF::WAV::File::ID3v2, TagLib::File::StripNone, TagLib::ID3v2::v3);
    }
    if (ext == QLatin1String("flac")) {
        TagLib::FLAC::File file(MM_FILE_ARG(path));
        if (!file.isValid())
            return false;
        extrasToXiph(file.xiphComment(true), e);
        for (const Picture &p : e.pictures)
            file.addPicture(flacPicture(p));
        return file.save();
    }
    const auto ogg = [&e](auto &file) {
        if (!file.isValid() || !file.tag())
            return false;
        extrasToXiph(file.tag(), e);
        for (const Picture &p : e.pictures)
            file.tag()->addPicture(flacPicture(p));
        return file.save();
    };
    if (ext == QLatin1String("ogg")) {
        TagLib::Ogg::Vorbis::File file(MM_FILE_ARG(path));
        return ogg(file);
    }
    if (ext == QLatin1String("opus")) {
        TagLib::Ogg::Opus::File file(MM_FILE_ARG(path));
        return ogg(file);
    }
    if (ext == QLatin1String("m4a")) {
        TagLib::MP4::File file(MM_FILE_ARG(path));
        if (!file.isValid() || !file.tag())
            return false;
        extrasToMp4(file.tag(), e);
        return file.save();
    }
    return false;
}

} // namespace

bool copyExtras(const QString &sourcePath, const QString &sourceSuffix, const QString &destPath,
                const QString &destSuffix, const TrackFields &fields, QString *error)
{
    TrackFields source;
    if (!read(sourcePath, sourceSuffix, &source, error, nullptr, true))
        return false;
    try {
        Extras e;
        if (!readExtras(sourcePath, sourceSuffix.toLower(), e))
            return fail(error, QStringLiteral("No se pudieron leer las etiquetas adicionales."));

        // Un campo editado en la aplicacion manda sobre los valores del origen.
        // Salvo que solo cambie como se escribe el autor (normalizacion): entonces
        // se conservan los demas valores.
        const auto keepNames = [](const QString &now, const QString &before, TagLib::StringList &values) {
            if (now == before)
                return;
            if (values.size() > 1 && ArtistNormalizer::sameNames(now, before))
                values.front() = TagLib::String(now.toUtf8().constData(), TagLib::String::UTF8);
            else
                values.clear();
        };
        keepNames(fields.artist, source.artist, e.artist);
        keepNames(fields.albumArtist, source.albumArtist, e.albumArtist);
        keepNames(fields.composer, source.composer, e.composer);
        if (fields.genre != source.genre) e.genre.clear();

        // La portada principal ya la escribio write(); sin portada no se copia nada.
        if (fields.cover.isEmpty())
            e.pictures.clear();
        else if (e.mainPicture >= 0)
            e.pictures.removeAt(e.mainPicture);

        if (e.pictures.isEmpty() && e.artist.size() < 2 && e.albumArtist.size() < 2
            && e.composer.size() < 2 && e.genre.size() < 2)
            return true;
        if (!writeExtras(destPath, destSuffix.toLower(), e))
            return fail(error, QStringLiteral("No se pudieron copiar las etiquetas adicionales."));
    } catch (...) {
        return fail(error, QStringLiteral("Error al copiar las etiquetas adicionales."));
    }
    return true;
}

} // namespace TagIO
