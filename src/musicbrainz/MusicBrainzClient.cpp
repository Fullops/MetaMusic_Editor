#include "musicbrainz/MusicBrainzClient.h"

#include <QEventLoop>
#include <QJsonDocument>
#include <QJsonParseError>
#include <QNetworkAccessManager>
#include <QNetworkReply>
#include <QNetworkRequest>
#include <QTimer>
#include <QUrlQuery>

#include "musicbrainz/MusicBrainzParser.h"

namespace {
constexpr int kCoverLimitBytes = 15 * 1024 * 1024;
const QString kBaseUrl = QStringLiteral("https://musicbrainz.org/ws/2/");
}

MusicBrainzClient::MusicBrainzClient()
{
    setUserAgent(QString());
}

void MusicBrainzClient::setUserAgent(const QString &contact)
{
    const QString c = contact.trimmed();
    QString ua = QStringLiteral("MetaMusicEditor/" APP_VERSION);
    if (!c.isEmpty())
        ua += QStringLiteral(" ( ") + c + QStringLiteral(" )");
    m_userAgent = ua;
}

QString MusicBrainzClient::escapeLucene(const QString &term)
{
    static const QString special = QStringLiteral("\\+-!(){}[]^\"~*?:/&|");
    QString out;
    out.reserve(term.size() + 8);
    for (const QChar ch : term) {
        if (special.contains(ch))
            out += QLatin1Char('\\');
        out += ch;
    }
    return out;
}

bool MusicBrainzClient::sleepInterruptible(int ms, const std::function<bool()> &cancelled) const
{
    if (ms <= 0)
        return !(cancelled && cancelled());
    QElapsedTimer t;
    t.start();
    while (t.elapsed() < ms) {
        if (cancelled && cancelled())
            return false;
        const qint64 left = ms - t.elapsed();
        if (left <= 0)
            break;
        const int step = static_cast<int>(qMin<qint64>(40, left));
        QEventLoop loop;
        QTimer::singleShot(step, &loop, &QEventLoop::quit);
        loop.exec();
    }
    return !(cancelled && cancelled());
}

bool MusicBrainzClient::waitForSlot(const std::function<bool()> &cancelled)
{
    if (m_minIntervalMs > 0 && m_clock.isValid()) {
        const qint64 remain = m_minIntervalMs - m_clock.elapsed();
        if (remain > 0 && !sleepInterruptible(static_cast<int>(remain), cancelled))
            return false;
    }
    if (cancelled && cancelled())
        return false;
    m_clock.restart();
    return true;
}

bool MusicBrainzClient::get(const QUrl &url, const QByteArray &accept, QByteArray *body,
                            QString *error, const std::function<bool()> &cancelled,
                            QString *contentType)
{
    if (error)
        error->clear();
    // Se crea aqui para que pertenezca al hilo que hace la llamada.
    QNetworkAccessManager nam;
    int attempts = 0;
    for (;;) {
        if (!waitForSlot(cancelled)) {
            if (error)
                *error = QStringLiteral("Cancelado.");
            return false;
        }

        QNetworkRequest req(url);
        req.setRawHeader("User-Agent", m_userAgent.toUtf8());
        req.setRawHeader("Accept", accept);
        req.setAttribute(QNetworkRequest::RedirectPolicyAttribute,
                         QNetworkRequest::NoLessSafeRedirectPolicy);
        req.setTransferTimeout(25000);

        QNetworkReply *reply = nam.get(req);
        QEventLoop loop;
        bool userCancelled = false;
        QTimer cancelTimer;
        cancelTimer.setInterval(80);
        QObject::connect(&cancelTimer, &QTimer::timeout, &loop, [&]() {
            if (cancelled && cancelled()) {
                userCancelled = true;
                reply->abort();
            }
        });
        QObject::connect(reply, &QNetworkReply::finished, &loop, &QEventLoop::quit);
        cancelTimer.start();
        if (!reply->isFinished())
            loop.exec();
        cancelTimer.stop();

        const QVariant statusVar = reply->attribute(QNetworkRequest::HttpStatusCodeAttribute);
        const int status = statusVar.isValid() ? statusVar.toInt() : 0;
        const QByteArray data = reply->readAll();
        const QNetworkReply::NetworkError nerr = reply->error();
        const QString nerrStr = reply->errorString();
        const QByteArray retryAfter = reply->rawHeader("Retry-After");
        const QByteArray ct = reply->header(QNetworkRequest::ContentTypeHeader).toByteArray();
        reply->deleteLater();

        if (userCancelled) {
            if (error)
                *error = QStringLiteral("Cancelado.");
            return false;
        }
        if (status >= 200 && status < 300 && nerr == QNetworkReply::NoError) {
            if (body)
                *body = data;
            if (contentType)
                *contentType = QString::fromLatin1(ct);
            return true;
        }

        // Servidor ocupado / limitado: reintentar respetando Retry-After.
        if ((status == 503 || status == 429 || status == 502) && attempts < m_maxRetries) {
            ++attempts;
            int waitMs = 1000 + 350 * attempts;
            bool ok = false;
            const int secs = retryAfter.trimmed().toInt(&ok);
            if (ok && secs > 0)
                waitMs = qBound(500, secs * 1000, 5000);
            if (!sleepInterruptible(waitMs, cancelled)) {
                if (error)
                    *error = QStringLiteral("Cancelado.");
                return false;
            }
            continue;
        }

        if (status == 404) {
            if (error)
                *error = QStringLiteral("No encontrado en MusicBrainz (404).");
        } else if (status == 503 || status == 429) {
            if (error)
                *error = QStringLiteral("MusicBrainz está ocupado ahora mismo (HTTP %1). Inténtalo de nuevo en unos segundos.").arg(status);
        } else if (status == 0) {
            if (error)
                *error = QStringLiteral("No se pudo conectar con MusicBrainz: %1").arg(nerrStr);
        } else {
            if (error)
                *error = QStringLiteral("Respuesta inesperada de MusicBrainz (HTTP %1).").arg(status);
        }
        return false;
    }
}

namespace {

bool parseJsonObject(const QByteArray &body, QJsonObject *out, QString *error)
{
    QJsonParseError pe;
    const QJsonDocument doc = QJsonDocument::fromJson(body, &pe);
    if (pe.error != QJsonParseError::NoError || !doc.isObject()) {
        if (error)
            *error = QStringLiteral("Respuesta JSON no válida de MusicBrainz.");
        return false;
    }
    *out = doc.object();
    return true;
}

} // namespace

bool MusicBrainzClient::searchReleases(const QString &luceneQuery, int limit,
                                       QList<MbRelease> *out, QString *error,
                                       const std::function<bool()> &cancelled)
{
    QUrl url(kBaseUrl + QStringLiteral("release/"));
    QUrlQuery q;
    q.addQueryItem(QStringLiteral("query"), luceneQuery);
    q.addQueryItem(QStringLiteral("fmt"), QStringLiteral("json"));
    q.addQueryItem(QStringLiteral("limit"), QString::number(qBound(1, limit, 100)));
    url.setQuery(q);

    QByteArray body;
    if (!get(url, "application/json", &body, error, cancelled))
        return false;
    QJsonObject obj;
    if (!parseJsonObject(body, &obj, error))
        return false;
    if (out)
        *out = MbParse::releaseSearchFromJson(obj);
    return true;
}

bool MusicBrainzClient::lookupRelease(const QString &mbid, MbRelease *out, QString *error,
                                      const std::function<bool()> &cancelled)
{
    if (mbid.trimmed().isEmpty()) {
        if (error)
            *error = QStringLiteral("MBID de edición vacío.");
        return false;
    }
    QUrl url(kBaseUrl + QStringLiteral("release/") + QString::fromLatin1(QUrl::toPercentEncoding(mbid.trimmed())));
    QUrlQuery q;
    q.addQueryItem(QStringLiteral("inc"),
                   QStringLiteral("recordings+artist-credits+labels+release-groups+media+genres"));
    q.addQueryItem(QStringLiteral("fmt"), QStringLiteral("json"));
    url.setQuery(q);

    QByteArray body;
    if (!get(url, "application/json", &body, error, cancelled))
        return false;
    QJsonObject obj;
    if (!parseJsonObject(body, &obj, error))
        return false;
    if (out)
        *out = MbParse::releaseFromJson(obj);
    return true;
}

bool MusicBrainzClient::searchRecordings(const QString &luceneQuery, int limit,
                                         QList<MbRecording> *out, QString *error,
                                         const std::function<bool()> &cancelled)
{
    QUrl url(kBaseUrl + QStringLiteral("recording/"));
    QUrlQuery q;
    q.addQueryItem(QStringLiteral("query"), luceneQuery);
    q.addQueryItem(QStringLiteral("fmt"), QStringLiteral("json"));
    q.addQueryItem(QStringLiteral("limit"), QString::number(qBound(1, limit, 100)));
    url.setQuery(q);

    QByteArray body;
    if (!get(url, "application/json", &body, error, cancelled))
        return false;
    QJsonObject obj;
    if (!parseJsonObject(body, &obj, error))
        return false;
    if (out)
        *out = MbParse::recordingSearchFromJson(obj);
    return true;
}

bool MusicBrainzClient::downloadCover(const QString &releaseMbid, QByteArray *data, QString *mime,
                                      QString *error, const std::function<bool()> &cancelled)
{
    QUrl url(QStringLiteral("https://coverartarchive.org/release/%1/front-500")
                 .arg(QString::fromLatin1(QUrl::toPercentEncoding(releaseMbid.trimmed()))));
    QByteArray body;
    QString ct;
    if (!get(url, "image/jpeg, image/png, */*", &body, error, cancelled, &ct))
        return false;
    if (body.isEmpty()) {
        if (error)
            *error = QStringLiteral("La portada descargada está vacía.");
        return false;
    }
    if (body.size() > kCoverLimitBytes) {
        if (error)
            *error = QStringLiteral("La portada descargada es demasiado grande.");
        return false;
    }
    QString m = ct.section(QLatin1Char(';'), 0, 0).trimmed().toLower();
    if (!m.startsWith(QLatin1String("image/"))) {
        // Detectar por la firma del archivo.
        if (body.size() >= 8 && static_cast<uchar>(body[0]) == 0x89 && body[1] == 'P' && body[2] == 'N' && body[3] == 'G')
            m = QStringLiteral("image/png");
        else
            m = QStringLiteral("image/jpeg");
    }
    if (m == QLatin1String("image/jpg"))
        m = QStringLiteral("image/jpeg");
    if (m != QLatin1String("image/jpeg") && m != QLatin1String("image/png")) {
        // Convertir a uno de los formatos que aceptan todas las etiquetas.
        // (El Cover Art Archive suele servir JPEG; si llega otro tipo, se intenta JPEG.)
        m = QStringLiteral("image/jpeg");
    }
    if (data)
        *data = body;
    if (mime)
        *mime = m;
    return true;
}
