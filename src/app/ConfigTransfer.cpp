#include "app/ConfigTransfer.h"

#include <QDir>
#include <QFile>
#include <QFileInfo>
#include <QJsonArray>
#include <QJsonParseError>
#include <QJsonValue>
#include <QSaveFile>
#include <QSet>

#include <cmath>

#include "core/ArtistNormalizer.h"
#include "core/Converter.h"
#include "translit/EngineList.h"

namespace {

bool fail(QString *error, const QString &message)
{
    if (error)
        *error = message;
    return false;
}

bool writeDocument(const QString &path, const QJsonDocument &doc, QString *error)
{
    const QFileInfo fi(path);
    if (!fi.absolutePath().isEmpty())
        QDir().mkpath(fi.absolutePath());
    QSaveFile f(path);
    if (!f.open(QIODevice::WriteOnly))
        return fail(error, QStringLiteral("No se pudo abrir «%1» para escribir.").arg(QDir::toNativeSeparators(path)));
    f.write(doc.toJson(QJsonDocument::Indented));
    if (!f.commit())
        return fail(error, QStringLiteral("No se pudo guardar «%1».").arg(QDir::toNativeSeparators(path)));
    return true;
}

bool readBool(const QJsonObject &o, const QString &key, bool &dst, const QString &where, QString *error)
{
    if (!o.contains(key))
        return true;
    const QJsonValue v = o.value(key);
    if (!v.isBool())
        return fail(error, QStringLiteral("«%1.%2» debe ser true o false.").arg(where, key));
    dst = v.toBool();
    return true;
}

bool readInt(const QJsonObject &o, const QString &key, int minValue, int maxValue, int &dst,
             const QString &where, QString *error)
{
    if (!o.contains(key))
        return true;
    const QJsonValue v = o.value(key);
    if (!v.isDouble())
        return fail(error, QStringLiteral("«%1.%2» debe ser un número entero.").arg(where, key));
    const double d = v.toDouble();
    if (std::floor(d) != d || d < minValue || d > maxValue)
        return fail(error, QStringLiteral("«%1.%2» debe ser un entero entre %3 y %4.")
                               .arg(where, key).arg(minValue).arg(maxValue));
    dst = static_cast<int>(d);
    return true;
}

bool readString(const QJsonObject &o, const QString &key, QString &dst, const QString &where, QString *error)
{
    if (!o.contains(key))
        return true;
    const QJsonValue v = o.value(key);
    if (!v.isString())
        return fail(error, QStringLiteral("«%1.%2» debe ser texto.").arg(where, key));
    dst = v.toString();
    return true;
}

bool groupObject(const QJsonObject &parent, const QString &key, QJsonObject *out, bool *present, QString *error)
{
    *present = parent.contains(key);
    if (!*present)
        return true;
    const QJsonValue v = parent.value(key);
    if (!v.isObject())
        return fail(error, QStringLiteral("«%1» debe ser un objeto.").arg(key));
    *out = v.toObject();
    return true;
}

QString csvField(const QString &value)
{
    if (value.contains(QLatin1Char(',')) || value.contains(QLatin1Char('"'))
        || value.contains(QLatin1Char('\n')) || value.contains(QLatin1Char('\r'))) {
        QString escaped = value;
        escaped.replace(QLatin1String("\""), QLatin1String("\"\""));
        return QLatin1Char('"') + escaped + QLatin1Char('"');
    }
    return value;
}

} // namespace

namespace ConfigTransfer {

QJsonObject settingsDocument(const Settings &s)
{
    QJsonObject root;
    root.insert(QStringLiteral("app"), QStringLiteral("MetaMusicEditor"));
    root.insert(QStringLiteral("kind"), QStringLiteral("settings"));
    root.insert(QStringLiteral("format"), kFormat);

    QJsonObject body;
    {
        QJsonObject o;
        o.insert(QStringLiteral("fontScale"), s.fontScale);
        o.insert(QStringLiteral("iconScale"), s.iconScale);
        body.insert(QStringLiteral("appearance"), o);
    }
    {
        QJsonObject o;
        o.insert(QStringLiteral("romanStyle"), static_cast<int>(s.style));
        o.insert(QStringLiteral("capitalization"), static_cast<int>(s.capitalization));
        o.insert(QStringLiteral("omitReview"), s.omitReview);
        o.insert(QStringLiteral("dictDir"), s.dictDir);
        o.insert(QStringLiteral("confirmRemoveFromList"), s.confirmRemoveFromList);
        o.insert(QStringLiteral("autoSaveRecovery"), s.autoSaveRecovery);
        body.insert(QStringLiteral("general"), o);
    }
    {
        QJsonObject o;
        o.insert(QStringLiteral("preferred"), QJsonArray::fromStringList(s.preferredNames));
        body.insert(QStringLiteral("artists"), o);
    }
    {
        // El proyecto de Google Cloud es de cada usuario y no se exporta.
        QJsonObject o;
        o.insert(QStringLiteral("webUrl"), s.googleWebUrl);
        o.insert(QStringLiteral("userAgent"), s.googleUserAgent);
        body.insert(QStringLiteral("google"), o);
    }
    {
        QJsonObject o;
        o.insert(QStringLiteral("order"), QJsonArray::fromStringList(EngineList::order(s.engines)));
        o.insert(QStringLiteral("enabled"), QJsonArray::fromStringList(EngineList::enabled(s.engines)));
        body.insert(QStringLiteral("engines"), o);
    }
    {
        QJsonObject o;
        for (Field f : Fields::kConvertible)
            o.insert(Fields::key(f), s.convertField(f));
        body.insert(QStringLiteral("convert"), o);
    }
    {
        // Las rutas de ultima sesion (exportFolder, exportLastFileDir) no se
        // exportan: son de la maquina/usuario actual.
        QJsonObject o;
        o.insert(QStringLiteral("mode"), s.exportMode);
        o.insert(QStringLiteral("folderMode"), s.exportFolderMode);
        o.insert(QStringLiteral("folderTemplate"), s.exportFolderTemplate);
        o.insert(QStringLiteral("nameMode"), s.exportNameMode);
        o.insert(QStringLiteral("nameTemplate"), s.exportNameTemplate);
        o.insert(QStringLiteral("suffix"), s.exportSuffix);
        o.insert(QStringLiteral("collision"), s.collision);
        body.insert(QStringLiteral("export"), o);
    }
    {
        QJsonObject o;
        o.insert(QStringLiteral("contact"), s.mbContact);
        o.insert(QStringLiteral("autoApply"), s.mbAutoApply);
        o.insert(QStringLiteral("downloadCover"), s.mbDownloadCover);
        o.insert(QStringLiteral("writeIds"), s.mbWriteIds);
        body.insert(QStringLiteral("musicbrainz"), o);
    }
    {
        QJsonObject o;
        // ffmpegPath no se exporta ni se importa: es la ruta de un programa que
        // se ejecuta, asi que solo puede elegirla el usuario en este equipo.
        o.insert(QStringLiteral("target"), s.convTarget);
        o.insert(QStringLiteral("profile"), s.convProfile);
        o.insert(QStringLiteral("advanced"), s.convAdvanced);
        body.insert(QStringLiteral("conversion"), o);
    }
    root.insert(QStringLiteral("settings"), body);
    return root;
}

bool settingsFromJson(const QJsonObject &root, Settings *io, QString *error)
{
    if (!io)
        return fail(error, QStringLiteral("Destino de importación nulo."));
    if (root.value(QStringLiteral("app")).toString() != QLatin1String("MetaMusicEditor"))
        return fail(error, QStringLiteral("El archivo no es una configuración de MetaMusic Editor."));
    const QJsonValue format = root.value(QStringLiteral("format"));
    if (!format.isDouble() || format.toInt() != kFormat)
        return fail(error, QStringLiteral("Versión de formato no compatible (se esperaba %1).").arg(kFormat));
    if (root.contains(QStringLiteral("kind")) && root.value(QStringLiteral("kind")).toString() != QLatin1String("settings"))
        return fail(error, QStringLiteral("El archivo no contiene una configuración."));
    if (!root.value(QStringLiteral("settings")).isObject())
        return fail(error, QStringLiteral("Falta el bloque «settings» en la configuración."));
    const QJsonObject body = root.value(QStringLiteral("settings")).toObject();

    Settings c = *io;
    QJsonObject o;
    bool present = false;

    if (!groupObject(body, QStringLiteral("appearance"), &o, &present, error))
        return false;
    if (present) {
        if (!readInt(o, QStringLiteral("fontScale"), 80, 180, c.fontScale, QStringLiteral("appearance"), error))
            return false;
        if (!readInt(o, QStringLiteral("iconScale"), 80, 160, c.iconScale, QStringLiteral("appearance"), error))
            return false;
    }

    if (!groupObject(body, QStringLiteral("general"), &o, &present, error))
        return false;
    if (present) {
        int style = static_cast<int>(c.style);
        int cap = static_cast<int>(c.capitalization);
        if (!readInt(o, QStringLiteral("romanStyle"), 0, 2, style, QStringLiteral("general"), error))
            return false;
        if (!readInt(o, QStringLiteral("capitalization"), 0, 2, cap, QStringLiteral("general"), error))
            return false;
        c.style = static_cast<RomanizationStyle>(style);
        c.capitalization = static_cast<Capitalization>(cap);
        if (!readBool(o, QStringLiteral("omitReview"), c.omitReview, QStringLiteral("general"), error))
            return false;
        if (!readString(o, QStringLiteral("dictDir"), c.dictDir, QStringLiteral("general"), error))
            return false;
        if (!readBool(o, QStringLiteral("confirmRemoveFromList"), c.confirmRemoveFromList,
                      QStringLiteral("general"), error))
            return false;
        if (!readBool(o, QStringLiteral("autoSaveRecovery"), c.autoSaveRecovery,
                      QStringLiteral("general"), error))
            return false;
    }

    if (!groupObject(body, QStringLiteral("artists"), &o, &present, error))
        return false;
    if (present && o.contains(QStringLiteral("preferred"))) {
        if (!o.value(QStringLiteral("preferred")).isArray())
            return fail(error, QStringLiteral("«artists.preferred» debe ser una lista de textos."));
        QStringList names;
        const QJsonArray values = o.value(QStringLiteral("preferred")).toArray();
        for (const QJsonValue &v : values) {
            if (!v.isString())
                return fail(error, QStringLiteral("«artists.preferred» debe ser una lista de textos."));
            names << v.toString();
        }
        c.preferredNames = names;
    }

    if (!groupObject(body, QStringLiteral("google"), &o, &present, error))
        return false;
    if (present) {
        // Archivos de versiones anteriores a la 1.9: un solo motor.
        if (o.contains(QStringLiteral("engine"))) {
            int engine = 0;
            if (!readInt(o, QStringLiteral("engine"), 0, 2, engine, QStringLiteral("google"), error))
                return false;
            c.engines = EngineList::fromSingle(static_cast<RomanizationEngine>(engine));
        }
        if (!readString(o, QStringLiteral("webUrl"), c.googleWebUrl, QStringLiteral("google"), error))
            return false;
        if (!c.googleWebUrl.isEmpty() && !GoogleRomanizer::isAllowedUrl(QUrl(c.googleWebUrl)))
            return fail(error, QStringLiteral("«google.webUrl» debe ser una URL https."));
        if (!readString(o, QStringLiteral("userAgent"), c.googleUserAgent, QStringLiteral("google"), error))
            return false;
    }

    if (!groupObject(body, QStringLiteral("engines"), &o, &present, error))
        return false;
    if (present) {
        const auto keys = [&o](const char *name, QStringList *out) {
            const QJsonValue value = o.value(QLatin1String(name));
            if (!value.isArray())
                return false;
            const QJsonArray array = value.toArray();
            for (const QJsonValue &v : array) {
                if (!v.isString())
                    return false;
                *out << v.toString();
            }
            return true;
        };
        QStringList order;
        QStringList enabled;
        if (!keys("order", &order) || !keys("enabled", &enabled))
            return fail(error, QStringLiteral("«engines» debe tener las listas de textos «order» y «enabled»."));
        c.engines = EngineList::fromKeys(order, enabled);
    }

    if (!groupObject(body, QStringLiteral("convert"), &o, &present, error))
        return false;
    if (present) {
        for (Field f : Fields::kConvertible) {
            bool enabled = c.convertField(f);
            if (!readBool(o, Fields::key(f), enabled, QStringLiteral("convert"), error))
                return false;
            c.setConvertField(f, enabled);
        }
    }

    if (!groupObject(body, QStringLiteral("export"), &o, &present, error))
        return false;
    if (present) {
        if (!readInt(o, QStringLiteral("mode"), 0, 1, c.exportMode, QStringLiteral("export"), error))
            return false;
        if (!readInt(o, QStringLiteral("folderMode"), 0, 4, c.exportFolderMode, QStringLiteral("export"), error))
            return false;
        if (!readString(o, QStringLiteral("folderTemplate"), c.exportFolderTemplate, QStringLiteral("export"), error))
            return false;
        if (!readInt(o, QStringLiteral("nameMode"), 0, 6, c.exportNameMode, QStringLiteral("export"), error))
            return false;
        if (!readString(o, QStringLiteral("nameTemplate"), c.exportNameTemplate, QStringLiteral("export"), error))
            return false;
        if (!readString(o, QStringLiteral("suffix"), c.exportSuffix, QStringLiteral("export"), error))
            return false;
        if (!readInt(o, QStringLiteral("collision"), 0, 2, c.collision, QStringLiteral("export"), error))
            return false;
    }

    if (!groupObject(body, QStringLiteral("musicbrainz"), &o, &present, error))
        return false;
    if (present) {
        if (!readString(o, QStringLiteral("contact"), c.mbContact, QStringLiteral("musicbrainz"), error))
            return false;
        if (!readBool(o, QStringLiteral("autoApply"), c.mbAutoApply, QStringLiteral("musicbrainz"), error))
            return false;
        if (!readBool(o, QStringLiteral("downloadCover"), c.mbDownloadCover, QStringLiteral("musicbrainz"), error))
            return false;
        if (!readBool(o, QStringLiteral("writeIds"), c.mbWriteIds, QStringLiteral("musicbrainz"), error))
            return false;
    }

    if (!groupObject(body, QStringLiteral("conversion"), &o, &present, error))
        return false;
    if (present) {
        QString target = c.convTarget;
        if (!readString(o, QStringLiteral("target"), target, QStringLiteral("conversion"), error))
            return false;
        target = target.trimmed().toLower();
        if (!Converter::isTargetFormat(target))
            return fail(error, QStringLiteral("«conversion.target» no es un formato de destino válido: «%1».").arg(target));
        c.convTarget = target;
        if (!readInt(o, QStringLiteral("profile"), 0, 2, c.convProfile, QStringLiteral("conversion"), error))
            return false;
        if (!readBool(o, QStringLiteral("advanced"), c.convAdvanced, QStringLiteral("conversion"), error))
            return false;
    }

    *io = c;
    return true;
}

bool exportSettings(const QString &path, const Settings &s, QString *error)
{
    return writeDocument(path, QJsonDocument(settingsDocument(s)), error);
}

bool importSettings(const QString &path, Settings *io, QString *error)
{
    QFile f(path);
    if (!f.open(QIODevice::ReadOnly))
        return fail(error, QStringLiteral("No se pudo leer «%1».").arg(QDir::toNativeSeparators(path)));
    QJsonParseError pe;
    const QJsonDocument doc = QJsonDocument::fromJson(f.readAll(), &pe);
    if (pe.error != QJsonParseError::NoError)
        return fail(error, QStringLiteral("El archivo no es un JSON válido: %1").arg(pe.errorString()));
    if (!doc.isObject())
        return fail(error, QStringLiteral("El archivo no contiene una configuración válida."));
    return settingsFromJson(doc.object(), io, error);
}

QJsonObject correctionsDocument(const QList<QPair<QString, QString>> &list)
{
    QJsonObject root;
    root.insert(QStringLiteral("app"), QStringLiteral("MetaMusicEditor"));
    root.insert(QStringLiteral("kind"), QStringLiteral("corrections"));
    root.insert(QStringLiteral("format"), kFormat);
    QJsonArray arr;
    for (const auto &c : list) {
        if (c.first.trimmed().isEmpty())
            continue;
        QJsonObject o;
        o.insert(QStringLiteral("from"), c.first);
        o.insert(QStringLiteral("to"), c.second);
        arr.append(o);
    }
    root.insert(QStringLiteral("corrections"), arr);
    return root;
}

bool correctionsFromJson(const QJsonDocument &doc, QList<QPair<QString, QString>> *out, QString *error)
{
    if (!out)
        return fail(error, QStringLiteral("Destino de importación nulo."));
    QJsonArray arr;
    if (doc.isArray()) {
        arr = doc.array(); // formato antiguo (corrections.json)
    } else if (doc.isObject()) {
        const QJsonObject root = doc.object();
        if (root.value(QStringLiteral("app")).toString() != QLatin1String("MetaMusicEditor"))
            return fail(error, QStringLiteral("El archivo no es una lista de correcciones de MetaMusic Editor."));
        const QJsonValue format = root.value(QStringLiteral("format"));
        if (!format.isDouble() || format.toInt() != kFormat)
            return fail(error, QStringLiteral("Versión de formato no compatible (se esperaba %1).").arg(kFormat));
        if (root.contains(QStringLiteral("kind")) && root.value(QStringLiteral("kind")).toString() != QLatin1String("corrections"))
            return fail(error, QStringLiteral("El archivo no contiene correcciones."));
        if (!root.value(QStringLiteral("corrections")).isArray())
            return fail(error, QStringLiteral("Falta la lista «corrections» en el archivo."));
        arr = root.value(QStringLiteral("corrections")).toArray();
    } else {
        return fail(error, QStringLiteral("El archivo no contiene una lista de correcciones válida."));
    }

    QList<QPair<QString, QString>> result;
    for (int i = 0; i < arr.size(); ++i) {
        if (!arr.at(i).isObject())
            return fail(error, QStringLiteral("Elemento %1: se esperaba un objeto «{from, to}».").arg(i + 1));
        const QJsonObject o = arr.at(i).toObject();
        const QJsonValue from = o.value(QStringLiteral("from"));
        if (!from.isString())
            return fail(error, QStringLiteral("Elemento %1: falta el texto «from».").arg(i + 1));
        if (from.toString().trimmed().isEmpty())
            return fail(error, QStringLiteral("Elemento %1: el texto original está vacío.").arg(i + 1));
        const QJsonValue to = o.value(QStringLiteral("to"));
        if (!to.isString() && !to.isUndefined())
            return fail(error, QStringLiteral("Elemento %1: «to» debe ser texto.").arg(i + 1));
        result.append({ from.toString(), to.toString() });
    }
    *out = result;
    return true;
}

bool exportCorrectionsJson(const QString &path, const QList<QPair<QString, QString>> &list, QString *error)
{
    return writeDocument(path, QJsonDocument(correctionsDocument(list)), error);
}

QByteArray correctionsToCsv(const QList<QPair<QString, QString>> &list)
{
    QByteArray out("\xEF\xBB\xBF");
    out += "from,to\r\n";
    for (const auto &c : list) {
        if (c.first.trimmed().isEmpty())
            continue;
        out += csvField(c.first).toUtf8();
        out += ',';
        out += csvField(c.second).toUtf8();
        out += "\r\n";
    }
    return out;
}

bool parseCorrectionsCsv(const QByteArray &data, QList<QPair<QString, QString>> *out, QString *error)
{
    if (!out)
        return fail(error, QStringLiteral("Destino de importación nulo."));
    QByteArray d = data;
    if (d.startsWith("\xEF\xBB\xBF"))
        d.remove(0, 3);
    if (d.trimmed().isEmpty())
        return fail(error, QStringLiteral("El archivo CSV está vacío."));

    QList<QStringList> rows;
    QStringList row;
    QByteArray field;
    bool inQuotes = false;
    for (int i = 0; i < d.size(); ++i) {
        const char ch = d.at(i);
        if (inQuotes) {
            if (ch == '"') {
                if (i + 1 < d.size() && d.at(i + 1) == '"') {
                    field += '"';
                    ++i;
                } else {
                    inQuotes = false;
                }
            } else {
                field += ch;
            }
            continue;
        }
        if (ch == '"' && field.isEmpty()) {
            inQuotes = true;
        } else if (ch == ',') {
            row << QString::fromUtf8(field);
            field.clear();
        } else if (ch == '\r' || ch == '\n') {
            if (ch == '\r' && i + 1 < d.size() && d.at(i + 1) == '\n')
                ++i;
            row << QString::fromUtf8(field);
            field.clear();
            rows << row;
            row.clear();
        } else {
            field += ch;
        }
    }
    if (inQuotes)
        return fail(error, QStringLiteral("El CSV tiene comillas sin cerrar."));
    if (!field.isEmpty() || !row.isEmpty()) {
        row << QString::fromUtf8(field);
        rows << row;
    }

    // Quita filas completamente vacias.
    for (int i = rows.size() - 1; i >= 0; --i) {
        bool empty = true;
        for (const QString &c : rows.at(i)) {
            if (!c.trimmed().isEmpty()) {
                empty = false;
                break;
            }
        }
        if (empty)
            rows.removeAt(i);
    }
    if (rows.isEmpty())
        return fail(error, QStringLiteral("El archivo CSV está vacío."));

    QList<QPair<QString, QString>> result;
    bool first = true;
    for (int r = 0; r < rows.size(); ++r) {
        const QStringList &cells = rows.at(r);
        if (first) {
            first = false;
            if (cells.size() >= 2) {
                const QString c0 = cells.at(0).trimmed().toLower();
                const QString c1 = cells.at(1).trimmed().toLower();
                const bool header = (c0 == QLatin1String("from") || c0.startsWith(QStringLiteral("japon"))
                                     || c0 == QLatin1String("original") || c0 == QLatin1String("texto original"))
                                    && (c1 == QLatin1String("to") || c1.contains(QStringLiteral("romaji")));
                if (header)
                    continue;
            }
        }
        if (cells.size() != 2)
            return fail(error, QStringLiteral("Fila %1 del CSV: se esperaban 2 columnas (from,to).").arg(r + 1));
        if (cells.at(0).trimmed().isEmpty())
            return fail(error, QStringLiteral("Fila %1 del CSV: falta el texto original.").arg(r + 1));
        result.append({ cells.at(0), cells.at(1) });
    }
    *out = result;
    return true;
}

bool exportCorrectionsCsv(const QString &path, const QList<QPair<QString, QString>> &list, QString *error)
{
    const QFileInfo fi(path);
    if (!fi.absolutePath().isEmpty())
        QDir().mkpath(fi.absolutePath());
    QSaveFile f(path);
    if (!f.open(QIODevice::WriteOnly))
        return fail(error, QStringLiteral("No se pudo abrir «%1» para escribir.").arg(QDir::toNativeSeparators(path)));
    f.write(correctionsToCsv(list));
    if (!f.commit())
        return fail(error, QStringLiteral("No se pudo guardar «%1».").arg(QDir::toNativeSeparators(path)));
    return true;
}

bool importCorrections(const QString &path, QList<QPair<QString, QString>> *out, QString *error)
{
    QFile f(path);
    if (!f.open(QIODevice::ReadOnly))
        return fail(error, QStringLiteral("No se pudo leer «%1».").arg(QDir::toNativeSeparators(path)));
    const QByteArray data = f.readAll();
    const QByteArray trimmed = data.startsWith("\xEF\xBB\xBF") ? data.mid(3).trimmed() : data.trimmed();
    if (trimmed.isEmpty())
        return fail(error, QStringLiteral("El archivo está vacío."));

    const QString suffix = QFileInfo(path).suffix().toLower();
    bool asJson;
    if (suffix == QLatin1String("json"))
        asJson = true;
    else if (suffix == QLatin1String("csv"))
        asJson = false;
    else
        asJson = trimmed.startsWith('{') || trimmed.startsWith('[');

    if (!asJson)
        return parseCorrectionsCsv(data, out, error);

    QJsonParseError pe;
    const QJsonDocument doc = QJsonDocument::fromJson(data, &pe);
    if (pe.error != QJsonParseError::NoError)
        return fail(error, QStringLiteral("El archivo no es un JSON válido: %1").arg(pe.errorString()));
    return correctionsFromJson(doc, out, error);
}

QList<QPair<QString, QString>> mergeCorrections(const QList<QPair<QString, QString>> &existing,
                                                const QList<QPair<QString, QString>> &imported,
                                                bool replace)
{
    const auto mergeInto = [](QList<QPair<QString, QString>> &dst, const QList<QPair<QString, QString>> &src,
                              bool skipExisting) {
        for (const auto &c : src) {
            if (c.first.trimmed().isEmpty())
                continue;
            int found = -1;
            for (int i = 0; i < dst.size(); ++i) {
                if (dst.at(i).first == c.first) {
                    found = i;
                    break;
                }
            }
            if (found >= 0) {
                if (!skipExisting)
                    dst[found].second = c.second; // el ultimo valor gana
            } else {
                dst.append(c);
            }
        }
    };

    QList<QPair<QString, QString>> result;
    if (!replace)
        mergeInto(result, existing, false);
    mergeInto(result, imported, !replace);
    return result;
}

bool exportNames(const QString &path, const QStringList &names, QString *error)
{
    if (QFileInfo(path).suffix().toLower() != QLatin1String("csv")) {
        QJsonObject root;
        root.insert(QStringLiteral("app"), QStringLiteral("MetaMusicEditor"));
        root.insert(QStringLiteral("kind"), QStringLiteral("names"));
        root.insert(QStringLiteral("format"), kFormat);
        root.insert(QStringLiteral("names"), QJsonArray::fromStringList(names));
        return writeDocument(path, QJsonDocument(root), error);
    }
    QByteArray out("\xEF\xBB\xBF"); // para que Excel lo abra como UTF-8
    out += "name\r\n";
    for (const QString &name : names)
        out += csvField(name).toUtf8() + "\r\n";
    QSaveFile f(path);
    if (!f.open(QIODevice::WriteOnly) || f.write(out) != out.size() || !f.commit())
        return fail(error, QStringLiteral("No se pudo guardar «%1».").arg(QDir::toNativeSeparators(path)));
    return true;
}

bool importNames(const QString &path, QStringList *out, QString *error)
{
    QFile f(path);
    if (!f.open(QIODevice::ReadOnly))
        return fail(error, QStringLiteral("No se pudo leer «%1».").arg(QDir::toNativeSeparators(path)));
    QByteArray data = f.readAll();
    if (data.startsWith("\xEF\xBB\xBF"))
        data.remove(0, 3);

    QStringList names;
    if (QFileInfo(path).suffix().toLower() != QLatin1String("csv")) {
        QJsonParseError pe;
        const QJsonObject root = QJsonDocument::fromJson(data, &pe).object();
        if (pe.error != QJsonParseError::NoError)
            return fail(error, QStringLiteral("El archivo no es un JSON válido: %1").arg(pe.errorString()));
        if (root.value(QStringLiteral("app")).toString() != QLatin1String("MetaMusicEditor")
            || root.value(QStringLiteral("kind")).toString() != QLatin1String("names")
            || root.value(QStringLiteral("format")).toInt() != kFormat
            || !root.value(QStringLiteral("names")).isArray())
            return fail(error, QStringLiteral("El archivo no es una lista de nombres de MetaMusic Editor."));
        const QJsonArray values = root.value(QStringLiteral("names")).toArray();
        for (const QJsonValue &v : values) {
            if (!v.isString())
                return fail(error, QStringLiteral("La lista «names» solo puede contener textos."));
            names << v.toString().trimmed();
        }
    } else {
        const QStringList lines = QString::fromUtf8(data).split(QLatin1Char('\n'));
        bool first = true;
        for (const QString &line : lines) {
            QString name = line.trimmed();
            if (name.isEmpty())
                continue;
            if (name.size() >= 2 && name.startsWith(QLatin1Char('"')) && name.endsWith(QLatin1Char('"'))) {
                name = name.mid(1, name.size() - 2);
                name.replace(QLatin1String("\"\""), QLatin1String("\""));
            } else if (name.contains(QLatin1Char(','))) {
                return fail(error, QStringLiteral("El CSV de nombres debe tener una sola columna (name)."));
            }
            const bool header = first && (name.compare(QLatin1String("name"), Qt::CaseInsensitive) == 0
                                          || name.compare(QLatin1String("nombre"), Qt::CaseInsensitive) == 0);
            first = false;
            if (!header)
                names << name.trimmed();
        }
    }
    names.removeAll(QString());
    if (names.isEmpty())
        return fail(error, QStringLiteral("El archivo no contiene nombres."));
    *out = names;
    return true;
}

QStringList mergeNames(const QStringList &existing, const QStringList &imported, bool replace)
{
    QStringList result = replace ? QStringList() : existing;
    QSet<QString> keys;
    for (const QString &name : std::as_const(result))
        keys.insert(ArtistNormalizer::key(name));
    for (const QString &name : imported) {
        const QString k = ArtistNormalizer::key(name);
        if (!keys.contains(k)) {
            keys.insert(k);
            result << name;
        }
    }
    return result;
}

} // namespace ConfigTransfer
