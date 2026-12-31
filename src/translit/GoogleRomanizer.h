#pragma once

#include <QElapsedTimer>
#include <QHash>
#include <QSet>
#include <QString>
#include <QUrl>

#include <functional>

#include "translit/RomanizationTypes.h"

class QNetworkRequest;

struct GoogleRomanizerConfig {
    RomanizationEngine engine = RomanizationEngine::Local;
    RomanizationStyle style = RomanizationStyle::HepburnAscii;
    QString webUrl;
    QString userAgent;
    QString cloudProject;
};

// Romaniza un tramo de texto japones con Google, por la web de Google Translate
// (no oficial) o por Cloud Translation v3 (solo Windows, token de gcloud).
// Las llamadas son sincronas: no atienden la entrada del usuario mientras duran.
class GoogleRomanizer {
public:
    // La via de Google Cloud depende de Google Cloud CLI y solo se ofrece en Windows.
    static bool cloudAvailable();
    static QString defaultWebUrl();
    static QString defaultUserAgent();
    // https siempre; http solo hacia el propio equipo.
    static bool isAllowedUrl(const QUrl &url);

    void configure(const GoogleRomanizerConfig &config);

    // romanize() devuelve false en dos casos: Google no tiene romanizacion para
    // ese texto (failed() sigue en false y se puede continuar con los demas) o
    // la consulta fallo (failed()).

    // Olvida el error anterior. Tras un fallo no se hacen mas peticiones hasta
    // la siguiente operacion, para no insistir contra un bloqueo.
    void beginOperation()
    {
        m_error.clear();
        m_canceled = false;
        m_pauseDue = false;
        m_cancelCheck = {};
    }
    // Al pasar a otra cancion de una lista: su primera consulta a la web esperara.
    // Las consultas de una misma cancion van seguidas.
    void beginTrack() { m_pauseDue = true; }
    // failed() tambien es cierto si el usuario cancelo; entonces no hay mensaje.
    bool failed() const { return m_canceled || !m_error.isEmpty(); }
    bool canceled() const { return m_canceled; }
    QString lastError() const { return m_error; }

    bool romanize(const QString &text, QString *out);

    // Pausa aleatoria entre canciones (solo en la web), para evitar bloqueos.
    void setWebDelayRange(int minMs, int maxMs)
    {
        m_minDelayMs = minMs;
        m_maxDelayMs = maxMs;
    }
    // Permite cancelar durante las pausas. Solo debe usarse con un dialogo modal
    // abierto, porque mientras se espera se atiende tambien la entrada del usuario.
    void setCancelCheck(std::function<bool()> check) { m_cancelCheck = std::move(check); }

    // Para las pruebas: servidor de Cloud y origen del token alternativos.
    void setCloudBaseUrl(const QString &url) { m_cloudBaseUrl = url; }
    void setTokenProvider(std::function<QString(QString *)> provider) { m_tokenProvider = std::move(provider); }

private:
    bool romanizeWeb(const QString &text, QString *out);
    bool romanizeCloud(const QString &text, QString *out);
    bool waitBeforeWebRequest();
    QString accessToken();
    bool send(const QNetworkRequest &request, const QByteArray *body, QByteArray *reply);

    GoogleRomanizerConfig m_config;
    QHash<QString, QString> m_cache;
    QSet<QString> m_unreadable; // textos sin romanizacion: no se vuelven a pedir
    QString m_error;
    QString m_cloudBaseUrl = QStringLiteral("https://translation.googleapis.com");
    std::function<QString(QString *)> m_tokenProvider;
    QString m_token;
    QElapsedTimer m_tokenAge;
    QElapsedTimer m_lastWebRequest; // sin iniciar hasta la primera consulta
    int m_minDelayMs = 1000;
    int m_maxDelayMs = 5000;
    std::function<bool()> m_cancelCheck;
    bool m_canceled = false;
    bool m_pauseDue = false;
};
