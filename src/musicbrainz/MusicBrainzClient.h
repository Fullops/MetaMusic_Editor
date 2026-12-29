#pragma once

#include <QByteArray>
#include <QElapsedTimer>
#include <QNetworkAccessManager>
#include <QObject>
#include <QString>
#include <QUrl>

#include <functional>

#include "musicbrainz/MusicBrainzTypes.h"

// Cliente del Web Service de MusicBrainz (lectura publica, sin cuenta).
// - Envia un User-Agent descriptivo.
// - Respeta el limite de 1 peticion/segundo.
// - Reintenta ante 503/429 respetando Retry-After.
// Las funciones son bloqueantes: usan un bucle de eventos local, por lo que
// deben llamarse desde el hilo de la interfaz (donde vive el QNetworkAccessManager).
class MusicBrainzClient {
public:
    explicit MusicBrainzClient(QObject *parent = nullptr);

    void setUserAgent(const QString &contact);
    QString userAgent() const { return m_userAgent; }
    void setMinIntervalMs(int ms) { m_minIntervalMs = ms; }
    int minIntervalMs() const { return m_minIntervalMs; }
    void setMaxRetries(int n) { m_maxRetries = n; }

    bool searchReleases(const QString &luceneQuery, int limit, QList<MbRelease> *out,
                        QString *error, const std::function<bool()> &cancelled = {});
    bool lookupRelease(const QString &mbid, MbRelease *out, QString *error,
                       const std::function<bool()> &cancelled = {});
    bool searchRecordings(const QString &luceneQuery, int limit, QList<MbRecording> *out,
                          QString *error, const std::function<bool()> &cancelled = {});
    bool downloadCover(const QString &releaseMbid, QByteArray *data, QString *mime,
                       QString *error, const std::function<bool()> &cancelled = {});

    // Escapa caracteres especiales de Lucene para incluirlos entre comillas.
    static QString escapeLucene(const QString &term);

private:
    bool get(const QUrl &url, const QByteArray &accept, QByteArray *body, QString *error,
             const std::function<bool()> &cancelled, QString *contentType = nullptr);
    bool sleepInterruptible(int ms, const std::function<bool()> &cancelled) const;
    bool waitForSlot(const std::function<bool()> &cancelled);

    QNetworkAccessManager m_nam;
    QString m_userAgent;
    QElapsedTimer m_clock;
    int m_minIntervalMs = 1000;
    int m_maxRetries = 6;
};
