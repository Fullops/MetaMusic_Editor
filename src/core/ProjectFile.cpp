#include "core/ProjectFile.h"

#include <QBuffer>
#include <QDataStream>
#include <QDir>
#include <QFile>
#include <QFileInfo>
#include <QSaveFile>

namespace {

constexpr quint32 kMaxTracks = 200000;
constexpr quint32 kMaxStringBytes = 16u * 1024u * 1024u;
constexpr quint32 kMaxCoverBytes = 64u * 1024u * 1024u;
constexpr quint32 kMaxWarnings = 10000;
constexpr quint32 kMaxPreConvert = 64;

bool fail(QString *error, const QString &message)
{
    if (error)
        *error = message;
    return false;
}

qint64 remaining(QDataStream &ds)
{
    QIODevice *dev = ds.device();
    return dev ? dev->bytesAvailable() : 0;
}

void writeStr(QDataStream &ds, const QString &value)
{
    const QByteArray utf8 = value.toUtf8();
    ds << static_cast<quint32>(utf8.size());
    if (!utf8.isEmpty())
        ds.writeRawData(utf8.constData(), utf8.size());
}

bool readStr(QDataStream &ds, QString *out)
{
    quint32 len = 0;
    ds >> len;
    if (ds.status() != QDataStream::Ok)
        return false;
    if (len > kMaxStringBytes || static_cast<qint64>(len) > remaining(ds))
        return false;
    if (len == 0) {
        out->clear();
        return true;
    }
    QByteArray utf8(static_cast<qsizetype>(len), Qt::Uninitialized);
    if (ds.readRawData(utf8.data(), static_cast<int>(len)) != static_cast<int>(len))
        return false;
    *out = QString::fromUtf8(utf8);
    return true;
}

void writeBytes(QDataStream &ds, const QByteArray &data)
{
    ds << static_cast<quint32>(data.size());
    if (!data.isEmpty())
        ds.writeRawData(data.constData(), data.size());
}

bool readBytes(QDataStream &ds, QByteArray *out, quint32 maxBytes)
{
    quint32 len = 0;
    ds >> len;
    if (ds.status() != QDataStream::Ok)
        return false;
    if (len > maxBytes || static_cast<qint64>(len) > remaining(ds))
        return false;
    out->resize(static_cast<qsizetype>(len));
    if (len > 0 && ds.readRawData(out->data(), static_cast<int>(len)) != static_cast<int>(len))
        return false;
    return true;
}

void writeFieldSet(QDataStream &ds, const TrackFields &f)
{
    writeStr(ds, f.title);
    writeStr(ds, f.artist);
    writeStr(ds, f.album);
    writeStr(ds, f.albumArtist);
    writeStr(ds, f.composer);
    writeStr(ds, f.genre);
    writeStr(ds, f.comment);
    writeStr(ds, f.lyrics);
    ds << static_cast<qint32>(f.year) << static_cast<qint32>(f.track)
       << static_cast<qint32>(f.trackTotal) << static_cast<qint32>(f.disc)
       << static_cast<qint32>(f.discTotal);
    writeStr(ds, f.mbRecordingId);
    writeStr(ds, f.mbReleaseTrackId);
    writeStr(ds, f.mbReleaseId);
    writeStr(ds, f.mbArtistId);
    writeStr(ds, f.mbAlbumArtistId);
    writeStr(ds, f.mbReleaseGroupId);
}

bool readFieldSet(QDataStream &ds, TrackFields *f)
{
    qint32 year = 0, track = 0, trackTotal = 0, disc = 0, discTotal = 0;
    const bool ok = readStr(ds, &f->title) && readStr(ds, &f->artist) && readStr(ds, &f->album)
        && readStr(ds, &f->albumArtist) && readStr(ds, &f->composer) && readStr(ds, &f->genre)
        && readStr(ds, &f->comment) && readStr(ds, &f->lyrics);
    if (!ok)
        return false;
    ds >> year >> track >> trackTotal >> disc >> discTotal;
    if (ds.status() != QDataStream::Ok)
        return false;
    f->year = year;
    f->track = track;
    f->trackTotal = trackTotal;
    f->disc = disc;
    f->discTotal = discTotal;
    return readStr(ds, &f->mbRecordingId) && readStr(ds, &f->mbReleaseTrackId)
        && readStr(ds, &f->mbReleaseId) && readStr(ds, &f->mbArtistId)
        && readStr(ds, &f->mbAlbumArtistId) && readStr(ds, &f->mbReleaseGroupId);
}

void writeTrack(QDataStream &ds, const Track &t)
{
    writeStr(ds, t.filePath);
    writeStr(ds, t.rootDir);
    writeStr(ds, t.suffix);
    ds << static_cast<qint32>(t.durationMs);

    writeFieldSet(ds, t.original);
    writeFieldSet(ds, t.current);

    quint8 flags = 0;
    if (t.converted) flags |= 0x01;
    if (t.savedOnce) flags |= 0x02;
    if (t.hasPreMb) flags |= 0x04;
    if (t.coverStored) flags |= 0x08;
    if (t.coverDirty) flags |= 0x10;
    if (t.preMbCoverStored) flags |= 0x20;
    if (t.preMbCoverDirty) flags |= 0x40;
    ds << flags;

    if (t.coverStored) {
        writeBytes(ds, t.current.cover);
        writeStr(ds, t.current.coverMime);
    }

    ds << static_cast<quint32>(t.warnings.size());
    for (const QString &w : t.warnings)
        writeStr(ds, w);

    ds << static_cast<quint32>(t.preConvert.size());
    for (auto it = t.preConvert.constBegin(); it != t.preConvert.constEnd(); ++it) {
        ds << static_cast<qint32>(it.key());
        writeStr(ds, it.value());
    }

    writeFieldSet(ds, t.preMbFields);
    if (t.preMbCoverStored) {
        writeBytes(ds, t.preMbFields.cover);
        writeStr(ds, t.preMbFields.coverMime);
    }
}

bool readTrack(QDataStream &ds, Track *t)
{
    *t = Track();
    qint32 durationMs = 0;
    if (!readStr(ds, &t->filePath) || !readStr(ds, &t->rootDir) || !readStr(ds, &t->suffix))
        return false;
    ds >> durationMs;
    if (ds.status() != QDataStream::Ok)
        return false;
    t->durationMs = durationMs;

    if (!readFieldSet(ds, &t->original) || !readFieldSet(ds, &t->current))
        return false;
    t->original.cover.clear();
    t->original.coverMime.clear();

    quint8 flags = 0;
    ds >> flags;
    if (ds.status() != QDataStream::Ok)
        return false;
    t->converted = (flags & 0x01) != 0;
    t->savedOnce = (flags & 0x02) != 0;
    t->hasPreMb = (flags & 0x04) != 0;
    t->coverStored = (flags & 0x08) != 0;
    t->coverDirty = (flags & 0x10) != 0;
    t->preMbCoverStored = (flags & 0x20) != 0;
    t->preMbCoverDirty = (flags & 0x40) != 0;
    if (t->coverDirty && !t->coverStored)
        return false;
    if (t->preMbCoverDirty && !t->preMbCoverStored)
        return false;

    if (t->coverStored) {
        if (!readBytes(ds, &t->current.cover, kMaxCoverBytes)
            || !readStr(ds, &t->current.coverMime))
            return false;
    } else {
        t->current.cover.clear();
        t->current.coverMime.clear();
    }

    quint32 warningCount = 0;
    ds >> warningCount;
    if (ds.status() != QDataStream::Ok || warningCount > kMaxWarnings)
        return false;
    for (quint32 i = 0; i < warningCount; ++i) {
        QString w;
        if (!readStr(ds, &w))
            return false;
        t->warnings.append(w);
    }

    quint32 preConvertCount = 0;
    ds >> preConvertCount;
    if (ds.status() != QDataStream::Ok || preConvertCount > kMaxPreConvert)
        return false;
    for (quint32 i = 0; i < preConvertCount; ++i) {
        qint32 key = 0;
        QString value;
        ds >> key;
        if (ds.status() != QDataStream::Ok || key < 0 || key > 64 || !readStr(ds, &value))
            return false;
        t->preConvert.insert(key, value);
    }

    t->preMbFields = TrackFields();
    if (!readFieldSet(ds, &t->preMbFields))
        return false;
    if (t->preMbCoverStored) {
        if (!readBytes(ds, &t->preMbFields.cover, kMaxCoverBytes)
            || !readStr(ds, &t->preMbFields.coverMime))
            return false;
    } else {
        t->preMbFields.cover.clear();
        t->preMbFields.coverMime.clear();
    }
    t->invalidateCache();
    if (ds.status() != QDataStream::Ok)
        return false;
    return true;
}

} // namespace

namespace ProjectFile {

QString fileFilter()
{
    return QStringLiteral("Proyecto de MetaMusic Editor (*.mmproj);;Todos los archivos (*)");
}

bool save(const QString &path, const QList<Track> &tracks, int selectedRow, QString *error)
{
    if (tracks.size() > static_cast<qsizetype>(kMaxTracks))
        return fail(error, QStringLiteral("Hay demasiadas pistas para guardarlas en un proyecto."));
    const QFileInfo fi(path);
    if (!fi.absolutePath().isEmpty())
        QDir().mkpath(fi.absolutePath());
    QSaveFile file(path);
    if (!file.open(QIODevice::WriteOnly))
        return fail(error, QStringLiteral("No se pudo abrir «%1» para escribir.")
                               .arg(QDir::toNativeSeparators(path)));
    QDataStream ds(&file);
    ds.setVersion(QDataStream::Qt_6_0);
    ds << kMagic << kFormatVersion;
    ds << static_cast<quint32>(tracks.size()) << static_cast<qint32>(selectedRow);
    for (const Track &t : tracks)
        writeTrack(ds, t);
    if (ds.status() != QDataStream::Ok) {
        file.cancelWriting();
        return fail(error, QStringLiteral("No se pudo escribir el proyecto."));
    }
    if (!file.commit())
        return fail(error, QStringLiteral("No se pudo guardar «%1».").arg(QDir::toNativeSeparators(path)));
    return true;
}

bool load(const QString &path, QList<Track> *tracks, int *selectedRow, QStringList *missingFiles,
          QString *error)
{
    if (!tracks)
        return fail(error, QStringLiteral("Destino de carga nulo."));
    QFile file(path);
    if (!file.open(QIODevice::ReadOnly))
        return fail(error, QStringLiteral("No se pudo abrir «%1».").arg(QDir::toNativeSeparators(path)));
    QDataStream ds(&file);
    ds.setVersion(QDataStream::Qt_6_0);
    quint32 magic = 0, version = 0, count = 0;
    qint32 selected = -1;
    ds >> magic >> version >> count >> selected;
    if (ds.status() != QDataStream::Ok)
        return fail(error, QStringLiteral("El archivo está dañado o incompleto."));
    if (magic != kMagic)
        return fail(error, QStringLiteral("El archivo no es un proyecto de MetaMusic Editor."));
    if (version == 0 || version > kFormatVersion)
        return fail(error, QStringLiteral("Versión de proyecto no compatible (%1; esta aplicación admite hasta %2).")
                               .arg(version).arg(kFormatVersion));
    if (count > kMaxTracks)
        return fail(error, QStringLiteral("El proyecto indica demasiadas pistas (%1).").arg(count));
    // Cada pista ocupa bastante mas de 32 bytes; evita reservar memoria enorme
    // con un contador danado en un archivo diminuto.
    if (static_cast<qint64>(count) * 32 > remaining(ds))
        return fail(error, QStringLiteral("El proyecto está dañado o incompleto."));

    QList<Track> result;
    result.reserve(static_cast<qsizetype>(count));
    QStringList missing;
    for (quint32 i = 0; i < count; ++i) {
        Track t;
        if (!readTrack(ds, &t)) {
            return fail(error, QStringLiteral("El proyecto está dañado o incompleto (pista %1).").arg(i + 1));
        }
        if (!QFileInfo::exists(t.filePath))
            missing << t.filePath;
        result.append(t);
    }
    if (ds.status() != QDataStream::Ok)
        return fail(error, QStringLiteral("El proyecto está dañado o incompleto."));

    *tracks = result;
    if (selectedRow)
        *selectedRow = selected;
    if (missingFiles)
        *missingFiles = missing;
    return true;
}

} // namespace ProjectFile
