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
// Solo para pruebas y utilidades de desarrollo: usa esta carpeta en lugar de la
// del usuario, para no leer ni borrar sus ajustes.
void setConfigDirOverride(const QString &dir);
QString settingsFile();
QString correctionsFile();
// Copia de recuperacion automatica de la sesion/proyecto abierto.
QString recoveryFile();

// En modo instalado (no portable), si todavia no existen ajustes con el nombre
// nuevo pero si con el nombre antiguo de la aplicacion
// ("Modificador de Metadatos"), copia settings.ini y corrections.json una sola
// vez. Devuelve true si se migro algo.
bool migrateLegacyConfigIfNeeded();

// Candidatos a contener el diccionario ipadic, en orden de prioridad.
QStringList dictionaryCandidates();

bool isValidDictionary(const QString &dir);

// Devuelve la carpeta del diccionario a usar: la personalizada si es valida;
// si no, el primer candidato valido; cadena vacia si no hay ninguno.
QString resolveDictionary(const QString &customDir);

QString version();

} // namespace AppPaths
