#include "core/ImportWorker.h"

#include <QDir>
#include <QFileInfo>

#include "core/TagIO.h"

ImportWorker::ImportWorker(QList<ImportCandidate> candidates, QObject *parent)
    : QObject(parent), m_candidates(std::move(candidates))
{
}

void ImportWorker::run()
{
    ImportResult result;
    const int total = static_cast<int>(m_candidates.size());
    for (int i = 0; i < total; ++i) {
        if (m_cancel.load()) {
            result.cancelled = true;
            break;
        }
        const ImportCandidate &c = m_candidates.at(i);
        const QString name = QFileInfo(c.filePath).fileName();
        emit progress(i, total, name);

        const QFileInfo fi(c.filePath);
        Track t;
        t.filePath = QDir::cleanPath(fi.absoluteFilePath());
        t.rootDir = c.rootDir;
        t.suffix = fi.suffix().toLower();
        QString err;
        if (!TagIO::read(t.filePath, t.suffix, &t.original, &err, &t.durationMs, false)) {
            result.problems << QStringLiteral("%1: %2").arg(name, err);
            emit progress(i + 1, total, name);
            continue;
        }
        t.current = t.original;
        result.tracks.append(t);
        emit progress(i + 1, total, name);
    }
    emit finished(result);
}
