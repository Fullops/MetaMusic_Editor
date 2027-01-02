#include "translit/RomanizationChain.h"

#include <algorithm>

#include "translit/ArtistCredits.h"
#include "translit/JapaneseDetector.h"

namespace {

bool isArtistField(Field field)
{
    return field == Field::Artist || field == Field::AlbumArtist;
}

// MeCab o Google: las correcciones, los espacios y las mayusculas los aplica Romanizer.
class TextProvider : public RomanizationProvider {
public:
    TextProvider(RomanizationEngine engine) : m_engine(engine) {}

    bool initMeCab(const QString &dictionaryDir, QString *error)
    {
        return m_romanizer.init(dictionaryDir, error);
    }
    void initGoogle(const GoogleRomanizerConfig &config)
    {
        m_google.configure(config);
        m_romanizer.setBackend([this](const QString &run, QString *romaji) {
            return m_google.romanize(run, romaji);
        });
    }

    RomanizationEngine engine() const override { return m_engine; }
    void beginOperation() override { m_google.beginOperation(); }
    void beginTrack() override { m_google.beginTrack(); }
    void setCancelCheck(std::function<bool()> check) override { m_google.setCancelCheck(std::move(check)); }
    bool failed() const override { return m_google.failed(); }
    bool canceled() const override { return m_google.canceled(); }
    QString lastError() const override { return m_google.lastError(); }

    bool convert(const QString &value, const RomanizerOptions &options, QString *out,
                 QStringList *warnings) override
    {
        *out = m_romanizer.romanize(value, options, warnings);
        return !out->isEmpty();
    }

private:
    RomanizationEngine m_engine;
    Romanizer m_romanizer;
    GoogleRomanizer m_google;
};

} // namespace

RomanizationChain::RomanizationChain() = default;
RomanizationChain::~RomanizationChain() = default;

QString RomanizationChain::engineName(RomanizationEngine engine)
{
    switch (engine) {
    case RomanizationEngine::Local:       return QStringLiteral("MeCab (en este equipo, sin conexión)");
    case RomanizationEngine::GoogleWeb:   return QStringLiteral("Google Translate (web, no oficial)");
    case RomanizationEngine::GoogleCloud: return QStringLiteral("Google Cloud Translation (API oficial)");
    }
    return QString();
}

bool RomanizationChain::configure(const RomanizationChainConfig &config, QString *error)
{
    m_providers.clear();
    m_dictionaryDir.clear();
    m_canceled = false;
    QString problem;

    for (const EngineSetting &setting : config.engines) {
        if (!setting.enabled)
            continue;
        const RomanizationEngine engine = setting.engine;
        auto provider = std::make_unique<TextProvider>(engine);
        if (engine == RomanizationEngine::Local) {
            if (config.dictionaryDir.isEmpty()) {
                problem = QStringLiteral("No se encontró el diccionario de MeCab.");
                continue;
            }
            if (!provider->initMeCab(config.dictionaryDir, &problem))
                continue;
            m_dictionaryDir = config.dictionaryDir;
        } else {
            if (engine == RomanizationEngine::GoogleCloud && !GoogleRomanizer::cloudAvailable())
                continue;
            provider->initGoogle({ engine, config.style, config.webUrl, config.userAgent, config.cloudProject });
        }
        m_providers.push_back(std::move(provider));
    }

    if (error)
        *error = !problem.isEmpty() ? problem
                 : isReady()        ? QString()
                                    : QStringLiteral("No hay ningún motor activado.");
    return isReady();
}

bool RomanizationChain::usesOnline() const
{
    return std::any_of(m_providers.begin(), m_providers.end(),
                       [](const auto &p) { return isOnline(p->engine()); });
}

void RomanizationChain::beginOperation()
{
    m_canceled = false;
    for (const auto &p : m_providers)
        p->beginOperation();
}

void RomanizationChain::beginTrack()
{
    for (const auto &p : m_providers)
        p->beginTrack();
}

void RomanizationChain::setCancelCheck(const std::function<bool()> &check)
{
    for (const auto &p : m_providers)
        p->setCancelCheck(check);
}

bool RomanizationChain::convert(const TrackFields &track, Field field, const RomanizerOptions &options,
                                QString *out, QStringList *warnings)
{
    const QString original = Fields::text(track, field);
    if (m_canceled || !hasJapanese(original))
        return false;
    QString value = isArtistField(field) ? ArtistCredits::performers(original) : original;

    QStringList pending; // avisos del ultimo motor que los dio
    for (const auto &p : m_providers) {
        if (!hasJapanese(value))
            break;
        if (p->failed())
            continue;
        QString converted;
        QStringList found;
        const bool ok = p->convert(value, options, &converted, &found);
        if (p->canceled()) {
            m_canceled = true;
            return false;
        }
        if (p->failed())
            continue; // lo que haya devuelto puede estar a medias
        if (!found.isEmpty())
            pending = found;
        if (ok)
            value = converted;
    }

    if (warnings && hasJapanese(value))
        *warnings << pending;
    if (value.isEmpty() || value == original)
        return false;
    *out = value;
    return true;
}

bool RomanizationChain::exhausted() const
{
    return isReady() && std::all_of(m_providers.begin(), m_providers.end(),
                                    [](const auto &p) { return p->failed(); });
}

QStringList RomanizationChain::errors() const
{
    QStringList out;
    for (const auto &p : m_providers) {
        if (!p->lastError().isEmpty())
            out << QStringLiteral("%1: %2").arg(engineName(p->engine()), p->lastError());
    }
    return out;
}
