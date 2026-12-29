#pragma once

#include <functional>

#include "core/Track.h"
#include "musicbrainz/MusicBrainzClient.h"
#include "musicbrainz/MusicBrainzTypes.h"

// Opciones de aplicacion de MusicBrainz (se guardan en Ajustes).
struct MbOptions {
    bool writeIds = true;
    bool downloadCover = true;
};

// Grupo de pistas locales que se consulta como una unidad (un album o una pista).
struct MbGroup {
    QList<int> rows;          // indices dentro de la lista de pistas de MainWindow
    QList<TrackFields> local; // copia de los campos actuales al iniciar la consulta
    QList<int> durationsMs;   // duracion local por pista (0 si se desconoce)
    QString album;
    QString albumArtist;
    QString artist;  // album artist o, si falta, artista de la primera pista
    QString title;   // titulo de la primera pista
    bool isAlbum = false; // true si el grupo tiene 2 o mas pistas del mismo album

    QString label() const;
};

struct MbGroupResult {
    MbGroup group;
    QList<MbCandidate> candidates; // ordenados por confianza descendente
    bool autoConfident = false;    // se puede aplicar sin preguntar
    QString error;                 // error de red/consulta (vacio si fue bien)
    QString note;                  // informacion adicional para la interfaz
};

// Resultado de emparejar un candidato con las pistas locales de un grupo.
struct MbMappingResult {
    QList<TrackFields> fields; // misma longitud que group.local
    QList<int> mappedIndex;    // indice dentro de release.flatTracks() o -1
    QStringList notes;

    bool anyMapped() const;
    int mappedCount() const;
};

// Agrupacion, puntuacion, busqueda y mapeo de MusicBrainz sobre pistas locales.
class MusicBrainzService {
public:
    explicit MusicBrainzService(MusicBrainzClient *client);

    static QList<MbGroup> groupRows(const QList<Track> &tracks, const QList<int> &rows);
    static double similarity(const QString &a, const QString &b);
    static double scoreRelease(const MbRelease &release, const MbGroup &group, QString *explain = nullptr);
    static double scoreRecording(const MbRecording &rec, const MbGroup &group);

    static MbMappingResult mapCandidate(const MbGroup &group, const MbCandidate &candidate,
                                        bool writeIds);
    static QString previewText(const MbGroup &group, const MbCandidate &candidate,
                               const MbOptions &options);

    // Flujo automatico: MBID guardado -> busqueda de edicion (album) o de
    // grabacion (pista). Deja los candidatos ordenados y marca autoConfident.
    MbGroupResult searchGroup(const MbGroup &group,
                              const std::function<bool()> &cancelled = {},
                              const std::function<void(const QString &)> &status = {});

    // Busquedas manuales. Los candidatos de grabacion quedan sin detalle hasta
    // que se llama a loadCandidateDetails().
    bool manualSearchReleases(const QString &artist, const QString &album, const QString &barcode,
                              int limit, QList<MbCandidate> *out, QString *error,
                              const std::function<bool()> &cancelled = {});
    bool manualSearchRecordings(const MbGroup &group, const QString &artist, const QString &title,
                                const QString &album, int limit, QList<MbCandidate> *out,
                                QString *error, const std::function<bool()> &cancelled = {});

    // Completa la edicion (y localiza la pista) de un candidato manual.
    bool loadCandidateDetails(MbCandidate *candidate, const MbGroup &group, QString *error,
                              const std::function<bool()> &cancelled = {});

private:
    MusicBrainzClient *m_client = nullptr;
};
