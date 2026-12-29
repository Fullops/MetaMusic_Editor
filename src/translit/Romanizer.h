#pragma once

#include <QList>
#include <QPair>
#include <QString>
#include <QStringList>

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
    bool isReady() const { return m_tagger != nullptr; }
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
};
