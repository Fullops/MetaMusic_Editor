#pragma once

#include <QList>
#include <QObject>
#include <QSet>
#include <QString>
#include <QStringList>

#include "core/Converter.h"
#include "core/Exporter.h"

class ControllerHost;
class QThread;
class QWidget;

// Guardar como archivos nuevos y convertir de formato: destinos, dialogos,
// hilos de trabajo e informes.
class ExportController : public QObject {
public:
    ExportController(ControllerHost &host, QWidget *window);

    bool isRunning() const { return m_exportThread || m_convThread; }

    void saveAsNew();
    void convertFormat();

    // Usados tambien por "convertir a romaji y guardar sin revisar".
    ExportNaming namingFromSettings() const;
    void rememberNaming(const ExportNaming &naming);
    bool buildDestinationItems(const QList<int> &rows, const QList<TrackFields> &fieldSets,
                               const QList<QStringList> &notes, const QList<QStringList> &warnings,
                               const ExportNaming &naming, QList<ExportItem> *items) const;
    void startExport(const QList<ExportItem> &items, bool autoMode);

    enum class Unchanged { Include, Skip, Cancel };
    // Pregunta si tambien se guardan las pistas sin cambios (p. ej. para
    // organizarlas en carpetas). total incluye las "changed" modificadas.
    Unchanged askUnchanged(int changed, int total) const;
    // Lo mismo al convertir, con las pistas que ya estan en el formato destino.
    Unchanged askSameFormat(int same, const QString &target) const;

private:
    // Rutas de los archivos cargados: nunca pueden usarse como destino.
    QSet<QString> loadedOriginals() const;
    void startConversion(const QString &ffmpeg, const ConvertOptions &options,
                         const QList<ConvertItem> &items);
    void onConversionFinished(const ConvertReport &report);
    void onExportFinished(const ExportReport &report, bool autoMode);

    ControllerHost &m_host;
    QWidget *m_window = nullptr;
    QThread *m_exportThread = nullptr;
    ExportWorker *m_worker = nullptr;
    QThread *m_convThread = nullptr;
    ConversionWorker *m_convWorker = nullptr;
};
