#pragma once

#include <QJsonDocument>
#include <QJsonObject>
#include <QList>
#include <QPair>
#include <QString>

#include "app/Settings.h"

// Exportacion e importacion de la configuracion (JSON) y de las correcciones
// (JSON o CSV). Nada se modifica hasta que la validacion completa termina bien.
namespace ConfigTransfer {

constexpr int kFormat = 1;

// --- Configuracion ---------------------------------------------------------
// JSON completo (con cabecera app/kind/format) para exportar o comparar.
QJsonObject settingsDocument(const Settings &s);
// Exporta/importa el documento completo. Al importar, `io` se usa como base
// para los valores que no vengan en el archivo (p. ej. rutas de ultima sesion,
// que nunca se exportan) y solo se sobrescribe si todo es valido.
bool exportSettings(const QString &path, const Settings &s, QString *error = nullptr);
bool importSettings(const QString &path, Settings *io, QString *error = nullptr);
// Capa de validacion sin acceso a disco. `root` es el objeto raiz del JSON.
bool settingsFromJson(const QJsonObject &root, Settings *io, QString *error = nullptr);

// --- Correcciones ----------------------------------------------------------
// Documento JSON con cabecera app/kind/format.
QJsonObject correctionsDocument(const QList<QPair<QString, QString>> &list);
// Acepta el documento nuevo o el formato antiguo (array simple).
bool correctionsFromJson(const QJsonDocument &doc, QList<QPair<QString, QString>> *out,
                         QString *error = nullptr);
bool exportCorrectionsJson(const QString &path, const QList<QPair<QString, QString>> &list,
                           QString *error = nullptr);
// CSV UTF-8 con BOM: cabecera "from,to" y comillas RFC 4180 cuando hace falta.
bool exportCorrectionsCsv(const QString &path, const QList<QPair<QString, QString>> &list,
                          QString *error = nullptr);
// Detecta JSON o CSV por la extension (o por el contenido si es .txt).
bool importCorrections(const QString &path, QList<QPair<QString, QString>> *out,
                       QString *error = nullptr);
bool parseCorrectionsCsv(const QByteArray &data, QList<QPair<QString, QString>> *out,
                         QString *error = nullptr);
QByteArray correctionsToCsv(const QList<QPair<QString, QString>> &list);

// Fusiona correcciones. Con replace=true se sustituyen por las importadas; con
// replace=false se conservan las existentes y solo se anaden las nuevas.
// En ambos casos se eliminan duplicados (mismo texto original).
QList<QPair<QString, QString>> mergeCorrections(const QList<QPair<QString, QString>> &existing,
                                                const QList<QPair<QString, QString>> &imported,
                                                bool replace);

// Nombres preferidos de autores: JSON o CSV de una columna (name).
bool exportNames(const QString &path, const QStringList &names, QString *error = nullptr);
bool importNames(const QString &path, QStringList *out, QString *error = nullptr);
// Dos formas del mismo autor no conviven: al anadir se conserva la existente.
QStringList mergeNames(const QStringList &existing, const QStringList &imported, bool replace);

} // namespace ConfigTransfer
