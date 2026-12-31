#include "ui/MusicBrainzController.h"

#include <QProgressDialog>

#include <atomic>

#include "ui/BackgroundCall.h"
#include "ui/ProgressCount.h"

namespace {
void setupProgress(QProgressDialog &progress)
{
    progress.setWindowTitle(QStringLiteral("MusicBrainz"));
    progress.setWindowModality(Qt::ApplicationModal);
    progress.setMinimumDuration(0);
    progress.setAutoClose(false);
    progress.setAutoReset(false);
}
} // namespace

bool MusicBrainzController::searchGroups(const QList<MbGroup> &groups, QWidget *parent,
                                         QList<MbGroupResult> *results)
{
    QProgressDialog progress(QStringLiteral("Consultando MusicBrainz…"), QStringLiteral("Cancelar"),
                             0, static_cast<int>(groups.size()), parent);
    setupProgress(progress);
    showCountInProgress(progress);
    progress.setMinimumWidth(480);
    std::atomic_bool cancelled = false;
    QObject::connect(&progress, &QProgressDialog::canceled, &progress, [&cancelled]() { cancelled = true; });
    progress.show();

    for (int i = 0; i < groups.size() && !cancelled; ++i) {
        const MbGroup group = groups.at(i);
        const QString header = QStringLiteral("Consultando MusicBrainz (%1 de %2)…\n%3")
                                   .arg(i + 1).arg(groups.size()).arg(group.label());
        progress.setValue(i);
        progress.setLabelText(header);
        MbGroupResult res;
        runInBackground([&]() {
            res = m_service.searchGroup(
                group, [&cancelled]() { return cancelled.load(); },
                [&progress, &header](const QString &msg) {
                    // Se llama desde el otro hilo: la etiqueta se cambia en el de la interfaz.
                    const QString text = header + QLatin1Char('\n') + msg.left(90);
                    QMetaObject::invokeMethod(&progress, [&progress, text]() { progress.setLabelText(text); },
                                              Qt::QueuedConnection);
                });
        });
        if (!cancelled)
            results->append(res);
    }
    const bool completed = !cancelled;
    progress.close();
    return completed;
}

bool MusicBrainzController::cover(const QString &releaseId, QWidget *parent, QByteArray *data,
                                  QString *mime, QString *error)
{
    if (m_coverCache.contains(releaseId)) {
        *data = m_coverCache.value(releaseId).first;
        *mime = m_coverCache.value(releaseId).second;
        return !data->isEmpty();
    }
    if (m_coverFailed.contains(releaseId))
        return false;

    QProgressDialog progress(QStringLiteral("Descargando la portada del Cover Art Archive…"), QString(),
                             0, 0, parent);
    setupProgress(progress);
    progress.setCancelButton(nullptr);
    progress.show();
    bool ok = false;
    runInBackground([&]() { ok = m_client.downloadCover(releaseId, data, mime, error); });
    progress.close();

    if (ok && !data->isEmpty()) {
        m_coverCache.insert(releaseId, { *data, *mime });
        return true;
    }
    m_coverFailed.insert(releaseId);
    data->clear();
    mime->clear();
    return false;
}
