// Parte de MainWindow (ver MainWindow.cpp).
#include "ui/MainWindow.h"

#include <QAction>
#include <QApplication>
#include <QCheckBox>
#include <QCloseEvent>
#include <QDir>
#include <QDirIterator>
#include <QDragEnterEvent>
#include <QDropEvent>
#include <QFile>
#include <QFileDialog>
#include <QFileInfo>
#include <QHBoxLayout>
#include <QHeaderView>
#include <QIcon>
#include <QItemSelectionModel>
#include <QKeyEvent>
#include <QLabel>
#include <QMenu>
#include <QMenuBar>
#include <QMessageBox>
#include <QMimeData>
#include <QProgressBar>
#include <QProgressDialog>
#include <QPushButton>
#include <QScrollArea>
#include <QSet>
#include <QSettings>
#include <QSignalBlocker>
#include <QSplitter>
#include <QStandardPaths>
#include <QStatusBar>
#include <QTableView>
#include <QThread>
#include <QTimer>
#include <QToolBar>
#include <QUrl>
#include <QVBoxLayout>

#include <algorithm>
#include <functional>

#include "app/AppPaths.h"
#include "core/ImportWorker.h"
#include "core/ProjectFile.h"
#include "core/TagIO.h"
#include "ui/ConverterDialog.h"
#include "ui/MusicBrainzDialog.h"
#include "ui/RemoveConfirmDialog.h"
#include "ui/ReportDialog.h"
#include "ui/SaveDialog.h"
#include "ui/SettingsDialog.h"
#include "ui/TaskProgressDialog.h"
#include "ui/TrackEditorWidget.h"
#include "ui/TrackTableModel.h"
#include "ui/UiTheme.h"

// ---------------------------------------------------------------------------
// MusicBrainz
// ---------------------------------------------------------------------------

void MainWindow::configureMusicBrainz()
{
    m_musicBrainz.setContact(m_settings.mbContact);
    m_mbOptions.writeIds = m_settings.mbWriteIds;
    m_mbOptions.downloadCover = m_settings.mbDownloadCover;
}

bool MainWindow::applyMbCandidate(const MbGroup &group, const MbCandidate &candidate)
{
    if (!candidate.detailsLoaded)
        return false;
    const MbMappingResult map = MusicBrainzService::mapCandidate(group, candidate, m_mbOptions.writeIds);
    if (!map.anyMapped())
        return false;

    // Portada del Cover Art Archive (opcional, con cache por edicion).
    bool setCover = false;
    QByteArray coverData;
    QString coverMime;
    QString coverErr;
    if (m_mbOptions.downloadCover && candidate.release.coverFront && !candidate.release.id.isEmpty()) {
        setCover = m_musicBrainz.cover(candidate.release.id, this, &coverData, &coverMime, &coverErr);
    }

    int applied = 0;
    for (int j = 0; j < group.rows.size(); ++j) {
        if (map.mappedIndex.value(j, -1) < 0)
            continue;
        const int row = group.rows.at(j);
        if (row < 0 || row >= m_tracks.size())
            continue;
        Track &t = m_tracks[row];
        if (!t.hasPreMb) {
            t.preMbFields = t.current;
            t.preMbCoverStored = t.coverStored;
            t.preMbCoverDirty = t.coverDirty;
            t.hasPreMb = true;
        }
        const QByteArray prevCover = t.current.cover;
        const QString prevCoverMime = t.current.coverMime;
        const bool prevCoverStored = t.coverStored;
        const bool prevCoverDirty = t.coverDirty;
        t.current = map.fields.at(j);
        if (setCover) {
            t.current.cover = coverData;
            t.current.coverMime = coverMime;
            t.coverStored = true;
            t.coverDirty = true;
        } else {
            // Se conserva la portada que tuviera la pista (propia o diferida).
            t.current.cover = prevCover;
            t.current.coverMime = prevCoverMime;
            t.coverStored = prevCoverStored;
            t.coverDirty = prevCoverDirty;
        }
        // Los datos de MusicBrainz sustituyen a la conversion pendiente.
        t.preConvert.clear();
        t.converted = false;
        t.warnings.clear();
        refreshRowState(row);
        ++applied;
    }
    if (applied == 0)
        return false;

    if (!coverErr.isEmpty() && m_mbOptions.downloadCover && candidate.release.coverFront)
        showStatus(QStringLiteral("MusicBrainz: no se pudo descargar la portada (%1). Se conserva la actual.").arg(coverErr), 12000);
    markProjectDirty();
    refreshEditor();
    updateActions();
    return true;
}

void MainWindow::onMusicBrainz()
{
    if (m_tracks.isEmpty() || isBusy())
        return;
    configureMusicBrainz();

    QList<int> scope = selectedRows();
    if (scope.isEmpty()) {
        for (int i = 0; i < m_tracks.size(); ++i)
            scope << i;
    }
    const QList<MbGroup> groups = MusicBrainzService::groupRows(m_tracks, scope);
    if (groups.isEmpty())
        return;

    // Fase 1: busqueda automatica (con barra de progreso y cancelacion).
    QList<MbGroupResult> results;
    if (!m_musicBrainz.searchGroups(groups, this, &results)) {
        showStatus(QStringLiteral("Consulta a MusicBrainz cancelada."), 6000);
        return;
    }

    // Fase 2: aplicar los grupos con una unica coincidencia fiable.
    int autoTracks = 0;
    int autoGroups = 0;
    QList<MbGroupResult> pending;
    for (const MbGroupResult &res : results) {
        if (m_settings.mbAutoApply && res.autoConfident && !res.candidates.isEmpty()
            && applyMbCandidate(res.group, res.candidates.first())) {
            autoTracks += static_cast<int>(res.group.rows.size());
            ++autoGroups;
        } else {
            pending.append(res);
        }
    }

    // Fase 3: dialogo para los grupos dudosos o sin resultados.
    int dialogGroups = 0;
    if (!pending.isEmpty()) {
        bool allErrors = true;
        QString firstError;
        for (const MbGroupResult &r : pending) {
            if (r.error.isEmpty() || !r.candidates.isEmpty()) {
                allErrors = false;
                break;
            }
            if (firstError.isEmpty())
                firstError = r.error;
        }
        if (allErrors && autoTracks == 0) {
            QMessageBox::warning(this, QStringLiteral("MusicBrainz"),
                                 QStringLiteral("No se pudo consultar MusicBrainz:\n\n%1\n\nComprueba la conexión a internet e inténtalo de nuevo.").arg(firstError));
            return;
        }
        MusicBrainzDialog dlg(pending, m_musicBrainz.client(), m_musicBrainz.service(), m_mbOptions,
                              [this, &dialogGroups](const MbGroup &group, const MbCandidate &cand) {
                                  if (applyMbCandidate(group, cand)) {
                                      ++dialogGroups;
                                      return true;
                                  }
                                  return false;
                              },
                              this);
        dlg.exec();
    }

    refreshEditor();
    updateActions();

    QString msg;
    if (autoTracks > 0)
        msg += QStringLiteral("%1 pista(s) actualizadas automáticamente desde MusicBrainz (%2 grupo(s))").arg(autoTracks).arg(autoGroups);
    if (dialogGroups > 0) {
        if (!msg.isEmpty())
            msg += QStringLiteral("; ");
        msg += QStringLiteral("%1 grupo(s) aplicados desde el diálogo").arg(dialogGroups);
    }
    if (msg.isEmpty())
        msg = QStringLiteral("MusicBrainz: no se aplicó ningún cambio.");
    else
        msg += QStringLiteral(". Revisa los campos y pulsa «Guardar como nuevos archivos».");
    showStatus(msg, 15000);
}

void MainWindow::onUndoMusicBrainz()
{
    int restored = 0;
    for (int row = 0; row < m_tracks.size(); ++row) {
        Track &t = m_tracks[row];
        if (!t.hasPreMb)
            continue;
        t.current = t.preMbFields;
        t.coverStored = t.preMbCoverStored;
        t.coverDirty = t.preMbCoverDirty;
        t.hasPreMb = false;
        t.preMbFields = TrackFields();
        t.preMbCoverStored = false;
        t.preMbCoverDirty = false;
        refreshRowState(row);
        ++restored;
    }
    if (restored == 0) {
        showStatus(QStringLiteral("No hay cambios de MusicBrainz que deshacer."));
        return;
    }
    markProjectDirty();
    refreshEditor();
    updateActions();
    showStatus(QStringLiteral("MusicBrainz deshecho en %1 pista(s).").arg(restored), 10000);
}
