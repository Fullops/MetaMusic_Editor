#include "ui/ExportController.h"

#include <QPushButton>

#include <QFileInfo>
#include <QHash>
#include <QMessageBox>
#include <QThread>

#include "ui/ControllerHost.h"
#include "ui/ConverterDialog.h"
#include "ui/ReportDialog.h"
#include "ui/SaveDialog.h"
#include "ui/TaskProgressDialog.h"

ExportController::ExportController(ControllerHost &host, QWidget *window)
    : QObject(window), m_host(host), m_window(window)
{
}

ExportNaming ExportController::namingFromSettings() const
{
    ExportNaming n;
    n.mode = m_host.settings().exportMode;
    n.outputFolder = m_host.settings().exportFolder;
    n.folderMode = m_host.settings().exportFolderMode;
    n.folderTemplate = m_host.settings().exportFolderTemplate;
    n.nameMode = m_host.settings().exportNameMode;
    n.nameTemplate = m_host.settings().exportNameTemplate;
    n.suffix = m_host.settings().exportSuffix;
    n.collision = m_host.settings().collision;
    return n;
}

void ExportController::rememberNaming(const ExportNaming &naming)
{
    m_host.settings().exportMode = naming.mode;
    m_host.settings().exportFolder = naming.outputFolder;
    m_host.settings().exportFolderMode = naming.folderMode;
    m_host.settings().exportFolderTemplate = naming.folderTemplate;
    m_host.settings().exportNameMode = naming.nameMode;
    m_host.settings().exportNameTemplate = naming.nameTemplate;
    m_host.settings().exportSuffix = naming.suffix;
    m_host.settings().collision = naming.collision;
}

QSet<QString> ExportController::loadedOriginals() const
{
    QSet<QString> keys;
    keys.reserve(m_host.hostTracks().size());
    for (const Track &t : m_host.hostTracks())
        keys.insert(Export::pathKey(t.filePath));
    return keys;
}

bool ExportController::buildDestinationItems(const QList<int> &rows, const QList<TrackFields> &fieldSets,
                                       const QList<QStringList> &notesList,
                                       const QList<QStringList> &warningsList,
                                       const ExportNaming &naming, QList<ExportItem> *items) const
{
    if (!items || rows.size() != fieldSets.size())
        return false;
    QSet<QString> reserved;
    const QSet<QString> originals = loadedOriginals();
    for (int i = 0; i < rows.size(); ++i) {
        const Track &t = m_host.hostTracks().at(rows.at(i));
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

ExportController::Unchanged ExportController::askUnchanged(int changed, int total) const
{
    QMessageBox box(QMessageBox::Question, QStringLiteral("Guardar como nuevos archivos"),
                    changed > 0
                        ? QStringLiteral("%1 de %2 pistas tienen cambios y %3 no.\n\n"
                                         "¿Guardar también las que no tienen cambios? Así quedan todas organizadas "
                                         "en la carpeta de destino.").arg(changed).arg(total).arg(total - changed)
                        : QStringLiteral("Ninguna de las %1 pistas tiene cambios.\n\n"
                                         "¿Guardarlas igualmente, para organizarlas en la carpeta de destino?").arg(total),
                    QMessageBox::NoButton, m_window);
    box.setObjectName(QStringLiteral("unchangedTracksBox"));
    QPushButton *all = box.addButton(QStringLiteral("Guardar todas (%1)").arg(total), QMessageBox::AcceptRole);
    all->setObjectName(QStringLiteral("saveAllButton"));
    QPushButton *onlyChanged = nullptr;
    if (changed > 0) {
        onlyChanged = box.addButton(QStringLiteral("Solo las modificadas (%1)").arg(changed),
                                    QMessageBox::ActionRole);
        onlyChanged->setObjectName(QStringLiteral("saveChangedButton"));
    }
    box.addButton(QStringLiteral("Cancelar"), QMessageBox::RejectRole);
    box.setDefaultButton(all);
    box.exec();
    if (box.clickedButton() == all)
        return Unchanged::Include;
    return onlyChanged && box.clickedButton() == onlyChanged ? Unchanged::Skip : Unchanged::Cancel;
}

ExportController::Unchanged ExportController::askSameFormat(int same, const QString &target) const
{
    QMessageBox box(QMessageBox::Question, QStringLiteral("Convertir formato"),
                    QStringLiteral("%1 pista(s) ya están en formato %2.\n\n"
                                   "¿Guardarlas también en el destino? Se copian sin recomprimir, con sus metadatos actuales.")
                        .arg(same).arg(Converter::displayName(target)),
                    QMessageBox::NoButton, m_window);
    box.setObjectName(QStringLiteral("sameFormatBox"));
    QPushButton *include = box.addButton(QStringLiteral("Copiarlas también"), QMessageBox::AcceptRole);
    include->setObjectName(QStringLiteral("copySameButton"));
    QPushButton *skip = box.addButton(QStringLiteral("Solo convertir"), QMessageBox::ActionRole);
    skip->setObjectName(QStringLiteral("convertOnlyButton"));
    box.addButton(QStringLiteral("Cancelar"), QMessageBox::RejectRole);
    box.setDefaultButton(include);
    box.exec();
    if (box.clickedButton() == include)
        return Unchanged::Include;
    return box.clickedButton() == skip ? Unchanged::Skip : Unchanged::Cancel;
}

void ExportController::saveAsNew()
{
    if (m_host.isBusy() || m_host.hostTracks().isEmpty())
        return;
    QList<int> rows;
    QList<TrackFields> fieldSets;
    for (int i = 0; i < m_host.hostTracks().size(); ++i) {
        if (m_host.hostTracks().at(i).isModified()) {
            rows << i;
            fieldSets << m_host.hostTracks().at(i).current;
        }
    }
    if (!rows.isEmpty() && rows.size() < m_host.hostTracks().size()) {
        const Unchanged answer = askUnchanged(static_cast<int>(rows.size()),
                                              static_cast<int>(m_host.hostTracks().size()));
        if (answer == Unchanged::Cancel)
            return;
        if (answer == Unchanged::Include) {
            rows.clear();
            fieldSets.clear();
            for (int i = 0; i < m_host.hostTracks().size(); ++i) {
                rows << i;
                fieldSets << m_host.hostTracks().at(i).current;
            }
        }
    }
    // Sin cambios pendientes (p. ej. justo despues de guardar): se pueden
    // volver a guardar las pistas seleccionadas (si hay 2 o mas) o todas las
    // cargadas, con los valores actuales y el destino que se elija.
    if (rows.isEmpty()) {
        const QList<int> sel = m_host.selectedRows();
        if (sel.size() >= 2) {
            for (int row : sel) {
                if (row >= 0 && row < m_host.hostTracks().size()) {
                    rows << row;
                    fieldSets << m_host.hostTracks().at(row).current;
                }
            }
        } else {
            for (int i = 0; i < m_host.hostTracks().size(); ++i) {
                rows << i;
                fieldSets << m_host.hostTracks().at(i).current;
            }
        }
    }
    if (rows.isEmpty())
        return;

    ExportNaming init = namingFromSettings();
    if (init.outputFolder.isEmpty())
        init.outputFolder = m_host.defaultOutputFolder();
    QList<ExportPreviewEntry> previews;
    previews.reserve(rows.size());
    for (int i = 0; i < rows.size(); ++i) {
        const Track &t = m_host.hostTracks().at(rows.at(i));
        previews.append({ t.filePath, t.rootDir, fieldSets.at(i) });
    }
    SaveDialog dlg(init, previews, m_host.settings().exportLastFileDir, m_window);
    if (dlg.exec() != QDialog::Accepted)
        return;
    const ExportNaming naming = dlg.naming();
    rememberNaming(naming);
    m_host.saveSettings();

    QList<ExportItem> items;
    const QList<QStringList> noNotes(rows.size());
    buildDestinationItems(rows, fieldSets, noNotes, noNotes, naming, &items);
    startExport(items, false);
}

void ExportController::convertFormat()
{
    if (m_host.hostTracks().isEmpty() || m_host.isBusy())
        return;

    const QList<int> sel = m_host.selectedRows();
    QList<int> scope;
    if (sel.size() >= 2) {
        scope = sel;
    } else {
        for (int i = 0; i < m_host.hostTracks().size(); ++i)
            scope << i;
    }
    if (scope.isEmpty())
        return;

    Settings working = m_host.settings();
    ConverterDialog dlg(m_host.hostTracks(), scope, &working, m_window);
    connect(&dlg, &ConverterDialog::ffmpegPathChanged, this, [this](const QString &path) {
        m_host.settings().ffmpegPath = path;
        m_host.settings().save();
    });
    if (dlg.exec() != QDialog::Accepted) {
        // La ruta de FFmpeg elegida con Examinar ya se guardo en el aviso anterior.
        return;
    }
    m_host.settings().ffmpegPath = working.ffmpegPath;
    m_host.settings().convTarget = working.convTarget;
    m_host.settings().convProfile = working.convProfile;
    m_host.settings().convAdvanced = working.convAdvanced;
    m_host.saveSettings();

    const QString target = dlg.targetFormat();
    const ConvertOptions options = dlg.options();
    QList<int> rows = dlg.eligibleRows();
    if (rows.isEmpty()) {
        QMessageBox::information(m_window, QStringLiteral("Convertir formato"),
                                 QStringLiteral("No hay pistas que convertir al formato elegido."));
        return;
    }
    const QString ffmpeg = Converter::resolveFfmpeg(m_host.settings().ffmpegPath);
    if (ffmpeg.isEmpty()) {
        QMessageBox::warning(m_window, QStringLiteral("Convertir formato"),
                             QStringLiteral("No se encontró FFmpeg. Indica su ruta en Ajustes → Conversión."));
        return;
    }

    // Las que ya estan en el formato destino se pueden copiar junto a las demas.
    QSet<int> copyRows;
    for (int row : std::as_const(scope)) {
        if (!rows.contains(row))
            copyRows.insert(row);
    }
    if (!copyRows.isEmpty()) {
        const Unchanged answer = askSameFormat(static_cast<int>(copyRows.size()), target);
        if (answer == Unchanged::Cancel)
            return;
        if (answer == Unchanged::Include)
            rows = scope; // en el orden de la lista
        else
            copyRows.clear();
    }

    // Destino de los archivos convertidos: mismo dialogo, con la extension destino.
    ExportNaming init = namingFromSettings();
    if (init.outputFolder.isEmpty())
        init.outputFolder = m_host.defaultOutputFolder();
    init.outputSuffix = Converter::outputExtension(target);
    QList<ExportPreviewEntry> previews;
    previews.reserve(rows.size());
    for (int row : rows) {
        if (row < 0 || row >= m_host.hostTracks().size())
            continue;
        const Track &t = m_host.hostTracks().at(row);
        previews.append({ t.filePath, t.rootDir, t.current });
    }
    SaveDialog saveDlg(init, previews, m_host.settings().exportLastFileDir, m_window);
    if (saveDlg.exec() != QDialog::Accepted)
        return;
    ExportNaming naming = saveDlg.naming();
    rememberNaming(naming);
    m_host.saveSettings();

    naming.outputSuffix = Converter::outputExtension(target);
    QSet<QString> reserved;
    const QSet<QString> originals = loadedOriginals();
    QList<ConvertItem> items;
    for (int row : rows) {
        if (row < 0 || row >= m_host.hostTracks().size())
            continue;
        const Track &t = m_host.hostTracks().at(row);
        const QString candidate = Export::destinationFor(t.filePath, t.rootDir, t.current, naming);
        const QString dest = Export::resolveDestination(candidate, t.filePath, naming.collision, reserved, originals);
        ConvertItem item;
        item.sourcePath = t.filePath;
        item.destPath = dest;
        item.fields = t.current;
        item.coverFromSource = !t.coverStored;
        item.copyOnly = copyRows.contains(row);
        items.append(item);
    }
    if (items.isEmpty())
        return;
    startConversion(ffmpeg, options, items);
}

void ExportController::startConversion(const QString &ffmpeg, const ConvertOptions &options,
                                 const QList<ConvertItem> &items)
{
    if (items.isEmpty() || m_host.isBusy())
        return;

    auto *thread = new QThread(this);
    auto *worker = new ConversionWorker(ffmpeg, options, items);
    worker->moveToThread(thread);
    m_convThread = thread;
    m_convWorker = worker;

    auto *progress = new TaskProgressDialog(
        QStringLiteral("Convirtiendo a %1").arg(Converter::displayName(options.target)),
        static_cast<int>(items.size()), m_window);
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
    m_host.updateActions();
}

void ExportController::onConversionFinished(const ConvertReport &report)
{
    int ok = 0, copied = 0, skipped = 0, failed = 0;
    QString lastOkDir;
    for (const ConvertOutcome &o : report.outcomes) {
        if (o.status == ConvertOutcome::Status::Ok) {
            o.copied ? ++copied : ++ok;
            lastOkDir = QFileInfo(o.destPath).absolutePath();
        } else if (o.status == ConvertOutcome::Status::Skipped) {
            ++skipped;
        } else {
            ++failed;
        }
    }
    if (!lastOkDir.isEmpty()) {
        m_host.settings().exportLastFileDir = lastOkDir;
        m_host.saveSettings();
    }
    m_host.updateActions();

    QString summary = QStringLiteral("%1 archivo(s) convertido(s) · %2 omitido(s) · %3 con error")
                          .arg(ok).arg(skipped).arg(failed);
    if (copied > 0)
        summary += QStringLiteral(" · %1 copiado(s) sin recomprimir").arg(copied);
    if (report.cancelled)
        summary += QStringLiteral(" · cancelado (%1 sin procesar)").arg(report.pending);
    ReportDialog dlg(QStringLiteral("Conversión de formato"), summary, Converter::reportText(report), m_window);
    dlg.exec();
    m_host.showStatus(summary, 12000);
}

void ExportController::startExport(const QList<ExportItem> &items, bool autoMode)
{
    if (items.isEmpty() || m_host.isBusy())
        return;

    auto *thread = new QThread(this);
    auto *worker = new ExportWorker(items);
    worker->moveToThread(thread);
    m_exportThread = thread;
    m_worker = worker;

    auto *progress = new TaskProgressDialog(
        autoMode ? QStringLiteral("Convirtiendo y guardando") : QStringLiteral("Guardando archivos nuevos"),
        static_cast<int>(items.size()), m_window);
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

void ExportController::onExportFinished(const ExportReport &report, bool autoMode)
{
    // Las pistas exportadas con exito quedan como "Guardado" y se pueden
    // volver a guardar cuando se quiera.
    QHash<QString, int> rowByPath;
    rowByPath.reserve(m_host.hostTracks().size());
    for (int i = 0; i < m_host.hostTracks().size(); ++i)
        rowByPath.insert(Export::pathKey(m_host.hostTracks().at(i).filePath), i);

    QString lastOkDir;
    bool touched = false;
    for (const ExportOutcome &o : report.outcomes) {
        if (o.status != ExportOutcome::Status::Ok)
            continue;
        lastOkDir = QFileInfo(o.destPath).absolutePath();
        const auto it = rowByPath.constFind(Export::pathKey(o.sourcePath));
        if (it == rowByPath.constEnd())
            continue;
        const int row = it.value();
        Track &t = m_host.hostTracks()[row];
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
        m_host.refreshRowState(row);
        touched = true;
    }
    if (!lastOkDir.isEmpty()) {
        // Recordar la ruta donde se guardo el ultimo archivo generado.
        m_host.settings().exportLastFileDir = lastOkDir;
        m_host.saveSettings();
    }
    if (touched)
        m_host.markProjectDirty();
    m_host.refreshEditor();
    m_host.updateActions();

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
                     summary, details, m_window);
    dlg.exec();
    m_host.showStatus(summary, 12000);
}
