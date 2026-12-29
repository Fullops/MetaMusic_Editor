#pragma once

#include <QString>
#include <QStringList>

// Localizacion de recursos y datos de la aplicacion. Soporta modo portable
// (archivo portable.flag junto al ejecutable) y modo instalado.
namespace AppPaths {

QString appDir();
bool isPortable();

// Carpeta donde se guardan settings.ini y corrections.json.
// En modo portable es la carpeta del ejecutable.
QString configDir();
QString settingsFile();
QString correctionsFile();

// Candidatos a contener el diccionario ipadic, en orden de prioridad.
QStringList dictionaryCandidates();

bool isValidDictionary(const QString &dir);

// Devuelve la carpeta del diccionario a usar: la personalizada si es valida;
// si no, el primer candidato valido; cadena vacia si no hay ninguno.
QString resolveDictionary(const QString &customDir);

QString version();

} // namespace AppPaths
