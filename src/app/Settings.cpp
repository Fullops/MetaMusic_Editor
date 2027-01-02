#include "app/Settings.h"
#include "app/LanguageController.h"

#include <QDir>
#include <QFile>
#include <QJsonArray>
#include <QJsonDocument>
#include <QJsonObject>
#include <QSaveFile>
#include <QSettings>

#include "app/AppPaths.h"
#include "translit/EngineList.h"

Settings Settings::load()
{
    Settings s;
    QSettings in(AppPaths::settingsFile(), QSettings::IniFormat);
    in.beginGroup(QStringLiteral("general"));
    s.style = static_cast<RomanizationStyle>(
        qBound(0, in.value(QStringLiteral("romanStyle"), 0).toInt(), 2));
    s.capitalization = static_cast<Capitalization>(
        qBound(0, in.value(QStringLiteral("capitalization"), 1).toInt(), 2));
    s.omitReview = in.value(QStringLiteral("omitReview"), false).toBool();
    s.dictDir = in.value(QStringLiteral("dictDir")).toString();
    s.lastOpenDir = in.value(QStringLiteral("lastOpenDir")).toString();
    s.confirmRemoveFromList = in.value(QStringLiteral("confirmRemoveFromList"), true).toBool();
    s.tableView = in.value(QStringLiteral("tableView"), false).toBool();
    s.listCovers = in.value(QStringLiteral("listCovers"), true).toBool();
    s.autoSaveRecovery = in.value(QStringLiteral("autoSaveRecovery"), true).toBool();
    s.language = in.value(QStringLiteral("language")).toString();
    if (!LanguageController::isValidCode(s.language))
        s.language.clear();
    in.endGroup();

    in.beginGroup(QStringLiteral("artists"));
    s.preferredNames = in.value(QStringLiteral("preferred")).toStringList();
    in.endGroup();

    in.beginGroup(QStringLiteral("google"));
    const int single = qBound(0, in.value(QStringLiteral("engine"), 0).toInt(), 2); // hasta la 1.8
    s.googleWebUrl = in.value(QStringLiteral("webUrl")).toString();
    s.googleUserAgent = in.value(QStringLiteral("userAgent")).toString();
    s.googleCloudProject = in.value(QStringLiteral("cloudProject")).toString();
    in.endGroup();

    in.beginGroup(QStringLiteral("engines"));
    s.engines = in.contains(QStringLiteral("order"))
                    ? EngineList::fromKeys(in.value(QStringLiteral("order")).toStringList(),
                                           in.value(QStringLiteral("enabled")).toStringList())
                    : EngineList::fromSingle(static_cast<RomanizationEngine>(single));
    in.endGroup();

    in.beginGroup(QStringLiteral("projects"));
    s.recentProjects = in.value(QStringLiteral("recent")).toStringList();
    in.endGroup();

    in.beginGroup(QStringLiteral("appearance"));
    s.fontScale = qBound(80, in.value(QStringLiteral("fontScale"), 100).toInt(), 180);
    s.iconScale = qBound(80, in.value(QStringLiteral("iconScale"), 100).toInt(), 160);
    in.endGroup();

    in.beginGroup(QStringLiteral("convert"));
    s.convertTitle = in.value(QStringLiteral("title"), true).toBool();
    s.convertArtist = in.value(QStringLiteral("artist"), true).toBool();
    s.convertAlbum = in.value(QStringLiteral("album"), true).toBool();
    s.convertAlbumArtist = in.value(QStringLiteral("albumArtist"), true).toBool();
    s.convertComposer = in.value(QStringLiteral("composer"), true).toBool();
    s.convertComment = in.value(QStringLiteral("comment"), true).toBool();
    in.endGroup();

    in.beginGroup(QStringLiteral("export"));
    const bool legacyExport = !in.contains(QStringLiteral("nameMode"));
    s.exportFolder = in.value(QStringLiteral("folder")).toString();
    s.exportSuffix = in.value(QStringLiteral("suffix"), QStringLiteral(" [romaji]")).toString();
    s.collision = qBound(0, in.value(QStringLiteral("collision"), 0).toInt(), 2);
    s.exportLastFileDir = in.value(QStringLiteral("lastFileDir")).toString();
    if (legacyExport) {
        // Ajustes de versiones anteriores a 1.2: se adoptan los nuevos valores
        // por defecto (En esta carpeta + Artista/Album + "#. Titulo").
        s.exportMode = 1;
        s.exportFolderMode = 1;
        s.exportNameMode = 2;
        s.exportFolderTemplate = QStringLiteral("{artist}/{album}");
        s.exportNameTemplate = QStringLiteral("{track:02}. {title}");
    } else {
        s.exportMode = qBound(0, in.value(QStringLiteral("mode"), 1).toInt(), 1);
        s.exportFolderMode = qBound(0, in.value(QStringLiteral("folderMode"), 1).toInt(), 4);
        s.exportFolderTemplate = in.value(QStringLiteral("folderTemplate"), QStringLiteral("{artist}/{album}")).toString();
        s.exportNameMode = qBound(0, in.value(QStringLiteral("nameMode"), 2).toInt(), 6);
        s.exportNameTemplate = in.value(QStringLiteral("nameTemplate"), QStringLiteral("{track:02}. {title}")).toString();
    }
    in.endGroup();

    in.beginGroup(QStringLiteral("musicbrainz"));
    s.mbContact = in.value(QStringLiteral("contact"), s.mbContact).toString();
    s.mbAutoApply = in.value(QStringLiteral("autoApply"), true).toBool();
    s.mbDownloadCover = in.value(QStringLiteral("downloadCover"), true).toBool();
    s.mbWriteIds = in.value(QStringLiteral("writeIds"), true).toBool();
    in.endGroup();

    in.beginGroup(QStringLiteral("conversion"));
    s.ffmpegPath = in.value(QStringLiteral("ffmpegPath")).toString();
    s.convTarget = in.value(QStringLiteral("target"), QStringLiteral("mp3")).toString().toLower();
    s.convProfile = qBound(0, in.value(QStringLiteral("profile"), 0).toInt(), 2);
    s.convAdvanced = in.value(QStringLiteral("advanced"), false).toBool();
    in.endGroup();
    return s;
}

void Settings::save() const
{
    QSettings out(AppPaths::settingsFile(), QSettings::IniFormat);
    out.beginGroup(QStringLiteral("general"));
    out.setValue(QStringLiteral("romanStyle"), static_cast<int>(style));
    out.setValue(QStringLiteral("capitalization"), static_cast<int>(capitalization));
    out.setValue(QStringLiteral("omitReview"), omitReview);
    out.setValue(QStringLiteral("dictDir"), dictDir);
    out.setValue(QStringLiteral("lastOpenDir"), lastOpenDir);
    out.setValue(QStringLiteral("confirmRemoveFromList"), confirmRemoveFromList);
    out.setValue(QStringLiteral("tableView"), tableView);
    out.setValue(QStringLiteral("listCovers"), listCovers);
    out.setValue(QStringLiteral("autoSaveRecovery"), autoSaveRecovery);
    out.setValue(QStringLiteral("language"), language);
    out.endGroup();

    out.beginGroup(QStringLiteral("artists"));
    out.setValue(QStringLiteral("preferred"), preferredNames);
    out.endGroup();

    out.beginGroup(QStringLiteral("google"));
    out.setValue(QStringLiteral("webUrl"), googleWebUrl);
    out.setValue(QStringLiteral("userAgent"), googleUserAgent);
    out.setValue(QStringLiteral("cloudProject"), googleCloudProject);
    out.endGroup();

    out.beginGroup(QStringLiteral("engines"));
    out.setValue(QStringLiteral("order"), EngineList::order(engines));
    out.setValue(QStringLiteral("enabled"), EngineList::enabled(engines));
    out.endGroup();

    out.beginGroup(QStringLiteral("projects"));
    out.setValue(QStringLiteral("recent"), recentProjects);
    out.endGroup();

    out.beginGroup(QStringLiteral("appearance"));
    out.setValue(QStringLiteral("fontScale"), qBound(80, fontScale, 180));
    out.setValue(QStringLiteral("iconScale"), qBound(80, iconScale, 160));
    out.endGroup();

    out.beginGroup(QStringLiteral("convert"));
    out.setValue(QStringLiteral("title"), convertTitle);
    out.setValue(QStringLiteral("artist"), convertArtist);
    out.setValue(QStringLiteral("album"), convertAlbum);
    out.setValue(QStringLiteral("albumArtist"), convertAlbumArtist);
    out.setValue(QStringLiteral("composer"), convertComposer);
    out.setValue(QStringLiteral("comment"), convertComment);
    out.endGroup();

    out.beginGroup(QStringLiteral("export"));
    out.setValue(QStringLiteral("mode"), exportMode);
    out.setValue(QStringLiteral("folder"), exportFolder);
    out.setValue(QStringLiteral("folderMode"), exportFolderMode);
    out.setValue(QStringLiteral("folderTemplate"), exportFolderTemplate);
    out.setValue(QStringLiteral("nameMode"), exportNameMode);
    out.setValue(QStringLiteral("nameTemplate"), exportNameTemplate);
    out.setValue(QStringLiteral("suffix"), exportSuffix);
    out.setValue(QStringLiteral("collision"), collision);
    out.setValue(QStringLiteral("lastFileDir"), exportLastFileDir);
    out.endGroup();

    out.beginGroup(QStringLiteral("musicbrainz"));
    out.setValue(QStringLiteral("contact"), mbContact);
    out.setValue(QStringLiteral("autoApply"), mbAutoApply);
    out.setValue(QStringLiteral("downloadCover"), mbDownloadCover);
    out.setValue(QStringLiteral("writeIds"), mbWriteIds);
    out.endGroup();

    out.beginGroup(QStringLiteral("conversion"));
    out.setValue(QStringLiteral("ffmpegPath"), ffmpegPath);
    out.setValue(QStringLiteral("target"), convTarget);
    out.setValue(QStringLiteral("profile"), qBound(0, convProfile, 2));
    out.setValue(QStringLiteral("advanced"), convAdvanced);
    out.endGroup();
}

bool Settings::convertField(Field field) const
{
    switch (field) {
    case Field::Title:       return convertTitle;
    case Field::Artist:      return convertArtist;
    case Field::Album:       return convertAlbum;
    case Field::AlbumArtist: return convertAlbumArtist;
    case Field::Composer:    return convertComposer;
    case Field::Comment:     return convertComment;
    default:                 return false;
    }
}

void Settings::setConvertField(Field field, bool enabled)
{
    switch (field) {
    case Field::Title:       convertTitle = enabled; break;
    case Field::Artist:      convertArtist = enabled; break;
    case Field::Album:       convertAlbum = enabled; break;
    case Field::AlbumArtist: convertAlbumArtist = enabled; break;
    case Field::Composer:    convertComposer = enabled; break;
    case Field::Comment:     convertComment = enabled; break;
    default: break;
    }
}

RomanizerOptions Settings::romanizerOptions() const
{
    RomanizerOptions o;
    o.style = style;
    o.capitalization = capitalization;
    o.corrections = loadCorrections();
    return o;
}

QList<QPair<QString, QString>> Settings::loadCorrections()
{
    QList<QPair<QString, QString>> list;
    QFile f(AppPaths::correctionsFile());
    if (!f.open(QIODevice::ReadOnly))
        return list;
    const QJsonDocument doc = QJsonDocument::fromJson(f.readAll());
    const QJsonArray arr = doc.array();
    for (const QJsonValue &v : arr) {
        const QJsonObject o = v.toObject();
        const QString from = o.value(QStringLiteral("from")).toString();
        const QString to = o.value(QStringLiteral("to")).toString();
        if (!from.isEmpty())
            list.append({ from, to });
    }
    return list;
}

bool Settings::saveCorrections(const QList<QPair<QString, QString>> &corrections)
{
    QJsonArray arr;
    for (const auto &c : corrections) {
        if (c.first.trimmed().isEmpty())
            continue;
        QJsonObject o;
        o.insert(QStringLiteral("from"), c.first);
        o.insert(QStringLiteral("to"), c.second);
        arr.append(o);
    }
    QDir().mkpath(AppPaths::configDir());
    QSaveFile f(AppPaths::correctionsFile());
    if (!f.open(QIODevice::WriteOnly))
        return false;
    f.write(QJsonDocument(arr).toJson(QJsonDocument::Indented));
    return f.commit();
}
