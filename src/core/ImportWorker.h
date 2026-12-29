#pragma once

#include <QList>
#include <QMetaType>
#include <QObject>
#include <QString>
#include <QStringList>

#include <atomic>

#include "core/Track.h"

// Candidato a importar (archivo + carpeta raiz desde la que se cargo).
struct ImportCandidate {
    QString filePath;
    QString rootDir;
};

struct ImportResult {
    QList<Track> tracks;
    QStringList problems;
    bool cancelled = false;
};

Q_DECLARE_METATYPE(ImportResult)

// Lee etiquetas y duracion en segundo plano SIN cargar las portadas (carga
// diferida). Se usa para lotes grandes de archivos o carpetas.
class ImportWorker : public QObject {
    Q_OBJECT
public:
    explicit ImportWorker(QList<ImportCandidate> candidates, QObject *parent = nullptr);
    void requestCancel() { m_cancel.store(true); }

public slots:
    void run();

signals:
    void progress(int done, int total, const QString &name);
    void finished(const ImportResult &result);

private:
    QList<ImportCandidate> m_candidates;
    std::atomic_bool m_cancel{ false };
};
