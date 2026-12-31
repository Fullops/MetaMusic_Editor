#include "translit/GoogleRomanizer.h"

#include <QDir>
#include <QEventLoop>
#include <QFileInfo>
#include <QJsonArray>
#include <QJsonDocument>
#include <QJsonObject>
#include <QNetworkAccessManager>
#include <QNetworkReply>
#include <QNetworkRequest>
#include <QProcess>
#include <QRandomGenerator>
#include <QRegularExpression>
#include <QStandardPaths>
#include <QTimer>
#include <QUrlQuery>

#include <memory>

namespace {

constexpr int kRequestTimeoutMs = 15000;
constexpr qint64 kTokenLifetimeMs = 45 * 60 * 1000; // los de gcloud duran 1 h

// "Tōkyō" -> "Tokyo"
QString stripDiacritics(const QString &s)
{
    const QString d = s.normalized(QString::NormalizationForm_D);
    QString out;
    out.reserve(d.size());
    for (QChar ch : d) {
        if (ch.category() != QChar::Mark_NonSpacing)
            out += ch;
    }
    return out.normalized(QString::NormalizationForm_C);
}

#ifdef Q_OS_WIN
QString findGcloud()
{
    const QString inPath = QStandardPaths::findExecutable(QStringLiteral("gcloud"));
    if (!inPath.isEmpty())
        return inPath;
    // Rutas del instalador oficial, por si no se anadio al PATH.
    for (const char *var : { "LOCALAPPDATA", "ProgramFiles(x86)", "ProgramFiles" }) {
        const QString base = qEnvironmentVariable(var);
        const QString path = QDir(base).filePath(QStringLiteral("Google/Cloud SDK/google-cloud-sdk/bin/gcloud.cmd"));
        if (!base.isEmpty() && QFileInfo::exists(path))
            return path;
    }
    return QString();
}

QString gcloudToken(QString *error)
{
    const QString gcloud = findGcloud();
    if (gcloud.isEmpty()) {
        *error = QStringLiteral("No se encontró Google Cloud CLI (gcloud). Instálalo y ejecuta «gcloud auth login».");
        return QString();
    }
    QProcess process;
    QEventLoop loop;
    QObject::connect(&process, &QProcess::finished, &loop, &QEventLoop::quit);
    QObject::connect(&process, &QProcess::errorOccurred, &loop, &QEventLoop::quit);
    QTimer::singleShot(30000, &loop, &QEventLoop::quit);
    process.start(gcloud, { QStringLiteral("auth"), QStringLiteral("print-access-token"), QStringLiteral("--quiet") });
    if (process.state() != QProcess::NotRunning)
        loop.exec(QEventLoop::ExcludeUserInputEvents);
    if (process.state() != QProcess::NotRunning) {
        process.kill();
        process.waitForFinished(2000);
        *error = QStringLiteral("gcloud no respondió a tiempo.");
        return QString();
    }
    const QString token = QString::fromLatin1(process.readAllStandardOutput()).trimmed();
    if (process.exitCode() != 0 || token.isEmpty()) {
        *error = QStringLiteral("gcloud no entregó un token. Ejecuta «gcloud auth login» y vuelve a intentarlo.");
        return QString();
    }
    return token;
}
#endif

} // namespace

bool GoogleRomanizer::cloudAvailable()
{
#ifdef Q_OS_WIN
    return true;
#else
    return false;
#endif
}

QString GoogleRomanizer::defaultWebUrl()
{
    return QStringLiteral("https://translate.google.com");
}

QString GoogleRomanizer::defaultUserAgent()
{
    return QStringLiteral("Mozilla/5.0 (Windows NT 10.0; Win64; x64)");
}

bool GoogleRomanizer::isAllowedUrl(const QUrl &url)
{
    if (!url.isValid() || url.host().isEmpty())
        return false;
    if (url.scheme() == QLatin1String("https"))
        return true;
    return url.scheme() == QLatin1String("http")
           && (url.host() == QLatin1String("127.0.0.1") || url.host() == QLatin1String("localhost"));
}

void GoogleRomanizer::configure(const GoogleRomanizerConfig &config)
{
    m_config = config;
    m_cache.clear();
    m_unreadable.clear();
    m_error.clear();
    m_canceled = false;
    m_token.clear();
}

bool GoogleRomanizer::romanize(const QString &text, QString *out)
{
    if (failed() || m_unreadable.contains(text))
        return false;
    const auto cached = m_cache.constFind(text);
    if (cached != m_cache.constEnd()) {
        *out = cached.value();
        return true;
    }

    QString result;
    bool ok = false;
    if (m_config.engine == RomanizationEngine::GoogleWeb)
        ok = romanizeWeb(text, &result);
    else if (m_config.engine == RomanizationEngine::GoogleCloud && cloudAvailable())
        ok = romanizeCloud(text, &result);
    else
        m_error = QStringLiteral("Ese motor de romanización no está disponible en este sistema.");
    if (!ok)
        return false;

    // La mayuscula inicial la decide despues el ajuste de la aplicacion.
    result = result.trimmed().toLower();
    // Google marca las silabas compuestas extranjeras con «~»: デュ -> "de~yu".
    if (!text.contains(QLatin1Char('~')) && !text.contains(QChar(0x301C))) {
        static const QRegularExpression smallKana(QStringLiteral("([b-df-hj-np-tv-z])[eu]~(y?[aiueo])"));
        result.replace(smallKana, QStringLiteral("\\1\\2"));
    }
    if (m_config.style == RomanizationStyle::HepburnAscii)
        result = stripDiacritics(result);
    m_cache.insert(text, result);
    *out = result;
    return true;
}

bool GoogleRomanizer::romanizeWeb(const QString &text, QString *out)
{
    QUrl url(m_config.webUrl.trimmed().isEmpty() ? defaultWebUrl() : m_config.webUrl.trimmed());
    if (!isAllowedUrl(url)) {
        m_error = QStringLiteral("La URL de Google Translate no es válida (debe empezar por https://).");
        return false;
    }
    // Basta con indicar la pagina: se anade la ruta de la consulta.
    if (url.path().isEmpty() || url.path() == QLatin1String("/"))
        url.setPath(QStringLiteral("/translate_a/single"));
    // Se respetan los parametros que ya traiga la URL configurada.
    QUrlQuery query(url);
    const auto addDefault = [&query](const char *key, const char *value) {
        if (!query.hasQueryItem(QLatin1String(key)))
            query.addQueryItem(QLatin1String(key), QLatin1String(value));
    };
    addDefault("client", "gtx");
    addDefault("sl", "ja");
    addDefault("tl", "en");
    if (!query.hasQueryItem(QStringLiteral("dt"))) {
        query.addQueryItem(QStringLiteral("dt"), QStringLiteral("t"));
        query.addQueryItem(QStringLiteral("dt"), QStringLiteral("rm"));
    }
    query.addQueryItem(QStringLiteral("q"), QString::fromLatin1(QUrl::toPercentEncoding(text)));
    url.setQuery(query);

    QNetworkRequest request(url);
    request.setHeader(QNetworkRequest::UserAgentHeader,
                      m_config.userAgent.trimmed().isEmpty() ? defaultUserAgent() : m_config.userAgent.trimmed());
    if (!waitBeforeWebRequest())
        return false;
    QByteArray reply;
    const bool sent = send(request, nullptr, &reply);
    m_lastWebRequest.start();
    if (!sent)
        return false;

    // [[["traduccion","original",...], [null,null,"romaji destino","romaji origen"]], ...]
    const QJsonArray sentences = QJsonDocument::fromJson(reply).array().at(0).toArray();
    QString romaji;
    for (const QJsonValue &v : sentences) {
        const QJsonArray entry = v.toArray();
        if (entry.at(0).isNull())
            romaji += entry.at(3).toString();
    }
    if (sentences.isEmpty()) {
        m_error = QStringLiteral("La respuesta no es de Google Translate. Revisa la URL configurada.");
        return false;
    }
    if (romaji.trimmed().isEmpty()) {
        m_unreadable.insert(text);
        return false;
    }
    *out = romaji;
    return true;
}

// Al cambiar de cancion deja pasar entre 1 y 5 s (al azar) desde la consulta
// anterior.
bool GoogleRomanizer::waitBeforeWebRequest()
{
    qint64 pause = 0;
    if (m_pauseDue && m_lastWebRequest.isValid() && m_maxDelayMs > 0) {
        pause = QRandomGenerator::global()->bounded(m_minDelayMs, m_maxDelayMs + 1)
                - m_lastWebRequest.elapsed();
    }
    m_pauseDue = false;
    if (pause > 0) {
        QEventLoop loop;
        QTimer::singleShot(static_cast<int>(pause), &loop, &QEventLoop::quit);
        QTimer poll;
        QObject::connect(&poll, &QTimer::timeout, &loop, [this, &loop]() {
            if (m_cancelCheck && m_cancelCheck())
                loop.quit();
        });
        poll.start(50);
        loop.exec(m_cancelCheck ? QEventLoop::AllEvents : QEventLoop::ExcludeUserInputEvents);
    }
    if (m_cancelCheck && m_cancelCheck()) {
        m_canceled = true;
        return false;
    }
    return true;
}

bool GoogleRomanizer::romanizeCloud(const QString &text, QString *out)
{
    static const QRegularExpression projectId(QStringLiteral("\\A[a-z0-9][a-z0-9.:-]*\\z"));
    const QString project = m_config.cloudProject.trimmed();
    if (!projectId.match(project).hasMatch()) {
        m_error = QStringLiteral("Indica el ID del proyecto de Google Cloud en Ajustes → Motor.");
        return false;
    }
    const QString token = accessToken();
    if (token.isEmpty())
        return false;

    QNetworkRequest request(QUrl(QStringLiteral("%1/v3/projects/%2/locations/global:romanizeText")
                                     .arg(m_cloudBaseUrl, project)));
    request.setHeader(QNetworkRequest::ContentTypeHeader, QStringLiteral("application/json; charset=utf-8"));
    request.setRawHeader("Authorization", "Bearer " + token.toLatin1());
    request.setRawHeader("x-goog-user-project", project.toLatin1());
    const QJsonObject body{ { QStringLiteral("contents"), QJsonArray{ text } },
                            { QStringLiteral("sourceLanguageCode"), QStringLiteral("ja") } };
    const QByteArray payload = QJsonDocument(body).toJson(QJsonDocument::Compact);
    QByteArray reply;
    if (!send(request, &payload, &reply))
        return false;

    const QJsonArray results = QJsonDocument::fromJson(reply).object()
                                   .value(QStringLiteral("romanizations")).toArray();
    if (results.isEmpty()) {
        m_error = QStringLiteral("La respuesta de Google Cloud no es la esperada.");
        return false;
    }
    const QString romaji = results.at(0).toObject().value(QStringLiteral("romanizedText")).toString();
    if (romaji.trimmed().isEmpty()) {
        m_unreadable.insert(text);
        return false;
    }
    *out = romaji;
    return true;
}

QString GoogleRomanizer::accessToken()
{
    if (!m_token.isEmpty() && m_tokenAge.elapsed() < kTokenLifetimeMs)
        return m_token;
    QString error;
    if (m_tokenProvider) {
        m_token = m_tokenProvider(&error);
    } else {
#ifdef Q_OS_WIN
        m_token = gcloudToken(&error);
#else
        m_token.clear();
#endif
    }
    if (m_token.isEmpty())
        m_error = error.isEmpty() ? QStringLiteral("No se pudo obtener un token de Google Cloud.") : error;
    else
        m_tokenAge.start();
    return m_token;
}

bool GoogleRomanizer::send(const QNetworkRequest &base, const QByteArray *body, QByteArray *out)
{
    QNetworkRequest request(base);
    request.setTransferTimeout(kRequestTimeoutMs);
    // Sin redirecciones a http ni a otro servidor con el token.
    request.setAttribute(QNetworkRequest::RedirectPolicyAttribute, QNetworkRequest::SameOriginRedirectPolicy);

    QNetworkAccessManager manager;
    const std::unique_ptr<QNetworkReply> reply(body ? manager.post(request, *body) : manager.get(request));
    QEventLoop loop;
    QObject::connect(reply.get(), &QNetworkReply::finished, &loop, &QEventLoop::quit);
    if (!reply->isFinished())
        loop.exec(QEventLoop::ExcludeUserInputEvents);

    const int status = reply->attribute(QNetworkRequest::HttpStatusCodeAttribute).toInt();
    if (status == 429) {
        m_error = QStringLiteral("Google rechazó la petición por exceso de consultas automáticas (HTTP 429). "
                                 "Espera un rato o usa otro motor.");
        return false;
    }
    if (status == 413 || status == 414)
        return false; // ese texto es demasiado largo; los demas si caben
    if (reply->error() != QNetworkReply::NoError || status != 200) {
        // Cloud explica el motivo en el cuerpo (API sin activar, permisos...).
        QString detail = QJsonDocument::fromJson(reply->readAll()).object()
                             .value(QStringLiteral("error")).toObject()
                             .value(QStringLiteral("message")).toString();
        if (detail.isEmpty())
            detail = status > 0 ? QStringLiteral("HTTP %1").arg(status) : reply->errorString();
        m_error = QStringLiteral("La petición a Google falló: %1").arg(detail);
        return false;
    }
    *out = reply->readAll();
    return true;
}
