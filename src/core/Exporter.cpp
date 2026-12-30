#include "core/Exporter.h"

#include <QDir>
#include <QFile>
#include <QFileInfo>
#include <QRegularExpression>

#include "core/TagIO.h"

#ifdef Q_OS_WIN
#ifndef WIN32_LEAN_AND_MEAN
#define WIN32_LEAN_AND_MEAN
#endif
#ifndef NOMINMAX
#define NOMINMAX
#endif
#include <windows.h>
#else
#include <cstdio>
#endif

namespace {

bool samePath(const QString &a, const QString &b)
{
    const QString ca = QDir::cleanPath(QFileInfo(a).absoluteFilePath());
    const QString cb = QDir::cleanPath(QFileInfo(b).absoluteFilePath());
#ifdef Q_OS_WIN
    return ca.compare(cb, Qt::CaseInsensitive) == 0;
#else
    return ca == cb;
#endif
}

QString numberedPath(const QString &path, int n)
{
    const QFileInfo fi(path);
    const QString dir = fi.absolutePath();
    QString base = fi.completeBaseName();
    // Para "Cancion [romaji].flac" -> "Cancion [romaji] (2).flac"
    const QString name = base + QStringLiteral(" (%1)").arg(n) + QLatin1Char('.') + fi.suffix();
    return QDir(dir).filePath(name);
}

bool atomicReplace(const QString &tempPath, const QString &destPath)
{
#ifdef Q_OS_WIN
    const QString t = QDir::toNativeSeparators(tempPath);
    const QString d = QDir::toNativeSeparators(destPath);
    return MoveFileExW(reinterpret_cast<const wchar_t *>(t.utf16()),
                       reinterpret_cast<const wchar_t *>(d.utf16()),
                       MOVEFILE_REPLACE_EXISTING | MOVEFILE_WRITE_THROUGH) != 0;
#else
    return std::rename(QFile::encodeName(tempPath).constData(),
                       QFile::encodeName(destPath).constData()) == 0;
#endif
}

bool sameMime(const QString &a, const QString &b)
{
    const auto norm = [](QString m) {
        m = m.trimmed().toLower();
        if (m.isEmpty() || m == QLatin1String("image/jpg"))
            return QStringLiteral("image/jpeg");
        return m;
    };
    return norm(a) == norm(b);
}

} // namespace

namespace Export {

QStringList verifyFields(const TrackFields &want, const TrackFields &got)
{
    QStringList bad;
    for (Field f : Fields::kText) {
        if (Fields::text(want, f) != Fields::text(got, f))
            bad << Fields::label(f);
    }
    if (want.year != got.year) bad << Fields::label(Field::Year);
    if (want.track != got.track) bad << Fields::label(Field::Track);
    if (want.trackTotal != got.trackTotal) bad << Fields::label(Field::TrackTotal);
    if (want.disc != got.disc) bad << Fields::label(Field::Disc);
    if (want.discTotal != got.discTotal) bad << Fields::label(Field::DiscTotal);
    if (want.cover != got.cover
        || (!want.cover.isEmpty() && !sameMime(want.coverMime, got.coverMime)))
        bad << QStringLiteral("Portada");
    return bad;
}

bool replaceFileAtomically(const QString &tempPath, const QString &destPath)
{
    return atomicReplace(tempPath, destPath);
}

QStringList supportedExtensions()
{
    return TagIO::supportedExtensions();
}

bool isSupportedExtension(const QString &suffix)
{
    return TagIO::isSupportedExtension(suffix);
}

namespace {

// Subcarpeta del archivo dentro de la carpeta cargada (para "Como en el origen").
QString sourceRelativeDir(const QString &sourcePath, const QString &rootDir)
{
    if (rootDir.trimmed().isEmpty())
        return {};
    const QString srcDir = QDir::cleanPath(QFileInfo(sourcePath).absolutePath());
    const QString root = QDir::cleanPath(QDir(rootDir).absolutePath());
#ifdef Q_OS_WIN
    const Qt::CaseSensitivity cs = Qt::CaseInsensitive;
#else
    const Qt::CaseSensitivity cs = Qt::CaseSensitive;
#endif
    if (srcDir.compare(root, cs) == 0)
        return {};
    if (srcDir.startsWith(root + QLatin1Char('/'), cs))
        return srcDir.mid(root.size() + 1);
    return {};
}

} // namespace

QString expandTemplate(const QString &pattern, const TrackFields &fields,
                       const QString &sourcePath, const QString &suffix)
{
    const QFileInfo src(sourcePath);
    const QString orig = src.completeBaseName();
    QString out;
    out.reserve(pattern.size() + 48);
    for (int i = 0; i < pattern.size(); ++i) {
        const QChar ch = pattern.at(i);
        if (ch == QLatin1Char('{')) {
            const int close = pattern.indexOf(QLatin1Char('}'), i + 1);
            if (close > i) {
                const QString token = pattern.mid(i + 1, close - i - 1).trimmed();
                QString name = token;
                int width = 0;
                const int colon = token.indexOf(QLatin1Char(':'));
                if (colon >= 0) {
                    name = token.left(colon).trimmed();
                    width = token.mid(colon + 1).trimmed().toInt();
                }
                const QString key = name.toLower();
                const int pad = width > 0 ? qBound(1, width, 4) : 1;
                QString value;
                bool handled = true;
                if (key == QLatin1String("title"))
                    value = fields.title.trimmed();
                else if (key == QLatin1String("artist"))
                    value = fields.artist.trimmed();
                else if (key == QLatin1String("album"))
                    value = fields.album.trimmed();
                else if (key == QLatin1String("albumartist"))
                    value = fields.albumArtist.trimmed();
                else if (key == QLatin1String("genre"))
                    value = fields.genre.trimmed();
                else if (key == QLatin1String("composer"))
                    value = fields.composer.trimmed();
                else if (key == QLatin1String("year"))
                    value = fields.year > 0 ? QString::number(fields.year) : QString();
                else if (key == QLatin1String("track"))
                    value = fields.track > 0 ? QString::number(fields.track).rightJustified(pad, QLatin1Char('0')) : QString();
                else if (key == QLatin1String("disc"))
                    value = fields.disc > 0 ? QString::number(fields.disc).rightJustified(pad, QLatin1Char('0')) : QString();
                else if (key == QLatin1String("orig"))
                    value = orig;
                else if (key == QLatin1String("suffix"))
                    value = suffix;
                else
                    handled = false;
                if (handled) {
                    out += value;
                    i = close;
                    continue;
                }
            }
        }
        out += ch;
    }
    return out;
}

QString sanitizeComponent(const QString &text, const QString &fallback)
{
    QString out;
    out.reserve(text.size());
    for (const QChar ch : text) {
        const ushort u = ch.unicode();
        const bool invalid = u < 0x20 || u == 0x7F || ch == QLatin1Char('/') || ch == QLatin1Char('\\')
                             || ch == QLatin1Char(':') || ch == QLatin1Char('*') || ch == QLatin1Char('?')
                             || ch == QLatin1Char('"') || ch == QLatin1Char('<') || ch == QLatin1Char('>')
                             || ch == QLatin1Char('|');
        out += invalid ? QChar(QLatin1Char('_')) : ch;
    }
    out = out.simplified();
    const auto trimTrailingDots = [](QString &s) {
        while (!s.isEmpty() && (s.endsWith(QLatin1Char('.')) || s.endsWith(QLatin1Char(' '))))
            s.chop(1);
    };
    trimTrailingDots(out);

    static const QStringList reserved = {
        QStringLiteral("CON"), QStringLiteral("PRN"), QStringLiteral("AUX"), QStringLiteral("NUL"),
        QStringLiteral("COM1"), QStringLiteral("COM2"), QStringLiteral("COM3"), QStringLiteral("COM4"),
        QStringLiteral("COM5"), QStringLiteral("COM6"), QStringLiteral("COM7"), QStringLiteral("COM8"), QStringLiteral("COM9"),
        QStringLiteral("LPT1"), QStringLiteral("LPT2"), QStringLiteral("LPT3"), QStringLiteral("LPT4"),
        QStringLiteral("LPT5"), QStringLiteral("LPT6"), QStringLiteral("LPT7"), QStringLiteral("LPT8"), QStringLiteral("LPT9")
    };
    const auto prefixIfReserved = [&reserved](QString &s) {
        if (s.isEmpty())
            return;
        const QString stem = s.section(QLatin1Char('.'), 0, 0).trimmed().toUpper();
        if (reserved.contains(stem))
            s.prepend(QLatin1Char('_'));
    };
    prefixIfReserved(out);

    constexpr int kMaxComponent = 120;
    if (out.size() > kMaxComponent) {
        out = out.left(kMaxComponent);
        out = out.trimmed();
        trimTrailingDots(out);
        prefixIfReserved(out);
    }
    if (out.isEmpty())
        return fallback;
    return out;
}

QString fileNameFor(const TrackFields &fields, const QString &sourcePath, const ExportNaming &naming)
{
    const QFileInfo src(sourcePath);
    QString ext = src.suffix();
    if (!naming.outputSuffix.trimmed().isEmpty())
        ext = naming.outputSuffix.trimmed().toLower();
    if (ext.startsWith(QLatin1Char('.')))
        ext.remove(0, 1);
    const QString orig = src.completeBaseName();
    const QString fallback = sanitizeComponent(orig, QStringLiteral("Sin nombre"));
    const QString titleText = fields.title.trimmed().isEmpty() ? orig : fields.title.trimmed();
    const QString artistText = !fields.artist.trimmed().isEmpty() ? fields.artist.trimmed()
                                                                  : fields.albumArtist.trimmed();
    const auto trackPrefix = [&fields]() {
        return fields.track > 0 ? QStringLiteral("%1. ").arg(fields.track, 2, 10, QLatin1Char('0'))
                                : QString();
    };

    QString base;
    switch (naming.nameMode) {
    case OriginalName:
        base = orig;
        break;
    case OriginalNameWithSuffix:
        base = orig + naming.suffix;
        break;
    case TrackTitle:
        base = trackPrefix() + titleText;
        break;
    case TitleOnly:
        base = titleText;
        break;
    case ArtistTitle:
        base = artistText.isEmpty() ? titleText : artistText + QStringLiteral(" - ") + titleText;
        break;
    case TrackOriginalName:
        base = trackPrefix() + orig;
        break;
    case CustomName:
        base = expandTemplate(naming.nameTemplate, fields, sourcePath, naming.suffix);
        break;
    default:
        base = titleText;
        break;
    }
    base = sanitizeComponent(base, fallback);
    return ext.isEmpty() ? base : base + QLatin1Char('.') + ext;
}

QString relativeFolderFor(const TrackFields &fields, const QString &sourcePath,
                          const QString &rootDir, const ExportNaming &naming)
{
    if (naming.folderMode == NoFolders)
        return {};
    if (naming.folderMode == MirrorSource)
        return sourceRelativeDir(sourcePath, rootDir);

    QStringList parts;
    if (naming.folderMode == CustomFolders) {
        // Se divide la plantilla antes de sustituir para que un '/' dentro de un
        // campo (p. ej. un artista "AC/DC") no cree niveles de carpeta.
        const QStringList segments = naming.folderTemplate.split(QRegularExpression(QStringLiteral("[/\\\\]+")));
        for (const QString &segment : segments) {
            const QString expanded = expandTemplate(segment, fields, sourcePath, naming.suffix).trimmed();
            if (expanded.isEmpty() || expanded == QLatin1String(".") || expanded == QLatin1String(".."))
                continue;
            const QString safe = sanitizeComponent(expanded, QString());
            if (!safe.isEmpty())
                parts << safe;
        }
        return parts.join(QLatin1Char('/'));
    }

    if (naming.folderMode == ArtistAlbum || naming.folderMode == ArtistAlbumDisc) {
        const QString artist = !fields.albumArtist.trimmed().isEmpty() ? fields.albumArtist.trimmed()
                                                                        : fields.artist.trimmed();
        parts << artist << fields.album.trimmed();
        if (naming.folderMode == ArtistAlbumDisc && (fields.discTotal > 1 || fields.disc > 1))
            parts << QStringLiteral("Disco %1").arg(fields.disc > 0 ? fields.disc : 1);
    } else {
        return {};
    }

    QStringList clean;
    for (const QString &p : parts) {
        if (p.trimmed().isEmpty())
            continue;
        const QString s = sanitizeComponent(p, QString());
        if (!s.isEmpty())
            clean << s;
    }
    return clean.join(QLatin1Char('/'));
}

QString destinationFor(const QString &sourcePath, const QString &rootDir,
                       const TrackFields &fields, const ExportNaming &naming)
{
    const QFileInfo src(sourcePath);
    QString baseDir;
    if (naming.mode == OutputFolder && !naming.outputFolder.trimmed().isEmpty())
        baseDir = QDir::cleanPath(naming.outputFolder.trimmed());
    else
        baseDir = src.absolutePath();

    const QString rel = relativeFolderFor(fields, sourcePath, rootDir, naming);
    const QString dir = rel.isEmpty() ? baseDir : QDir(baseDir).filePath(rel);
    return QDir::cleanPath(QDir(dir).filePath(fileNameFor(fields, sourcePath, naming)));
}

QString pathKey(const QString &path)
{
    const QString clean = QDir::cleanPath(QFileInfo(path).absoluteFilePath());
#ifdef Q_OS_WIN
    return clean.toCaseFolded();
#else
    return clean;
#endif
}

QString resolveDestination(const QString &candidate, const QString &sourcePath,
                           int collision, QSet<QString> &reserved,
                           const QSet<QString> &originals)
{
    if (candidate.isEmpty())
        return {};
    const bool overwrite = collision == 2;
    // Destinos prohibidos con cualquier politica.
    const auto blocked = [&](const QString &p) {
        const QString key = pathKey(p);
        return reserved.contains(key) || originals.contains(key) || samePath(p, sourcePath);
    };
    const auto available = [&](const QString &p) {
        return !blocked(p) && (overwrite || !QFileInfo::exists(p));
    };
    const auto take = [&](const QString &p) {
        const QString clean = QDir::cleanPath(QFileInfo(p).absoluteFilePath());
        reserved.insert(pathKey(clean));
        return clean;
    };

    if (overwrite && samePath(candidate, sourcePath))
        return {}; // no se puede sobrescribir el original: se omite
    if (available(candidate))
        return take(candidate);
    if (collision == 1) // omitir
        return {};
    // renombrar con (2), (3)... Tambien al sobrescribir cuando el destino es
    // el original de otra pista o ya lo usa otra pista del mismo lote.
    for (int n = 2; n < 100000; ++n) {
        const QString p = numberedPath(candidate, n);
        if (available(p))
            return take(p);
    }
    return {};
}

bool exportOne(const ExportItem &item, ExportOutcome *outcome)
{
    ExportOutcome local;
    ExportOutcome &res = outcome ? *outcome : local;
    res = ExportOutcome();
    res.sourcePath = item.sourcePath;
    res.destPath = item.destPath;
    res.notes = item.notes;
    res.warnings = item.warnings;

    if (item.destPath.isEmpty()) {
        res.status = ExportOutcome::Status::Skipped;
        res.message = QStringLiteral("Omitido (ya existía un archivo con ese nombre).");
        return true;
    }
    if (!QFileInfo::exists(item.sourcePath)) {
        res.status = ExportOutcome::Status::Failed;
        res.message = QStringLiteral("El archivo original ya no existe.");
        return false;
    }
    if (samePath(item.sourcePath, item.destPath)) {
        res.status = ExportOutcome::Status::Failed;
        res.message = QStringLiteral("El destino coincide con el original; no se sobrescribe.");
        return false;
    }

    const QFileInfo destInfo(item.destPath);
    if (!QDir().mkpath(destInfo.absolutePath())) {
        res.status = ExportOutcome::Status::Failed;
        res.message = QStringLiteral("No se pudo crear la carpeta de destino.");
        return false;
    }

    const QString temp = item.destPath + QStringLiteral(".part");
    QFile::remove(temp);

    if (!QFile::copy(item.sourcePath, temp)) {
        res.status = ExportOutcome::Status::Failed;
        res.message = QStringLiteral("No se pudo copiar el original (¿permisos o espacio en disco?).");
        return false;
    }

    // Portada bajo demanda: si no esta almacenada en memoria se lee del
    // original justo antes de escribir (solo una portada a la vez).
    TrackFields fieldsToWrite = item.fields;
    if (item.coverFromSource) {
        const QString srcExt = QFileInfo(item.sourcePath).suffix().toLower();
        QByteArray cover;
        QString mime;
        QString coverErr;
        if (TagIO::readCover(item.sourcePath, srcExt, &cover, &mime, &coverErr)) {
            fieldsToWrite.cover = cover;
            fieldsToWrite.coverMime = cover.isEmpty() ? QString() : mime;
        }
    }

    QString err;
    if (!TagIO::write(temp, item.suffix, fieldsToWrite, &err)) {
        QFile::remove(temp);
        res.status = ExportOutcome::Status::Failed;
        res.message = err.isEmpty() ? QStringLiteral("No se pudieron escribir las etiquetas.") : err;
        return false;
    }

    TrackFields check;
    if (!TagIO::read(temp, item.suffix, &check, &err)) {
        QFile::remove(temp);
        res.status = ExportOutcome::Status::Failed;
        res.message = QStringLiteral("No se pudo verificar la copia: %1").arg(err);
        return false;
    }
    const QStringList bad = Export::verifyFields(fieldsToWrite, check);
    if (!bad.isEmpty()) {
        QFile::remove(temp);
        res.status = ExportOutcome::Status::Failed;
        res.message = QStringLiteral("La verificación falló en: %1").arg(bad.join(QStringLiteral(", ")));
        return false;
    }

    if (!Export::replaceFileAtomically(temp, item.destPath)) {
        QFile::remove(temp);
        res.status = ExportOutcome::Status::Failed;
        res.message = QStringLiteral("No se pudo colocar el archivo final en su destino.");
        return false;
    }

    res.status = ExportOutcome::Status::Ok;
    res.changedFields = changedFieldLabels(item.original, item.fields, true, item.coverChanged);
    return true;
}

} // namespace Export

ExportWorker::ExportWorker(QList<ExportItem> items, QObject *parent)
    : QObject(parent), m_items(std::move(items))
{
}

void ExportWorker::run()
{
    ExportReport report;
    const int total = static_cast<int>(m_items.size());
    for (int i = 0; i < total; ++i) {
        if (m_cancel.load()) {
            report.cancelled = true;
            report.pending = total - i;
            break;
        }
        const ExportItem &item = m_items.at(i);
        emit progress(i, total, QFileInfo(item.sourcePath).fileName());
        ExportOutcome outcome;
        Export::exportOne(item, &outcome);
        report.outcomes.append(outcome);
        emit progress(i + 1, total, QFileInfo(item.sourcePath).fileName());
    }
    emit finished(report);
}
