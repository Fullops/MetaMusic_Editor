#pragma once

#include <QHash>
#include <QList>
#include <QString>
#include <QStringList>

// Detecta que un mismo autor esta escrito de varias formas: «Suzuki Airi» /
// «Airi Suzuki», «Shojo» / «Shoujo» / «Shōjo». Solo se comparan nombres con la
// misma cantidad de palabras. Un campo puede traer varios autores.
namespace ArtistNormalizer {

struct Span {
    int start = 0;
    int length = 0;
};

struct Variant {
    QString text;
    int count = 0;
};

struct Group {
    QString key;
    QList<Variant> variants; // de mas a menos frecuente
    QString proposed;        // vacio si hay empate y tiene que elegir el usuario
    bool preferred = false;  // la propuesta sale de los nombres preferidos
};

// Posicion de cada autor dentro del texto, sin separadores ni espacios.
QList<Span> split(const QString &text);

// Clave de comparacion: sin mayusculas, orden de palabras ni vocales largas.
QString key(const QString &name);

// Los dos textos nombran a los mismos autores, escritos quiza de otra forma.
bool sameNames(const QString &a, const QString &b);

// values: contenido de los campos de autor de toda la lista.
QList<Group> analyze(const QStringList &values, const QStringList &preferred);

// Sustituye cada autor que este en replacements (forma actual -> elegida) y
// deja igual los separadores y los demas.
QString apply(const QString &value, const QHash<QString, QString> &replacements);

// Anade name a los preferidos en lugar de otras formas del mismo autor.
void remember(QStringList &preferred, const QString &name);

} // namespace ArtistNormalizer
