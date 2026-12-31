#pragma once

#include <QList>
#include <QPair>
#include <QString>
#include <QStringList>

#include <functional>

#include "translit/RomanizationTypes.h"

namespace MeCab {
class Tagger;
}

struct RomanizerOptions {
    RomanizationStyle style = RomanizationStyle::HepburnAscii;
    Capitalization capitalization = Capitalization::FirstLetter;
    QList<QPair<QString, QString>> corrections; // texto original -> romaji
};

// Convierte texto japones (kanji y kana) a romaji usando MeCab + ipadic y
// correcciones del usuario. No es thread-safe: cada hilo debe usar su instancia.
class Romanizer {
public:
    Romanizer();
    ~Romanizer();
    Romanizer(const Romanizer &) = delete;
    Romanizer &operator=(const Romanizer &) = delete;

    // Inicializa MeCab con el diccionario indicado. Devuelve false y explica el
    // motivo en *error si no se puede cargar.
    bool init(const QString &dictionaryDir, QString *error = nullptr);
    bool isReady() const { return m_tagger != nullptr || m_backend; }
    // Sustituye a MeCab para leer los tramos japoneses (correcciones y
    // mayusculas se siguen aplicando aqui). Vacio = MeCab. Si devuelve false,
    // el tramo se deja como estaba.
    using Backend = std::function<bool(const QString &run, QString *romaji)>;
    void setBackend(Backend backend) { m_backend = std::move(backend); }
    QString dictionaryDir() const { return m_dictDir; }

    // Romaniza un texto. Lo que no es japones se conserva intacto. Los tokens
    // japoneses sin lectura fiable se dejan tal cual y se anotan en *warnings.
    QString romanize(const QString &text, const RomanizerOptions &options,
                     QStringList *warnings = nullptr);

private:
    QString transliterateRun(const QString &run, RomanizationStyle style,
                             QStringList *warnings);
    MeCab::Tagger *m_tagger = nullptr;
    QString m_dictDir;
    Backend m_backend;
};
