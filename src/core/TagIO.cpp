#include "core/TagIO.h"

#include <QFile>
#include <QFileInfo>

#include <taglib/tfile.h>
#include <taglib/audioproperties.h>
#include <taglib/tstring.h>
#include <taglib/tstringlist.h>
#include <taglib/tbytevector.h>
#include <taglib/tiostream.h>
#include <taglib/mpegfile.h>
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
#define MM_FILE_ARG(path) TagLib::FileName(reinterpret_cast<const wchar_t *>((path).utf16()))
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
    f.comment = frameText("COMM");
    f.lyrics = frameText("USLT");
    QString date = frameText("TDRC");
    if (date.isEmpty())
        date = frameText("TYER");
    f.year = parseYear(date);
    parseNumberPair(frameText("TRCK"), f.track, f.trackTotal);
    parseNumberPair(frameText("TPOS"), f.disc, f.discTotal);

    if (includeCover) {
        const auto apicIt = tag->frameListMap().find(TagLib::ByteVector("APIC", 4));
        if (apicIt != tag->frameListMap().end()) {
            for (TagLib::ID3v2::Frame *frame : apicIt->second) {
                auto *pic = dynamic_cast<TagLib::ID3v2::AttachedPictureFrame *>(frame);
                if (!pic || pic->picture().isEmpty())
                    continue;
                const bool front = (pic->type() == TagLib::ID3v2::AttachedPictureFrame::FrontCover);
                if (front || f.cover.isEmpty()) {
                    f.cover = fromBV(pic->picture());
                    f.coverMime = cleanCoverMime(fromTag(pic->mimeType()));
                }
                if (front)
                    break;
            }
        }
    }

    readId3v2MbIds(tag, f);
}

void writeId3v2(TagLib::ID3v2::Tag *tag, const TrackFields &f)
{
    using namespace TagLib;
    const String::Type enc = String::UTF16; // ID3v2.3: UTF-16 con BOM

    const auto setText = [tag, enc](const char *id, const QString &value) {
        tag->removeFrames(id);
        if (value.isEmpty())
            return;
        auto *frame = new ID3v2::TextIdentificationFrame(id, enc);
        frame->setText(toTag(value));
        tag->addFrame(frame);
    };

    setText("TIT2", f.title);
    setText("TPE1", f.artist);
    setText("TALB", f.album);
    setText("TPE2", f.albumArtist);
    setText("TCOM", f.composer);
    setText("TCON", f.genre);
    setText("TYER", f.year > 0 ? QString::number(f.year) : QString());
    setText("TRCK", numberPairText(f.track, f.trackTotal));
    setText("TPOS", numberPairText(f.disc, f.discTotal));

    tag->removeFrames("COMM");
    if (!f.comment.isEmpty()) {
        auto *frame = new ID3v2::CommentsFrame(enc);
        frame->setLanguage("eng");
        frame->setDescription({});
        frame->setText(toTag(f.comment));
        tag->addFrame(frame);
    }

    tag->removeFrames("USLT");
    if (!f.lyrics.isEmpty()) {
        auto *frame = new ID3v2::UnsynchronizedLyricsFrame(enc);
        frame->setLanguage("eng");
        frame->setDescription({});
        frame->setText(toTag(f.lyrics));
        tag->addFrame(frame);
    }

    tag->removeFrames("APIC");
    if (!f.cover.isEmpty()) {
        auto *frame = new ID3v2::AttachedPictureFrame();
        frame->setMimeType(toTag(cleanCoverMime(f.coverMime)));
        frame->setType(ID3v2::AttachedPictureFrame::FrontCover);
        frame->setDescription({});
        frame->setPicture(toBV(f.cover));
        tag->addFrame(frame);
    }

    writeId3v2MbIds(tag, f);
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

void writeXiph(TagLib::Ogg::XiphComment *tag, const TrackFields &f)
{
    xiphSet(tag, "TITLE", f.title);
    xiphSet(tag, "ARTIST", f.artist);
    xiphSet(tag, "ALBUM", f.album);
    xiphSet(tag, "ALBUMARTIST", f.albumArtist);
    xiphSet(tag, "COMPOSER", f.composer);
    xiphSet(tag, "GENRE", f.genre);
    xiphSet(tag, "DATE", f.year > 0 ? QString::number(f.year) : QString());
    xiphSet(tag, "TRACKNUMBER", f.track > 0 ? QString::number(f.track) : QString());
    xiphSet(tag, "TRACKTOTAL", f.trackTotal > 0 ? QString::number(f.trackTotal) : QString());
    xiphSet(tag, "DISCNUMBER", f.disc > 0 ? QString::number(f.disc) : QString());
    xiphSet(tag, "DISCTOTAL", f.discTotal > 0 ? QString::number(f.discTotal) : QString());
    xiphSet(tag, "COMMENT", f.comment);
    xiphSet(tag, "LYRICS", f.lyrics);
    // Las claves alternativas que se leen en lectura se limpian para no dejar
    // valores contradictorios.
    xiphSet(tag, "TOTALTRACKS", QString());
    xiphSet(tag, "TOTALDISCS", QString());
    xiphSet(tag, "DESCRIPTION", QString());
    xiphSet(tag, "UNSYNCEDLYRICS", QString());
    xiphSet(tag, "YEAR", QString());

    xiphSet(tag, kMbIdXiphRecording, f.mbRecordingId);
    xiphSet(tag, kMbIdXiphReleaseTrack, f.mbReleaseTrackId);
    xiphSet(tag, kMbIdXiphRelease, f.mbReleaseId);
    xiphSet(tag, kMbIdXiphArtist, f.mbArtistId);
    xiphSet(tag, kMbIdXiphAlbumArtist, f.mbAlbumArtistId);
    xiphSet(tag, kMbIdXiphReleaseGroup, f.mbReleaseGroupId);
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

void writeMp4(TagLib::MP4::Tag *tag, const TrackFields &f)
{
    using namespace TagLib;

    const auto setStr = [tag](const char *key, const QString &value) {
        const String k = mp4Key(key);
        if (value.isEmpty())
            tag->removeItem(k);
        else
            tag->setItem(k, MP4::Item(StringList(toTag(value))));
    };

    setStr(kMp4Title, f.title);
    setStr(kMp4Artist, f.artist);
    setStr(kMp4Album, f.album);
    setStr("aART", f.albumArtist);
    setStr(kMp4Composer, f.composer);
    setStr(kMp4Genre, f.genre);
    setStr(kMp4Comment, f.comment);
    setStr(kMp4Lyrics, f.lyrics);
    setStr(kMp4Day, f.year > 0 ? QString::number(f.year) : QString());

    if (f.track > 0 || f.trackTotal > 0)
        tag->setItem("trkn", MP4::Item(f.track, f.trackTotal));
    else
        tag->removeItem("trkn");

    if (f.disc > 0 || f.discTotal > 0)
        tag->setItem("disk", MP4::Item(f.disc, f.discTotal));
    else
        tag->removeItem("disk");

    if (f.cover.isEmpty()) {
        tag->removeItem("covr");
    } else {
        MP4::CoverArtList list;
        const MP4::CoverArt::Format format = isPng(f.cover) ? MP4::CoverArt::PNG : MP4::CoverArt::JPEG;
        list.append(MP4::CoverArt(format, toBV(f.cover)));
        tag->setItem("covr", MP4::Item(list));
    }

    // Identificadores de MusicBrainz como atomos libres (compatibles con Picard).
    setStr(kMbIdMp4Recording, f.mbRecordingId);
    setStr(kMbIdMp4ReleaseTrack, f.mbReleaseTrackId);
    setStr(kMbIdMp4Release, f.mbReleaseId);
    setStr(kMbIdMp4Artist, f.mbArtistId);
    setStr(kMbIdMp4AlbumArtist, f.mbAlbumArtistId);
    setStr(kMbIdMp4ReleaseGroup, f.mbReleaseGroupId);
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

    try {
        if (ext == QLatin1String("mp3")) {
            TagLib::MPEG::File file(MM_FILE_ARG(path));
            if (!file.isValid())
                return fail(error, QStringLiteral("No es un MP3 válido."));
            TagLib::ID3v2::Tag *tag = file.ID3v2Tag(true);
            if (!tag)
                return fail(error, QStringLiteral("No se pudo crear la etiqueta ID3v2."));
            writeId3v2(tag, fields);
            if (!file.save(TagLib::MPEG::File::ID3v2, TagLib::File::StripOthers,
                           TagLib::ID3v2::v3, TagLib::File::DoNotDuplicate))
                return fail(error, QStringLiteral("TagLib no pudo guardar el MP3."));
        } else if (ext == QLatin1String("flac")) {
            TagLib::FLAC::File file(MM_FILE_ARG(path));
            if (!file.isValid())
                return fail(error, QStringLiteral("No es un FLAC válido."));
            TagLib::Ogg::XiphComment *tag = file.xiphComment(true);
            if (!tag)
                return fail(error, QStringLiteral("No se pudo crear el bloque de comentarios."));
            writeXiph(tag, fields);
            file.removePictures();
            if (!fields.cover.isEmpty())
                file.addPicture(makePicture(fields));
            if (!file.save())
                return fail(error, QStringLiteral("TagLib no pudo guardar el FLAC."));
        } else if (ext == QLatin1String("ogg")) {
            TagLib::Ogg::Vorbis::File file(MM_FILE_ARG(path));
            if (!file.isValid())
                return fail(error, QStringLiteral("No es un Ogg Vorbis válido."));
            TagLib::Ogg::XiphComment *tag = file.tag();
            if (!tag)
                return fail(error, QStringLiteral("El Ogg no tiene bloque de comentarios."));
            writeXiph(tag, fields);
            tag->removeAllPictures();
            if (!fields.cover.isEmpty())
                tag->addPicture(makePicture(fields));
            if (!file.save())
                return fail(error, QStringLiteral("TagLib no pudo guardar el Ogg."));
        } else if (ext == QLatin1String("opus")) {
            TagLib::Ogg::Opus::File file(MM_FILE_ARG(path));
            if (!file.isValid())
                return fail(error, QStringLiteral("No es un Opus válido."));
            TagLib::Ogg::XiphComment *tag = file.tag();
            if (!tag)
                return fail(error, QStringLiteral("El Opus no tiene bloque de comentarios."));
            writeXiph(tag, fields);
            tag->removeAllPictures();
            if (!fields.cover.isEmpty())
                tag->addPicture(makePicture(fields));
            if (!file.save())
                return fail(error, QStringLiteral("TagLib no pudo guardar el Opus."));
        } else if (ext == QLatin1String("m4a") || ext == QLatin1String("mp4")) {
            TagLib::MP4::File file(MM_FILE_ARG(path));
            if (!file.isValid())
                return fail(error, QStringLiteral("No es un M4A/MP4 válido."));
            TagLib::MP4::Tag *tag = file.tag();
            if (!tag)
                return fail(error, QStringLiteral("El MP4 no tiene etiqueta."));
            writeMp4(tag, fields);
            if (!file.save())
                return fail(error, QStringLiteral("TagLib no pudo guardar el M4A."));
        } else if (ext == QLatin1String("wav")) {
            TagLib::RIFF::WAV::File file(MM_FILE_ARG(path));
            if (!file.isValid())
                return fail(error, QStringLiteral("No es un WAV válido."));
            TagLib::ID3v2::Tag *tag = file.ID3v2Tag();
            if (!tag)
                return fail(error, QStringLiteral("No se pudo preparar la etiqueta ID3v2 del WAV."));
            writeId3v2(tag, fields);
            if (!file.save(TagLib::RIFF::WAV::File::ID3v2, TagLib::File::StripOthers, TagLib::ID3v2::v3))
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

} // namespace TagIO
