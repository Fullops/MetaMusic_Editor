#pragma once

#include <QList>
#include <QString>
#include <QStringList>

#include "translit/GoogleRomanizer.h"
#include "translit/RomanizationTypes.h"

// Lista de motores en orden de prioridad y como se guarda.
namespace EngineList {

inline QString key(RomanizationEngine engine)
{
    switch (engine) {
    case RomanizationEngine::Local:       return QStringLiteral("mecab");
    case RomanizationEngine::GoogleWeb:   return QStringLiteral("googleWeb");
    case RomanizationEngine::GoogleCloud: return QStringLiteral("googleCloud");
    }
    return QString();
}

// order y enabled: claves. Los motores que falten se anaden desactivados, los
// repetidos o desconocidos se descartan y, sin ninguno activo, se usa MeCab.
inline QList<EngineSetting> fromKeys(const QStringList &order, const QStringList &enabled)
{
    QList<RomanizationEngine> all = { RomanizationEngine::Local, RomanizationEngine::GoogleWeb };
    if (GoogleRomanizer::cloudAvailable())
        all << RomanizationEngine::GoogleCloud;

    QList<EngineSetting> list;
    const auto add = [&](RomanizationEngine engine) {
        for (const EngineSetting &s : std::as_const(list)) {
            if (s.engine == engine)
                return;
        }
        list.append({ engine, enabled.contains(key(engine)) });
    };
    for (const QString &name : order) {
        for (RomanizationEngine engine : std::as_const(all)) {
            if (key(engine) == name)
                add(engine);
        }
    }
    for (RomanizationEngine engine : std::as_const(all))
        add(engine);

    for (const EngineSetting &s : std::as_const(list)) {
        if (s.enabled)
            return list;
    }
    for (EngineSetting &s : list) {
        if (s.engine == RomanizationEngine::Local)
            s.enabled = true;
    }
    return list;
}

// El unico motor que elegian las versiones anteriores a la 1.9.
inline QList<EngineSetting> fromSingle(RomanizationEngine engine)
{
    return fromKeys({}, { key(engine) });
}

inline QStringList order(const QList<EngineSetting> &list)
{
    QStringList out;
    for (const EngineSetting &s : list)
        out << key(s.engine);
    return out;
}

inline QStringList enabled(const QList<EngineSetting> &list)
{
    QStringList out;
    for (const EngineSetting &s : list) {
        if (s.enabled)
            out << key(s.engine);
    }
    return out;
}

} // namespace EngineList
