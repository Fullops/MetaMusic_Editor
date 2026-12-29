#pragma once

#include <QList>
#include <QString>
#include <QStringList>

// Creditos de artista tal como los devuelve MusicBrainz.
struct MbArtistCredit {
    QString name;
    QString joinPhrase;
    QString artistId;
};
using MbArtistCreditList = QList<MbArtistCredit>;

QString mbCreditText(const MbArtistCreditList &credits);
QString mbCreditIds(const MbArtistCreditList &credits);

struct MbTrack {
    QString title;
    QString recordingId;
    QString releaseTrackId;
    int position = 0;   // posicion dentro del medio (1..N)
    int number = 0;     // numero de pista (0 si no es numerico)
    QString numberText; // numero tal cual ("1", "A1", "1/12"...)
    int disc = 0;       // posicion del medio (1..N)
    int lengthMs = 0;
    QString artist;     // credito de artista de la pista
    QString artistIds;
};

struct MbMedium {
    int position = 0;
    int trackCount = 0;
    QString format;
    QList<MbTrack> tracks;
};

// Edicion (release). Puede venir de una busqueda (sin pistas) o de un lookup
// completo (con media y tracks).
struct MbRelease {
    QString id;
    QString title;
    QString date;
    QString country;
    QString status;
    QString packaging;
    QString barcode;
    QString disambiguation;
    QString artistCredit;
    QString artistIds;
    QString releaseGroupId;
    QString releaseGroupTitle;
    QString label;
    QString catalogNumber;
    int totalTrackCount = 0; // track-count de la busqueda
    bool coverFront = false;
    QList<MbMedium> media;

    QList<MbTrack> flatTracks() const; // todas las pistas con disc asignado
    int trackCount() const;            // pistas reales si hay detalle; si no, totalTrackCount
    int year() const;                  // primeros 4 digitos de date
};

// Una edicion que contiene una grabacion (resultado de buscar grabaciones).
struct MbRecordingRelease {
    QString id;
    QString title;
    QString date;
    QString country;
    int trackCount = 0;
};

// Grabacion (resultado de /recording?query=...).
struct MbRecording {
    QString id;
    QString title;
    QString artistCredit;
    QString artistIds;
    int lengthMs = 0;
    int mbScore = 0; // relevancia 0..100 de MusicBrainz
    QList<MbRecordingRelease> releases;
};

// Candidato listo para mostrar/aplicar sobre un grupo de pistas locales.
struct MbCandidate {
    enum class Source { ReleaseSearch, RecordingSearch, ManualRelease, ManualRecording };

    Source source = Source::ReleaseSearch;
    MbRelease release;
    // Si >= 0: aplicar solo la pista candidate.release.flatTracks()[indice]
    // (coincidencia por grabacion). -1 = emparejar la edicion completa.
    int recordingTrackIndex = -1;
    QString matchedRecordingId;
    QString pendingReleaseId; // para resultados manuales por grabacion sin detalle
    QString recordingTitle;   // titulo/artista de la grabacion (busquedas por pista)
    QString recordingArtist;
    bool detailsLoaded = true;
    double score = 0.0; // 0..1

    bool isRecordingMatch() const { return recordingTrackIndex >= 0 || !matchedRecordingId.isEmpty(); }
    bool isManual() const { return source == Source::ManualRelease || source == Source::ManualRecording; }
    QString displayTitle() const;  // para la tabla de resultados
    QString displayArtist() const;
    QString displayAlbum() const;
};
