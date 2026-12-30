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

using Export::pathKey;

// ---------------------------------------------------------------------------
// Guardar como nuevos archivos
// ---------------------------------------------------------------------------

ExportNaming MainWindow::namingFromSettings() const
{
    ExportNaming n;
    n.mode = m_settings.exportMode;
    n.outputFolder = m_settings.exportFolder;
    n.folderMode = m_settings.exportFolderMode;
    n.folderTemplate = m_settings.exportFolderTemplate;
    n.nameMode = m_settings.exportNameMode;
    n.nameTemplate = m_settings.exportNameTemplate;
    n.suffix = m_settings.exportSuffix;
    n.collision = m_settings.collision;
    return n;
}

void MainWindow::rememberNaming(const ExportNaming &naming)
{
    m_settings.exportMode = naming.mode;
    m_settings.exportFolder = naming.outputFolder;
    m_settings.exportFolderMode = naming.folderMode;
    m_settings.exportFolderTemplate = naming.folderTemplate;
    m_settings.exportNameMode = naming.nameMode;
    m_settings.exportNameTemplate = naming.nameTemplate;
    m_settings.exportSuffix = naming.suffix;
    m_settings.collision = naming.collision;
}

QSet<QString> MainWindow::loadedOriginals() const
{
    QSet<QString> keys;
    keys.reserve(m_tracks.size());
    for (const Track &t : m_tracks)
        keys.insert(Export::pathKey(t.filePath));
    return keys;
}

bool MainWindow::buildDestinationItems(const QList<int> &rows, const QList<TrackFields> &fieldSets,
                                       const QList<QStringList> &notesList,
                                       const QList<QStringList> &warningsList,
                                       const ExportNaming &naming, QList<ExportItem> *items) const
{
    if (!items || rows.size() != fieldSets.size())
        return false;
    QSet<QString> reserved;
    const QSet<QString> originals = loadedOriginals();
    for (int i = 0; i < rows.size(); ++i) {
        const Track &t = m_tracks.at(rows.at(i));
        const QString candidate = Export::destinationFor(t.filePath, t.rootDir, fieldSets.at(i), naming);
        const QString dest = Export::resolveDestination(candidate, t.filePath, naming.collision, reserved, originals);
        ExportItem item;
        item.sourcePath = t.filePath;
        item.suffix = t.suffix;
        item.destPath = dest;
        item.original = t.original;
        item.fields = fieldSets.at(i);
        item.coverFromSource = !t.coverStored;
        item.coverChanged = t.coverDirty;
        item.notes = notesList.value(i);
        item.warnings = warningsList.value(i);
        items->append(item);
    }
    return !items->isEmpty();
}

void MainWindow::onSaveAsNew()
{
    if (isBusy() || m_tracks.isEmpty())
        return;
    QList<int> rows;
    QList<TrackFields> fieldSets;
    for (int i = 0; i < m_tracks.size(); ++i) {
        if (m_tracks.at(i).isModified()) {
            rows << i;
            fieldSets << m_tracks.at(i).current;
        }
    }
    // Sin cambios pendientes (p. ej. justo despues de guardar): se pueden
    // volver a guardar las pistas seleccionadas (si hay 2 o mas) o todas las
    // cargadas, con los valores actuales y el destino que se elija.
    if (rows.isEmpty()) {
        const QList<int> sel = selectedRows();
        if (sel.size() >= 2) {
            for (int row : sel) {
                if (row >= 0 && row < m_tracks.size()) {
                    rows << row;
                    fieldSets << m_tracks.at(row).current;
                }
            }
        } else {
            for (int i = 0; i < m_tracks.size(); ++i) {
                rows << i;
                fieldSets << m_tracks.at(i).current;
            }
        }
    }
    if (rows.isEmpty())
        return;

    ExportNaming init = namingFromSettings();
    if (init.outputFolder.isEmpty())
        init.outputFolder = defaultOutputFolder();
    QList<ExportPreviewEntry> previews;
    previews.reserve(rows.size());
    for (int i = 0; i < rows.size(); ++i) {
        const Track &t = m_tracks.at(rows.at(i));
        previews.append({ t.filePath, t.rootDir, fieldSets.at(i) });
    }
    SaveDialog dlg(init, previews, m_settings.exportLastFileDir, this);
    if (dlg.exec() != QDialog::Accepted)
        return;
    const ExportNaming naming = dlg.naming();
    rememberNaming(naming);
    saveSettings();

    QList<ExportItem> items;
    const QList<QStringList> noNotes(rows.size());
    buildDestinationItems(rows, fieldSets, noNotes, noNotes, naming, &items);
    startExport(items, false);
}

// ---------------------------------------------------------------------------
// Conversor de formato (FFmpeg)
// ---------------------------------------------------------------------------

void MainWindow::onConvertFormat()
{
    if (m_tracks.isEmpty() || isBusy())
        return;

    const QList<int> sel = selectedRows();
    QList<int> scope;
    if (sel.size() >= 2) {
        scope = sel;
    } else {
        for (int i = 0; i < m_tracks.size(); ++i)
            scope << i;
    }
    if (scope.isEmpty())
        return;

    Settings working = m_settings;
    ConverterDialog dlg(m_tracks, scope, &working, this);
    connect(&dlg, &ConverterDialog::ffmpegPathChanged, this, [this](const QString &path) {
        m_settings.ffmpegPath = path;
        m_settings.save();
    });
    if (dlg.exec() != QDialog::Accepted) {
        // La ruta de FFmpeg elegida con Examinar ya se guardo en el aviso anterior.
        return;
    }
    m_settings.ffmpegPath = working.ffmpegPath;
    m_settings.convTarget = working.convTarget;
    m_settings.convProfile = working.convProfile;
    m_settings.convAdvanced = working.convAdvanced;
    saveSettings();

    const QString target = dlg.targetFormat();
    const ConvertOptions options = dlg.options();
    const QList<int> rows = dlg.eligibleRows();
    if (rows.isEmpty()) {
        QMessageBox::information(this, QStringLiteral("Convertir formato"),
                                 QStringLiteral("No hay pistas que convertir al formato elegido."));
        return;
    }
    const QString ffmpeg = Converter::resolveFfmpeg(m_settings.ffmpegPath);
    if (ffmpeg.isEmpty()) {
        QMessageBox::warning(this, QStringLiteral("Convertir formato"),
                             QStringLiteral("No se encontró FFmpeg. Indica su ruta en Ajustes → Conversión."));
        return;
    }

    // Destino de los archivos convertidos: mismo dialogo, con la extension destino.
    ExportNaming init = namingFromSettings();
    if (init.outputFolder.isEmpty())
        init.outputFolder = defaultOutputFolder();
    init.outputSuffix = Converter::outputExtension(target);
    QList<ExportPreviewEntry> previews;
    previews.reserve(rows.size());
    for (int row : rows) {
        if (row < 0 || row >= m_tracks.size())
            continue;
        const Track &t = m_tracks.at(row);
        previews.append({ t.filePath, t.rootDir, t.current });
    }
    SaveDialog saveDlg(init, previews, m_settings.exportLastFileDir, this);
    if (saveDlg.exec() != QDialog::Accepted)
        return;
    ExportNaming naming = saveDlg.naming();
    rememberNaming(naming);
    saveSettings();

    naming.outputSuffix = Converter::outputExtension(target);
    QSet<QString> reserved;
    const QSet<QString> originals = loadedOriginals();
    QList<ConvertItem> items;
    for (int row : rows) {
        if (row < 0 || row >= m_tracks.size())
            continue;
        const Track &t = m_tracks.at(row);
        const QString candidate = Export::destinationFor(t.filePath, t.rootDir, t.current, naming);
        const QString dest = Export::resolveDestination(candidate, t.filePath, naming.collision, reserved, originals);
        ConvertItem item;
        item.sourcePath = t.filePath;
        item.destPath = dest;
        item.fields = t.current;
        item.coverFromSource = !t.coverStored;
        items.append(item);
    }
    if (items.isEmpty())
        return;
    startConversion(ffmpeg, options, items);
}

void MainWindow::startConversion(const QString &ffmpeg, const ConvertOptions &options,
                                 const QList<ConvertItem> &items)
{
    if (items.isEmpty() || isBusy())
        return;

    auto *thread = new QThread(this);
    auto *worker = new ConversionWorker(ffmpeg, options, items);
    worker->moveToThread(thread);
    m_convThread = thread;
    m_convWorker = worker;

    auto *progress = new TaskProgressDialog(
        QStringLiteral("Convirtiendo a %1").arg(Converter::displayName(options.target)),
        static_cast<int>(items.size()), this);
    progress->onCancel = [worker]() { worker->requestCancel(); };
    progress->show();

    connect(worker, &ConversionWorker::progress, this,
            [progress](int done, int total, const QString &name) { progress->setProgress(done, total, name); });
    connect(worker, &ConversionWorker::finished, this,
            [this, progress, thread](const ConvertReport &report) {
                progress->hide();
                progress->deleteLater();
                thread->quit();
                thread->wait();
                thread->deleteLater();
                m_convThread = nullptr;
                m_convWorker = nullptr;
                onConversionFinished(report);
            });
    connect(thread, &QThread::finished, worker, &QObject::deleteLater);
    connect(thread, &QThread::started, worker, &ConversionWorker::run);
    thread->start();
    updateActions();
}

void MainWindow::onConversionFinished(const ConvertReport &report)
{
    int ok = 0, skipped = 0, failed = 0;
    QString lastOkDir;
    for (const ConvertOutcome &o : report.outcomes) {
        if (o.status == ConvertOutcome::Status::Ok) {
            ++ok;
            lastOkDir = QFileInfo(o.destPath).absolutePath();
        } else if (o.status == ConvertOutcome::Status::Skipped) {
            ++skipped;
        } else {
            ++failed;
        }
    }
    if (!lastOkDir.isEmpty()) {
        m_settings.exportLastFileDir = lastOkDir;
        saveSettings();
    }
    updateActions();

    QString summary = QStringLiteral("%1 archivo(s) convertido(s) · %2 omitido(s) · %3 con error")
                          .arg(ok).arg(skipped).arg(failed);
    if (report.cancelled)
        summary += QStringLiteral(" · cancelado (%1 sin procesar)").arg(report.pending);
    ReportDialog dlg(QStringLiteral("Conversión de formato"), summary, Converter::reportText(report), this);
    dlg.exec();
    showStatus(summary, 12000);
}

void MainWindow::startExport(const QList<ExportItem> &items, bool autoMode)
{
    if (items.isEmpty() || isBusy())
        return;

    auto *thread = new QThread(this);
    auto *worker = new ExportWorker(items);
    worker->moveToThread(thread);
    m_exportThread = thread;
    m_worker = worker;

    auto *progress = new TaskProgressDialog(
        autoMode ? QStringLiteral("Convirtiendo y guardando") : QStringLiteral("Guardando archivos nuevos"),
        static_cast<int>(items.size()), this);
    progress->onCancel = [worker]() { worker->requestCancel(); };
    progress->show();

    connect(worker, &ExportWorker::progress, this,
            [progress](int done, int total, const QString &name) { progress->setProgress(done, total, name); });
    connect(worker, &ExportWorker::finished, this,
            [this, progress, thread, worker, autoMode](const ExportReport &report) {
                progress->hide();
                progress->deleteLater();
                thread->quit();
                thread->wait();
                thread->deleteLater();
                m_exportThread = nullptr;
                m_worker = nullptr;
                Q_UNUSED(worker);
                onExportFinished(report, autoMode);
            });
    connect(thread, &QThread::finished, worker, &QObject::deleteLater);
    connect(thread, &QThread::started, worker, &ExportWorker::run);
    thread->start();
}

void MainWindow::onExportFinished(const ExportReport &report, bool autoMode)
{
    // Las pistas exportadas con exito quedan como "Guardado" y se pueden
    // volver a guardar cuando se quiera.
    QHash<QString, int> rowByPath;
    rowByPath.reserve(m_tracks.size());
    for (int i = 0; i < m_tracks.size(); ++i)
        rowByPath.insert(pathKey(m_tracks.at(i).filePath), i);

    QString lastOkDir;
    bool touched = false;
    for (const ExportOutcome &o : report.outcomes) {
        if (o.status != ExportOutcome::Status::Ok)
            continue;
        lastOkDir = QFileInfo(o.destPath).absolutePath();
        const auto it = rowByPath.constFind(pathKey(o.sourcePath));
        if (it == rowByPath.constEnd())
            continue;
        const int row = it.value();
        Track &t = m_tracks[row];
        if (!autoMode) {
            // La linea base pasa a ser el estado actual; la portada original
            // sigue siendo diferida si no se modifico.
            t.original = t.current;
            t.original.cover.clear();
            t.original.coverMime.clear();
            t.coverDirty = false;
            t.preConvert.clear();
            t.converted = false;
            t.warnings.clear();
            t.hasPreMb = false;
            t.preMbFields = TrackFields();
            t.preMbCoverStored = false;
            t.preMbCoverDirty = false;
        }
        t.savedOnce = true;
        refreshRowState(row);
        touched = true;
    }
    if (!lastOkDir.isEmpty()) {
        // Recordar la ruta donde se guardo el ultimo archivo generado.
        m_settings.exportLastFileDir = lastOkDir;
        saveSettings();
    }
    if (touched)
        markProjectDirty();
    refreshEditor();
    updateActions();

    int ok = 0, skipped = 0, failed = 0;
    for (const ExportOutcome &o : report.outcomes) {
        if (o.status == ExportOutcome::Status::Ok) ++ok;
        else if (o.status == ExportOutcome::Status::Skipped) ++skipped;
        else ++failed;
    }
    QString summary = QStringLiteral("%1 archivo(s) creado(s) · %2 omitido(s) · %3 con error").arg(ok).arg(skipped).arg(failed);
    if (report.cancelled)
        summary += QStringLiteral(" · cancelado (%1 sin procesar)").arg(report.pending);

    const QString details = ReportDialog::buildReport(report, autoMode, static_cast<int>(report.outcomes.size()));
    ReportDialog dlg(autoMode ? QStringLiteral("Conversión y guardado") : QStringLiteral("Archivos nuevos"),
                     summary, details, this);
    dlg.exec();
    showStatus(summary, 12000);
}
