#pragma once

#include <QList>
#include <QMetaType>
#include <QObject>
#include <QString>
#include <QStringList>

#include <atomic>

#include "core/TrackFields.h"

// Opciones de conversion de formato con FFmpeg. Los campos "avanzados" se
// rellenan siempre (tambien desde un perfil simplificado) para que el motor
// tenga una unica fuente de verdad.
struct ConvertOptions {
    QString target;        // mp3, flac, wav, ogg, opus o m4a
    bool advanced = false; // solo informativo (que panel uso el usuario)
    int profile = 0;       // 0 maxima calidad, 1 equilibrado, 2 reducido

    // Perdida
    int bitrateKbps = 320; // mp3 CBR, opus, m4a
    bool vbr = false;      // mp3: VBR en lugar de CBR
    int vbrQuality = 0;    // mp3 VBR: 0 (mejor) .. 9
    int vorbisQuality = 10; // ogg: 0..10

    // Sin perdida
    int flacLevel = 5;     // 0..8 (niveles clasicos de FLAC)
    int wavBits = 16;      // 16 o 24

    // Comunes
    int sampleRate = 0;    // 0 = original; 44100 / 48000 (opus siempre 48000)
    int channels = 0;      // 0 = original, 1 = mono, 2 = estereo
};

// Un archivo a convertir.
struct ConvertItem {
    QString sourcePath;
    QString destPath;      // vacia = omitido
    TrackFields fields;    // metadatos que se escribiran en el archivo convertido
    bool coverFromSource = false; // portada diferida: leerla del archivo fuente
    bool copyOnly = false; // ya esta en el formato destino: se copia sin recomprimir
};

struct ConvertOutcome {
    enum class Status { Ok, Skipped, Failed };
    Status status = Status::Failed;
    QString sourcePath;
    QString destPath;
    QString message;
    bool copied = false; // se copio sin recomprimir
};

struct ConvertReport {
    QList<ConvertOutcome> outcomes;
    bool cancelled = false;
    int pending = 0;
};

Q_DECLARE_METATYPE(ConvertReport)

namespace Converter {

// Formatos destino disponibles (extension final): mp3, flac, wav, ogg, opus, m4a.
QStringList targetFormats();
bool isTargetFormat(const QString &target);
QString displayName(const QString &target);
// Formato "familia" de una extension de origen: m4a y mp4 -> mp4.
QString canonicalFormat(const QString &suffix);
// true si el archivo de origen ya esta en el formato destino (no se convierte).
bool isSameFormat(const QString &sourceSuffix, const QString &target);
bool isLosslessFormat(const QString &targetOrSuffix);
bool isLossyFormat(const QString &targetOrSuffix);
// Extension final de un formato destino ("m4a" para M4A).
QString outputExtension(const QString &target);

// Perfil simplificado convertido a opciones concretas (maxima calidad real).
ConvertOptions profileOptions(const QString &target, int profile);

// Etiquetas de la interfaz.
QStringList profileLabels(const QString &target);
QString profileSummary(const QString &target, int profile);
// Resumen de las opciones avanzadas efectivas (p. ej. "MP3 · 192 kbps CBR · 44,1 kHz · mono").
QString summary(const ConvertOptions &opt);

// Argumentos de salida de FFmpeg para las opciones dadas (sin -i ni destino).
QStringList ffmpegArguments(const ConvertOptions &opt);
QString muxerForTarget(const QString &target);

// Localizacion de FFmpeg: ruta configurada -> tools/ffmpeg junto al ejecutable
// -> /usr/bin/ffmpeg (Flatpak) -> PATH.
QString resolveFfmpeg(const QString &configured = QString());
bool checkFfmpeg(const QString &path, QString *version = nullptr, QString *error = nullptr);

// Texto del informe de una conversion.
QString reportText(const ConvertReport &report);

} // namespace Converter

// Trabajo en segundo plano: convierte con FFmpeg, escribe las etiquetas con
// TagIO, verifica y renombra de forma atomica. Se mueve a un QThread.
class ConversionWorker : public QObject {
    Q_OBJECT
public:
    ConversionWorker(QString ffmpeg, ConvertOptions options, QList<ConvertItem> items,
                     QObject *parent = nullptr);
    void requestCancel() { m_cancel.store(true); }

public slots:
    void run();

signals:
    void progress(int done, int total, const QString &name);
    void finished(const ConvertReport &report);

private:
    // Devuelve 0 = ok, 1 = omitido/error (outcome relleno), 2 = cancelado.
    int convertOne(const ConvertItem &item, ConvertOutcome *outcome);

    QString m_ffmpeg;
    ConvertOptions m_options;
    QList<ConvertItem> m_items;
    std::atomic_bool m_cancel{ false };
};
