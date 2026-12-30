#pragma once

#include <QList>
#include <QMetaType>
#include <QObject>
#include <QSet>
#include <QString>
#include <QStringList>

#include <atomic>

#include "core/TrackFields.h"

// Un archivo a exportar: copia del original con las etiquetas indicadas.
struct ExportItem {
    QString sourcePath;
    QString suffix;       // extension sin punto, minuscula
    QString destPath;     // ruta final; vacia = omitido
    TrackFields original; // valores de partida (para el informe)
    TrackFields fields;   // valores que se escribiran en la copia
    bool coverFromSource = false; // portada diferida: leerla del archivo fuente
    bool coverChanged = false;    // la portada actual difiere de la linea base
    QStringList notes;    // notas de conversion para el informe
    QStringList warnings; // tokens sin lectura fiable detectados al convertir
};

struct ExportOutcome {
    enum class Status { Ok, Skipped, Failed };
    Status status = Status::Failed;
    QString sourcePath;
    QString destPath;
    QString message;
    QStringList changedFields;
    QStringList notes;
    QStringList warnings;
};

struct ExportReport {
    QList<ExportOutcome> outcomes;
    bool cancelled = false;
    int pending = 0; // pistas que no se llegaron a procesar por cancelar
};

// Opciones de destino de los archivos nuevos (nombre, carpetas y colisiones).
struct ExportNaming {
    int mode = 1;               // 0 = junto al archivo original, 1 = en outputFolder
    QString outputFolder;       // ultima carpeta de destino usada (mode == 1)
    int folderMode = 1;         // 0 sin subcarpetas, 1 artista/album, 2 artista/album/disco,
                                // 3 como en el origen, 4 personalizada
    QString folderTemplate = QStringLiteral("{artist}/{album}");
    int nameMode = 2;           // 0 original, 1 original + sufijo, 2 "#. Titulo",
                                // 3 Titulo, 4 Artista - Titulo, 5 "#. Nombre original",
                                // 6 personalizada
    QString suffix = QStringLiteral(" [romaji]"); // solo nameMode == 1
    QString nameTemplate = QStringLiteral("{track:02}. {title}");
    int collision = 0;          // 0 = renombrar con (2), 1 = omitir, 2 = sobrescribir
    QString outputSuffix;       // vacio = extension del origen; p. ej. "mp3" al convertir
};

// Datos de una pista para la vista previa de nombres del dialogo de guardado.
struct ExportPreviewEntry {
    QString sourcePath;
    QString rootDir;
    TrackFields fields;
};

Q_DECLARE_METATYPE(ExportReport)

namespace Export {

// Modos de ExportNaming (para no depender de numeros magicos).
enum DestinationMode { NextToOriginal = 0, OutputFolder = 1 };
enum FolderMode { NoFolders = 0, ArtistAlbum = 1, ArtistAlbumDisc = 2, MirrorSource = 3, CustomFolders = 4 };
enum NameMode { OriginalName = 0, OriginalNameWithSuffix = 1, TrackTitle = 2, TitleOnly = 3,
                ArtistTitle = 4, TrackOriginalName = 5, CustomName = 6 };

QStringList supportedExtensions();
bool isSupportedExtension(const QString &suffix);

// Sustituye marcadores ({title}, {artist}, {album}, {albumartist}, {genre},
// {year}, {track}, {disc}, {orig}, {suffix}; {track:02} / {disc:02} rellenan
// con ceros). Los marcadores sin valor quedan vacios.
QString expandTemplate(const QString &pattern, const TrackFields &fields,
                       const QString &sourcePath, const QString &suffix);

// Sanea un nombre de carpeta o de archivo: caracteres no validos -> '_', sin
// puntos/espacios finales, nombres reservados de Windows prefijados con '_' y
// longitud limitada. Devuelve fallback si queda vacio.
QString sanitizeComponent(const QString &text, const QString &fallback = QString());

// Nombre de archivo (con extension) para una pista segun las opciones.
QString fileNameFor(const TrackFields &fields, const QString &sourcePath,
                    const ExportNaming &naming);

// Subcarpeta relativa (con '/' o vacia) segun la estructura elegida.
QString relativeFolderFor(const TrackFields &fields, const QString &sourcePath,
                          const QString &rootDir, const ExportNaming &naming);

// Ruta de destino "teorica" (sin resolver colisiones) para una pista.
QString destinationFor(const QString &sourcePath, const QString &rootDir,
                       const TrackFields &fields, const ExportNaming &naming);

// Clave para comparar rutas (en Windows no distingue mayusculas).
QString pathKey(const QString &path);

// Aplica la politica de colisiones. Devuelve la ruta final o cadena vacia si
// la pista debe omitirse. Nunca devuelve la misma ruta que el original, ni una
// de 'originals' (claves pathKey de las pistas cargadas), ni repite un destino
// ya entregado en el lote ('reserved' guarda claves pathKey).
QString resolveDestination(const QString &candidate, const QString &sourcePath,
                           int collision, QSet<QString> &reserved,
                           const QSet<QString> &originals = {});

// Compara los campos deseados con los releidos del archivo escrito.
QStringList verifyFields(const TrackFields &want, const TrackFields &got);

// Renombrado atomico con reemplazo (temp -> dest). Devuelve false si falla.
bool replaceFileAtomically(const QString &tempPath, const QString &destPath);

// Copia el original a un .part, escribe las etiquetas, verifica releyendo y
// renombra de forma atomica. El original nunca se abre para escritura.
bool exportOne(const ExportItem &item, ExportOutcome *outcome);

} // namespace Export

// Trabajo en segundo plano: exporta los elementos en orden, con progreso y
// cancelacion. Se mueve a un QThread.
class ExportWorker : public QObject {
    Q_OBJECT
public:
    explicit ExportWorker(QList<ExportItem> items, QObject *parent = nullptr);
    void requestCancel() { m_cancel.store(true); }

public slots:
    void run();

signals:
    void progress(int done, int total, const QString &sourcePath);
    void finished(const ExportReport &report);

private:
    QList<ExportItem> m_items;
    std::atomic_bool m_cancel{ false };
};
