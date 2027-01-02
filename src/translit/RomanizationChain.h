#pragma once

#include <QString>
#include <QStringList>

#include <functional>
#include <memory>
#include <vector>

#include "core/TrackFields.h"
#include "translit/GoogleRomanizer.h"
#include "translit/Romanizer.h"
#include "translit/RomanizationTypes.h"

struct RomanizationChainConfig {
    QList<EngineSetting> engines; // en orden de prioridad
    RomanizationStyle style = RomanizationStyle::HepburnAscii;
    QString webUrl;
    QString userAgent;
    QString cloudProject;
    QString dictionaryDir; // de MeCab; vacio = no disponible
};

// Un motor de conversion.
class RomanizationProvider {
public:
    virtual ~RomanizationProvider() = default;
    virtual RomanizationEngine engine() const = 0;
    // Devuelve false si no aporta nada.
    virtual bool convert(const QString &value, const RomanizerOptions &options, QString *out,
                         QStringList *warnings) = 0;
    virtual void beginOperation() {}
    virtual void beginTrack() {}
    virtual void setCancelCheck(std::function<bool()>) {}
    virtual bool failed() const { return false; }
    virtual bool canceled() const { return false; }
    virtual QString lastError() const { return QString(); }
};

// Recorre los motores activos en orden: cada uno convierte lo que puede y el
// siguiente recibe el resto. Si un motor web falla, se omite hasta la proxima
// operacion y siguen los demas.
class RomanizationChain {
public:
    RomanizationChain();
    ~RomanizationChain();

    static QString engineName(RomanizationEngine engine);
    static bool isOnline(RomanizationEngine engine) { return engine != RomanizationEngine::Local; }

    // Devuelve false si no queda ningun motor utilizable; en *error, el motivo.
    bool configure(const RomanizationChainConfig &config, QString *error = nullptr);
    bool isReady() const { return !m_providers.empty(); }
    bool usesOnline() const;
    QString dictionaryDir() const { return m_dictionaryDir; } // vacio si MeCab no se usa

    void beginOperation();
    void beginTrack();
    void setCancelCheck(const std::function<bool()> &check);

    // Convierte un campo de track. Devuelve false si no cambia.
    bool convert(const TrackFields &track, Field field, const RomanizerOptions &options,
                 QString *out, QStringList *warnings = nullptr);

    bool canceled() const { return m_canceled; }
    // Todos los motores activos han fallado en esta operacion.
    bool exhausted() const;
    // Fallos de esta operacion, uno por motor.
    QStringList errors() const;

private:
    std::vector<std::unique_ptr<RomanizationProvider>> m_providers;
    QString m_dictionaryDir;
    bool m_canceled = false;
};
