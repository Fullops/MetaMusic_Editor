#include "core/Converter.h"

#include <QDir>
#include <QFile>
#include <QFileInfo>
#include <QProcess>
#include <QStandardPaths>

#include "app/AppPaths.h"
#include "core/Exporter.h"
#include "core/TagIO.h"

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

QString lastLines(const QString &text, int maxChars = 400)
{
    QString t = text.trimmed();
    t.replace(QLatin1Char('\r'), QLatin1Char('\n'));
    QStringList lines;
    for (const QString &l : t.split(QLatin1Char('\n'))) {
        if (!l.trimmed().isEmpty())
            lines << l.trimmed();
    }
    QString out = lines.join(QStringLiteral(" | "));
    if (out.size() > maxChars)
        out = out.left(maxChars) + QStringLiteral("…");
    return out;
}

QString khz(int hz)
{
    if (hz == 44100)
        return QStringLiteral("44,1 kHz");
    if (hz == 48000)
        return QStringLiteral("48 kHz");
    return QStringLiteral("%1 Hz").arg(hz);
}

} // namespace

namespace Converter {

QStringList targetFormats()
{
    return { QStringLiteral("mp3"), QStringLiteral("flac"), QStringLiteral("wav"),
             QStringLiteral("ogg"), QStringLiteral("opus"), QStringLiteral("m4a") };
}

bool isTargetFormat(const QString &target)
{
    return targetFormats().contains(target.toLower());
}

QString displayName(const QString &target)
{
    const QString t = target.toLower();
    if (t == QLatin1String("mp3")) return QStringLiteral("MP3");
    if (t == QLatin1String("flac")) return QStringLiteral("FLAC");
    if (t == QLatin1String("wav")) return QStringLiteral("WAV");
    if (t == QLatin1String("ogg")) return QStringLiteral("OGG Vorbis");
    if (t == QLatin1String("opus")) return QStringLiteral("Opus");
    if (t == QLatin1String("m4a") || t == QLatin1String("mp4")) return QStringLiteral("M4A (AAC)");
    return target.toUpper();
}

QString canonicalFormat(const QString &suffix)
{
    const QString s = suffix.toLower();
    if (s == QLatin1String("m4a") || s == QLatin1String("mp4") || s == QLatin1String("m4b"))
        return QStringLiteral("mp4");
    if (s == QLatin1String("oga"))
        return QStringLiteral("ogg");
    return s;
}

bool isSameFormat(const QString &sourceSuffix, const QString &target)
{
    return canonicalFormat(sourceSuffix) == canonicalFormat(target);
}

bool isLosslessFormat(const QString &targetOrSuffix)
{
    const QString c = canonicalFormat(targetOrSuffix);
    return c == QLatin1String("flac") || c == QLatin1String("wav");
}

bool isLossyFormat(const QString &targetOrSuffix)
{
    const QString c = canonicalFormat(targetOrSuffix);
    return c == QLatin1String("mp3") || c == QLatin1String("ogg") || c == QLatin1String("opus")
        || c == QLatin1String("mp4");
}

QString outputExtension(const QString &target)
{
    const QString t = target.toLower();
    if (t == QLatin1String("m4a") || t == QLatin1String("mp4"))
        return QStringLiteral("m4a");
    return t;
}

ConvertOptions profileOptions(const QString &target, int profile)
{
    ConvertOptions o;
    o.target = target.toLower();
    o.advanced = false;
    o.profile = qBound(0, profile, 2);
    const int p = o.profile;

    if (o.target == QLatin1String("mp3")) {
        o.bitrateKbps = p == 0 ? 320 : (p == 1 ? 192 : 128);
        o.vbr = false;
    } else if (o.target == QLatin1String("ogg")) {
        o.vorbisQuality = p == 0 ? 10 : (p == 1 ? 6 : 3);
    } else if (o.target == QLatin1String("opus")) {
        o.bitrateKbps = p == 0 ? 510 : (p == 1 ? 128 : 64);
        o.sampleRate = 48000;
        o.vbr = true;
    } else if (o.target == QLatin1String("m4a") || o.target == QLatin1String("mp4")) {
        o.target = QStringLiteral("m4a");
        o.bitrateKbps = p == 0 ? 320 : (p == 1 ? 192 : 128);
    } else if (o.target == QLatin1String("flac")) {
        o.flacLevel = p == 0 ? 8 : (p == 1 ? 5 : 0);
    } else if (o.target == QLatin1String("wav")) {
        o.wavBits = p == 0 ? 24 : 16;
        o.sampleRate = p == 2 ? 44100 : 0;
    }
    return o;
}

QStringList profileLabels(const QString &target)
{
    const QString t = target.toLower();
    if (t == QLatin1String("flac")) {
        return { QStringLiteral("Compresión máxima (nivel 8)"),
                 QStringLiteral("Compresión equilibrada (nivel 5)"),
                 QStringLiteral("Compresión rápida (nivel 0)") };
    }
    if (t == QLatin1String("wav")) {
        return { QStringLiteral("24 bits (máxima calidad)"),
                 QStringLiteral("16 bits (equilibrado)"),
                 QStringLiteral("16 bits · 44,1 kHz (tamaño reducido)") };
    }
    return { QStringLiteral("Máxima calidad"),
             QStringLiteral("Equilibrado"),
             QStringLiteral("Tamaño reducido") };
}

QString profileSummary(const QString &target, int profile)
{
    const ConvertOptions o = profileOptions(target, profile);
    const QString t = o.target;
    if (t == QLatin1String("mp3"))
        return QStringLiteral("MP3 · %1 kbps CBR").arg(o.bitrateKbps);
    if (t == QLatin1String("ogg"))
        return QStringLiteral("OGG Vorbis · calidad %1 de 10%2")
            .arg(o.vorbisQuality)
            .arg(o.vorbisQuality == 10 ? QStringLiteral(" (máxima)") : QString());
    if (t == QLatin1String("opus"))
        return QStringLiteral("Opus · %1 kbps VBR, 48 kHz").arg(o.bitrateKbps);
    if (t == QLatin1String("m4a"))
        return QStringLiteral("M4A (AAC) · %1 kbps").arg(o.bitrateKbps);
    if (t == QLatin1String("flac"))
        return QStringLiteral("FLAC · compresión nivel %1 (sin pérdida)").arg(o.flacLevel);
    if (t == QLatin1String("wav"))
        return QStringLiteral("WAV · PCM %1 bits, %2")
            .arg(o.wavBits)
            .arg(o.sampleRate > 0 ? khz(o.sampleRate) : QStringLiteral("frecuencia original"));
    return {};
}

QString summary(const ConvertOptions &opt)
{
    QStringList parts;
    const QString t = opt.target.toLower();
    parts << displayName(t);
    if (t == QLatin1String("mp3")) {
        if (opt.vbr)
            parts << QStringLiteral("VBR V%1").arg(qBound(0, opt.vbrQuality, 9));
        else
            parts << QStringLiteral("%1 kbps CBR").arg(opt.bitrateKbps);
    } else if (t == QLatin1String("ogg")) {
        parts << QStringLiteral("calidad %1 de 10").arg(qBound(0, opt.vorbisQuality, 10));
    } else if (t == QLatin1String("opus")) {
        parts << QStringLiteral("%1 kbps VBR").arg(opt.bitrateKbps) << QStringLiteral("48 kHz");
    } else if (t == QLatin1String("m4a") || t == QLatin1String("mp4")) {
        parts << QStringLiteral("AAC %1 kbps").arg(opt.bitrateKbps);
    } else if (t == QLatin1String("flac")) {
        parts << QStringLiteral("nivel %1 (sin pérdida)").arg(qBound(0, opt.flacLevel, 8));
    } else if (t == QLatin1String("wav")) {
        parts << QStringLiteral("PCM %1 bits").arg(opt.wavBits == 24 ? 24 : 16);
    }
    if (t != QLatin1String("opus") && opt.sampleRate > 0)
        parts << khz(opt.sampleRate);
    if (opt.channels == 1)
        parts << QStringLiteral("mono");
    else if (opt.channels == 2)
        parts << QStringLiteral("estéreo");
    return parts.join(QStringLiteral(" · "));
}

QStringList ffmpegArguments(const ConvertOptions &opt)
{
    QStringList args;
    args << QStringLiteral("-vn") << QStringLiteral("-map_metadata") << QStringLiteral("-1")
         << QStringLiteral("-map_chapters") << QStringLiteral("-1");
    const QString t = opt.target.toLower();
    if (t == QLatin1String("mp3")) {
        args << QStringLiteral("-c:a") << QStringLiteral("libmp3lame")
             << QStringLiteral("-id3v2_version") << QStringLiteral("3");
        if (opt.vbr)
            args << QStringLiteral("-q:a") << QString::number(qBound(0, opt.vbrQuality, 9));
        else
            args << QStringLiteral("-b:a") << QStringLiteral("%1k").arg(qBound(32, opt.bitrateKbps, 320));
    } else if (t == QLatin1String("ogg")) {
        args << QStringLiteral("-c:a") << QStringLiteral("libvorbis")
             << QStringLiteral("-q:a") << QString::number(qBound(0, opt.vorbisQuality, 10));
    } else if (t == QLatin1String("opus")) {
        args << QStringLiteral("-c:a") << QStringLiteral("libopus")
             << QStringLiteral("-b:a") << QStringLiteral("%1k").arg(qBound(6, opt.bitrateKbps, 510))
             << QStringLiteral("-vbr") << QStringLiteral("on")
             << QStringLiteral("-ar") << QStringLiteral("48000");
    } else if (t == QLatin1String("m4a") || t == QLatin1String("mp4")) {
        args << QStringLiteral("-c:a") << QStringLiteral("aac")
             << QStringLiteral("-b:a") << QStringLiteral("%1k").arg(qBound(32, opt.bitrateKbps, 512))
             << QStringLiteral("-movflags") << QStringLiteral("+faststart");
    } else if (t == QLatin1String("flac")) {
        args << QStringLiteral("-c:a") << QStringLiteral("flac")
             << QStringLiteral("-compression_level") << QString::number(qBound(0, opt.flacLevel, 8));
    } else if (t == QLatin1String("wav")) {
        args << QStringLiteral("-c:a")
             << (opt.wavBits == 24 ? QStringLiteral("pcm_s24le") : QStringLiteral("pcm_s16le"));
    }
    if (t != QLatin1String("opus") && opt.sampleRate > 0)
        args << QStringLiteral("-ar") << QString::number(opt.sampleRate);
    if (opt.channels == 1 || opt.channels == 2)
        args << QStringLiteral("-ac") << QString::number(opt.channels);
    return args;
}

QString muxerForTarget(const QString &target)
{
    const QString t = target.toLower();
    if (t == QLatin1String("m4a") || t == QLatin1String("mp4"))
        return QStringLiteral("ipod");
    return t;
}

QString resolveFfmpeg(const QString &configured)
{
    const QString custom = configured.trimmed();
    if (!custom.isEmpty()) {
        const QFileInfo fi(custom);
        if (fi.isFile())
            return QDir::cleanPath(fi.absoluteFilePath());
    }

    QStringList candidates;
    const QString base = AppPaths::appDir();
    const QString exeName = QStringLiteral("ffmpeg") +
#ifdef Q_OS_WIN
        QStringLiteral(".exe");
#else
        QString();
#endif
    candidates << QDir(base).filePath(QStringLiteral("tools/") + exeName);
    candidates << QDir(base).filePath(exeName);
    candidates << QDir(base).filePath(QStringLiteral("bin/") + exeName);
#ifndef Q_OS_WIN
    // En Windows estas rutas se resolverian en la raiz del disco actual.
    candidates << QStringLiteral("/usr/bin/ffmpeg");
    candidates << QStringLiteral("/app/bin/ffmpeg");
    candidates << QStringLiteral("/usr/local/bin/ffmpeg");
#endif
    for (const QString &c : candidates) {
        const QFileInfo fi(c);
        if (!fi.isFile())
            continue;
#ifdef Q_OS_WIN
        return QDir::cleanPath(fi.absoluteFilePath());
#else
        if (fi.isExecutable())
            return QDir::cleanPath(fi.absoluteFilePath());
#endif
    }
    QString inPath = QStandardPaths::findExecutable(QStringLiteral("ffmpeg"));
#ifdef Q_OS_WIN
    if (inPath.isEmpty())
        inPath = QStandardPaths::findExecutable(QStringLiteral("ffmpeg.exe"));
#endif
    if (!inPath.isEmpty())
        return QDir::cleanPath(inPath);
    return {};
}

bool checkFfmpeg(const QString &path, QString *version, QString *error)
{
    const auto fail = [error](const QString &msg) {
        if (error)
            *error = msg;
        return false;
    };
    if (path.trimmed().isEmpty() || !QFileInfo::exists(path))
        return fail(QStringLiteral("No se encontró el ejecutable de FFmpeg."));
    QProcess proc;
    proc.start(path, { QStringLiteral("-hide_banner"), QStringLiteral("-version") });
    if (!proc.waitForStarted(5000))
        return fail(QStringLiteral("No se pudo iniciar FFmpeg."));
    if (!proc.waitForFinished(5000)) {
        proc.kill();
        return fail(QStringLiteral("FFmpeg no respondió a tiempo."));
    }
    const QString out = QString::fromLocal8Bit(proc.readAllStandardOutput());
    if (proc.exitCode() != 0 || !out.contains(QStringLiteral("ffmpeg version")))
        return fail(QStringLiteral("«%1» no parece un FFmpeg válido.").arg(QDir::toNativeSeparators(path)));
    if (version)
        *version = out.section(QLatin1Char('\n'), 0, 0).trimmed();
    return true;
}

QString reportText(const ConvertReport &report)
{
    int ok = 0, skipped = 0, failed = 0;
    for (const ConvertOutcome &o : report.outcomes) {
        switch (o.status) {
        case ConvertOutcome::Status::Ok: ++ok; break;
        case ConvertOutcome::Status::Skipped: ++skipped; break;
        case ConvertOutcome::Status::Failed: ++failed; break;
        }
    }
    QString out;
    out += QStringLiteral("Archivos convertidos: %1   Omitidos: %2   Con error: %3\n").arg(ok).arg(skipped).arg(failed);
    if (report.cancelled)
        out += QStringLiteral("Cancelado: quedaron %1 pista(s) sin procesar.\n").arg(report.pending);
    out += QStringLiteral("Los archivos originales no se han modificado. Las etiquetas y la portada se han copiado al archivo convertido.\n\n");
    for (const ConvertOutcome &o : report.outcomes) {
        const QString srcName = QFileInfo(o.sourcePath).fileName();
        if (o.status == ConvertOutcome::Status::Ok) {
            out += QStringLiteral("[OK] %1%3\n     → %2\n")
                       .arg(srcName, o.destPath,
                            o.copied ? QStringLiteral(" (copiado sin recomprimir)") : QString());
        } else if (o.status == ConvertOutcome::Status::Skipped) {
            out += QStringLiteral("[OMITIDO] %1: %2\n").arg(srcName, o.message);
        } else {
            out += QStringLiteral("[ERROR] %1: %2\n").arg(srcName, o.message);
        }
    }
    return out;
}

} // namespace Converter

ConversionWorker::ConversionWorker(QString ffmpeg, ConvertOptions options, QList<ConvertItem> items,
                                   QObject *parent)
    : QObject(parent), m_ffmpeg(std::move(ffmpeg)), m_options(std::move(options)),
      m_items(std::move(items))
{
}

void ConversionWorker::run()
{
    ConvertReport report;
    const int total = static_cast<int>(m_items.size());
    for (int i = 0; i < total; ++i) {
        if (m_cancel.load()) {
            report.cancelled = true;
            report.pending = total - i;
            break;
        }
        const ConvertItem &item = m_items.at(i);
        emit progress(i, total, QFileInfo(item.sourcePath).fileName());
        ConvertOutcome outcome;
        const int r = convertOne(item, &outcome);
        if (r == 2) {
            report.cancelled = true;
            report.pending = total - i;
            break;
        }
        report.outcomes.append(outcome);
        emit progress(i + 1, total, QFileInfo(item.sourcePath).fileName());
    }
    emit finished(report);
}

int ConversionWorker::convertOne(const ConvertItem &item, ConvertOutcome *outcome)
{
    ConvertOutcome &res = *outcome;
    res = ConvertOutcome();
    res.sourcePath = item.sourcePath;
    res.destPath = item.destPath;

    if (item.destPath.isEmpty()) {
        res.status = ConvertOutcome::Status::Skipped;
        res.message = QStringLiteral("Omitido (ya existía un archivo con ese nombre).");
        return 1;
    }
    if (!QFileInfo::exists(item.sourcePath)) {
        res.status = ConvertOutcome::Status::Failed;
        res.message = QStringLiteral("El archivo original ya no existe.");
        return 1;
    }
    if (samePath(item.sourcePath, item.destPath)) {
        res.status = ConvertOutcome::Status::Failed;
        res.message = QStringLiteral("El destino coincide con el original; no se sobrescribe.");
        return 1;
    }
    if (item.copyOnly) {
        // Sin FFmpeg: misma calidad, solo se escriben los metadatos en la copia.
        ExportItem copy;
        copy.sourcePath = item.sourcePath;
        copy.suffix = QFileInfo(item.sourcePath).suffix().toLower();
        copy.destPath = item.destPath;
        copy.fields = item.fields;
        copy.coverFromSource = item.coverFromSource;
        ExportOutcome done;
        const bool ok = Export::exportOne(copy, &done);
        res.copied = ok;
        res.status = ok ? ConvertOutcome::Status::Ok : ConvertOutcome::Status::Failed;
        res.message = ok ? QStringLiteral("Copiado sin recomprimir.") : done.message;
        return 1;
    }
    if (m_ffmpeg.isEmpty()) {
        res.status = ConvertOutcome::Status::Failed;
        res.message = QStringLiteral("No se encontró FFmpeg.");
        return 1;
    }
    const QString ext = QFileInfo(item.destPath).suffix().toLower();
    if (!TagIO::isSupportedExtension(ext) || ext == QLatin1String("mp4")) {
        res.status = ConvertOutcome::Status::Failed;
        res.message = QStringLiteral("Formato de destino no soportado: .%1").arg(ext);
        return 1;
    }
    if (!QDir().mkpath(QFileInfo(item.destPath).absolutePath())) {
        res.status = ConvertOutcome::Status::Failed;
        res.message = QStringLiteral("No se pudo crear la carpeta de destino.");
        return 1;
    }

    const QString temp = item.destPath + QStringLiteral(".part.") + ext;
    QFile::remove(temp);

    QStringList args;
    args << QStringLiteral("-hide_banner") << QStringLiteral("-nostdin") << QStringLiteral("-y")
         << QStringLiteral("-loglevel") << QStringLiteral("error")
         // El audio es de terceros: un archivo que en realidad sea una lista de
         // reproduccion no debe poder hacer que FFmpeg acceda a la red.
         << QStringLiteral("-protocol_whitelist") << QStringLiteral("file,pipe")
         << QStringLiteral("-i") << item.sourcePath;
    args += Converter::ffmpegArguments(m_options);
    args << QStringLiteral("-f") << Converter::muxerForTarget(m_options.target)
         << temp;

    QProcess proc;
    proc.setProcessChannelMode(QProcess::SeparateChannels);
    proc.start(m_ffmpeg, args);
    if (!proc.waitForStarted(15000)) {
        res.status = ConvertOutcome::Status::Failed;
        res.message = QStringLiteral("No se pudo iniciar FFmpeg: %1").arg(proc.errorString());
        return 1;
    }
    bool cancelled = false;
    while (proc.state() != QProcess::NotRunning) {
        if (m_cancel.load()) {
            cancelled = true;
            proc.kill();
            proc.waitForFinished(3000);
            break;
        }
        proc.waitForFinished(100);
    }
    if (cancelled) {
        QFile::remove(temp);
        return 2;
    }
    if (proc.exitStatus() != QProcess::NormalExit || proc.exitCode() != 0) {
        const QString errText = lastLines(QString::fromLocal8Bit(proc.readAllStandardError()));
        QFile::remove(temp);
        res.status = ConvertOutcome::Status::Failed;
        res.message = errText.isEmpty()
                          ? QStringLiteral("FFmpeg falló al convertir (código %1).").arg(proc.exitCode())
                          : QStringLiteral("FFmpeg falló: %1").arg(errText);
        return 1;
    }
    if (!QFileInfo::exists(temp) || QFileInfo(temp).size() == 0) {
        QFile::remove(temp);
        res.status = ConvertOutcome::Status::Failed;
        res.message = QStringLiteral("FFmpeg no generó el archivo convertido.");
        return 1;
    }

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
    if (!TagIO::write(temp, ext, fieldsToWrite, &err)) {
        QFile::remove(temp);
        res.status = ConvertOutcome::Status::Failed;
        res.message = err.isEmpty() ? QStringLiteral("No se pudieron escribir las etiquetas.") : err;
        return 1;
    }
    TrackFields check;
    if (!TagIO::read(temp, ext, &check, &err)) {
        QFile::remove(temp);
        res.status = ConvertOutcome::Status::Failed;
        res.message = QStringLiteral("No se pudo verificar el archivo convertido: %1").arg(err);
        return 1;
    }
    const QStringList bad = Export::verifyFields(fieldsToWrite, check);
    if (!bad.isEmpty()) {
        QFile::remove(temp);
        res.status = ConvertOutcome::Status::Failed;
        res.message = QStringLiteral("La verificación falló en: %1").arg(bad.join(QStringLiteral(", ")));
        return 1;
    }
    // Contraportada y valores multiples que el modelo no representa. Va despues
    // de la verificacion, porque en ID3 los varios valores se leen unidos.
    TrackFields after;
    if (!TagIO::copyExtras(item.sourcePath, QFileInfo(item.sourcePath).suffix(), temp, ext,
                           fieldsToWrite, &err)
        || !TagIO::read(temp, ext, &after, &err) || after.cover != fieldsToWrite.cover) {
        QFile::remove(temp);
        res.status = ConvertOutcome::Status::Failed;
        res.message = QStringLiteral("No se pudieron conservar todas las etiquetas: %1").arg(err);
        return 1;
    }
    if (!Export::replaceFileAtomically(temp, item.destPath)) {
        QFile::remove(temp);
        res.status = ConvertOutcome::Status::Failed;
        res.message = QStringLiteral("No se pudo colocar el archivo final en su destino.");
        return 1;
    }

    res.status = ConvertOutcome::Status::Ok;
    res.message = QStringLiteral("Convertido.");
    return 0;
}
