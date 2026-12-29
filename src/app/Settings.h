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
    Capitalization capitalization = Capitalization::FirstLetter;
    bool omitReview = false;
    QString dictDir; // vacio = automatico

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
    QString mbContact = QStringLiteral("https://github.com/tuusuario/ModificadorDeMetadatos");
    bool mbAutoApply = true;      // aplicar sin preguntar si hay una unica coincidencia fiable
    bool mbDownloadCover = true;  // descargar portada del Cover Art Archive al aplicar
    bool mbWriteIds = true;       // escribir los IDs de MusicBrainz en los archivos nuevos

private:
    bool convertTitle = true;
    bool convertArtist = true;
    bool convertAlbum = true;
    bool convertAlbumArtist = true;
    bool convertComposer = true;
    bool convertComment = true;
    QStringList extraFields; // por si el futuro anade campos
};
