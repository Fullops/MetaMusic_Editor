#pragma once

#include <QList>
#include <QPair>
#include <QString>

#include "core/TrackFields.h"
#include "translit/Romanizer.h"
#include "translit/RomanizationTypes.h"

// Ajustes persistentes de la aplicacion (settings.ini + corrections.json).
class Settings {
public:
    static Settings load();
    void save() const;

    RomanizerOptions romanizerOptions() const;

    bool convertField(Field field) const;
    void setConvertField(Field field, bool enabled);

    static QList<QPair<QString, QString>> loadCorrections();
    static bool saveCorrections(const QList<QPair<QString, QString>> &corrections);

    RomanizationStyle style = RomanizationStyle::HepburnAscii;
    Capitalization capitalization = Capitalization::EachWord;
    bool omitReview = false;
    QString dictDir; // vacio = automatico

    // Motores de conversion, en orden de prioridad (ver translit/RomanizationChain.h)
    QList<EngineSetting> engines = { { RomanizationEngine::Local, true },
                                     { RomanizationEngine::GoogleWeb, false },
                                     { RomanizationEngine::GoogleCloud, false } };
    QString googleWebUrl;       // obligatoria para usar Google web
    QString googleUserAgent;    // obligatorio para usar Google web
    QString googleCloudProject; // ID del proyecto; el token lo da gcloud

    // Apariencia (porcentajes sobre la fuente/iconos del sistema)
    int fontScale = 100; // 80..180
    int iconScale = 100; // 80..160

    // Interfaz
    bool confirmRemoveFromList = true; // preguntar antes de quitar pistas de la lista
    bool listCovers = true;            // miniaturas de portada en la lista
    bool tableView = false;            // lista como tabla con columnas
    QString language;                  // codigo de idioma; vacio: el del sistema
    bool autoSaveRecovery = true;      // copia de recuperacion cada 30 s si hay cambios

    // Formas preferidas de escribir autores (ver core/ArtistNormalizer.h)
    QStringList preferredNames;

    // Proyectos recientes (rutas locales; no se exportan en la configuracion)
    QStringList recentProjects;

    // Exportacion (ver ExportNaming en core/Exporter.h)
    int exportMode = 1;      // 0 = junto al archivo original, 1 = en una carpeta
    QString exportFolder;    // ultima carpeta de destino usada
    int exportFolderMode = 1; // 0 sin subcarpetas, 1 artista/album, 2 artista/album/disco,
                              // 3 como en el origen, 4 personalizada
    QString exportFolderTemplate = QStringLiteral("{artist}/{album}");
    int exportNameMode = 2;  // 0 original, 1 original + sufijo, 2 "#. Titulo", 3 Titulo,
                              // 4 Artista - Titulo, 5 "#. Nombre original", 6 personalizada
    QString exportSuffix = QStringLiteral(" [romaji]");
    QString exportNameTemplate = QStringLiteral("{track:02}. {title}");
    int collision = 0;       // 0 = renombrar (2), 1 = omitir, 2 = sobrescribir
    QString exportLastFileDir; // carpeta del ultimo archivo generado (informativo)

    QString lastOpenDir;

    // MusicBrainz (consulta publica, sin cuenta)
    QString mbContact = QStringLiteral("https://github.com/Fullops/MetaMusic_Editor");
    bool mbAutoApply = true;      // aplicar sin preguntar si hay una unica coincidencia fiable
    bool mbDownloadCover = true;  // descargar portada del Cover Art Archive al aplicar
    bool mbWriteIds = true;       // escribir los IDs de MusicBrainz en los archivos nuevos

    // Conversion de formato (FFmpeg)
    QString ffmpegPath;                       // vacio = automatico
    QString convTarget = QStringLiteral("mp3"); // ultimo formato destino elegido
    int convProfile = 0;                      // 0 maxima calidad, 1 equilibrado, 2 reducido
    bool convAdvanced = false;                // ultimo modo usado (simplificado/avanzado)

private:
    bool convertTitle = true;
    bool convertArtist = true;
    bool convertAlbum = true;
    bool convertAlbumArtist = true;
    bool convertComposer = true;
    bool convertComment = true;
    QStringList extraFields; // por si el futuro anade campos
};
