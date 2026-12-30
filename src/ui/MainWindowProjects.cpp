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

namespace {
constexpr int kAutoSaveIntervalMs = 30000; // copia de recuperacion periodica
} // namespace

// ---------------------------------------------------------------------------
// Proyectos, recuperacion y proyectos recientes
// ---------------------------------------------------------------------------

void MainWindow::updateWindowTitle()
{
    QString title = QStringLiteral("MetaMusic Editor");
    if (!m_projectPath.isEmpty())
        title = QFileInfo(m_projectPath).fileName() + QStringLiteral(" — ") + title;
    else if (m_projectDirty)
        title = QStringLiteral("Proyecto sin guardar — ") + title;
    if (m_projectDirty)
        title += QStringLiteral(" *");
    setWindowTitle(title);
}

void MainWindow::markProjectDirty()
{
    m_recoveryDirty = true;
    if (!m_projectDirty) {
        m_projectDirty = true;
        updateWindowTitle();
    }
    if (m_autoSaveTimer && m_settings.autoSaveRecovery && !m_autoSaveTimer->isActive())
        m_autoSaveTimer->start(kAutoSaveIntervalMs);
}

void MainWindow::removeRecoveryFile()
{
    QFile::remove(AppPaths::recoveryFile());
    m_recoveryDirty = false;
}

void MainWindow::updateAutoSaveTimer()
{
    if (!m_autoSaveTimer)
        return;
    if (m_settings.autoSaveRecovery) {
        if (!m_autoSaveTimer->isActive())
            m_autoSaveTimer->start(kAutoSaveIntervalMs);
    } else {
        m_autoSaveTimer->stop();
    }
}

bool MainWindow::saveRecoveryNow()
{
    if (!m_settings.autoSaveRecovery || m_tracks.isEmpty() || isBusy())
        return false;
    if (!m_recoveryDirty)
        return true;
    QString err;
    if (!ProjectFile::save(AppPaths::recoveryFile(), m_tracks, currentRow(), &err))
        return false;
    m_recoveryDirty = false;
    return true;
}

void MainWindow::addRecentProject(const QString &path)
{
    const QString clean = QDir::cleanPath(QFileInfo(path).absoluteFilePath());
    m_settings.recentProjects.removeAll(clean);
    m_settings.recentProjects.prepend(clean);
    while (m_settings.recentProjects.size() > 10)
        m_settings.recentProjects.removeLast();
    m_settings.save();
    updateRecentMenu();
}

void MainWindow::updateRecentMenu()
{
    if (!m_recentMenu)
        return;
    m_recentMenu->clear();
    QStringList valid;
    for (const QString &p : m_settings.recentProjects) {
        if (QFileInfo::exists(p))
            valid << p;
    }
    if (valid.size() != m_settings.recentProjects.size()) {
        m_settings.recentProjects = valid;
        m_settings.save();
    }
    if (valid.isEmpty()) {
        QAction *none = m_recentMenu->addAction(QStringLiteral("(sin proyectos recientes)"));
        none->setEnabled(false);
        return;
    }
    for (const QString &p : valid) {
        const QFileInfo fi(p);
        const QString label = fi.fileName() + QStringLiteral("  —  ") + QDir::toNativeSeparators(fi.absolutePath());
        QAction *a = m_recentMenu->addAction(label);
        a->setToolTip(QDir::toNativeSeparators(p));
        connect(a, &QAction::triggered, this, [this, p]() {
            if (isBusy() || !confirmDiscardCurrent(QStringLiteral("abrir otro proyecto")))
                return;
            QString err;
            if (!loadProjectFile(p, &err)) {
                QMessageBox::warning(this, QStringLiteral("Abrir proyecto"),
                                     QStringLiteral("No se pudo abrir el proyecto:\n%1").arg(err));
            }
        });
    }
    m_recentMenu->addSeparator();
    QAction *clear = m_recentMenu->addAction(QStringLiteral("Vaciar lista de recientes"));
    connect(clear, &QAction::triggered, this, [this]() {
        m_settings.recentProjects.clear();
        m_settings.save();
        updateRecentMenu();
    });
}

bool MainWindow::saveProjectFile(const QString &path, QString *error)
{
    if (isBusy())
        return false;
    QString err;
    if (!ProjectFile::save(path, m_tracks, currentRow(), &err)) {
        if (error)
            *error = err;
        return false;
    }
    m_projectPath = QDir::cleanPath(QFileInfo(path).absoluteFilePath());
    m_projectDirty = false;
    removeRecoveryFile();
    updateWindowTitle();
    addRecentProject(m_projectPath);
    updateActions();
    return true;
}

void MainWindow::replaceTracks(QList<Track> tracks, int selectedRow, const QString &projectPath, bool dirty)
{
    if (m_coverTimer)
        m_coverTimer->stop();
    m_pendingCoverRow = -1;
    m_lastEditorRow = -2;
    m_tracks = std::move(tracks);
    m_projectPath = projectPath;
    m_projectDirty = dirty;
    m_recoveryDirty = dirty;
    if (m_editor)
        m_editor->clearCoverCache();
    m_model->refreshAll();
    rebuildCounts();
    if (m_tracks.isEmpty()) {
        refreshEditor();
    } else {
        selectRow(qBound(0, selectedRow, static_cast<int>(m_tracks.size()) - 1));
    }
    updateWindowTitle();
    updateActions();
}

bool MainWindow::loadProjectFile(const QString &path, QString *error)
{
    if (isBusy())
        return false;
    QList<Track> tracks;
    int selectedRow = -1;
    QStringList missing;
    QString err;
    if (!ProjectFile::load(path, &tracks, &selectedRow, &missing, &err)) {
        if (error)
            *error = err;
        return false;
    }
    const QString clean = QDir::cleanPath(QFileInfo(path).absoluteFilePath());
    replaceTracks(tracks, selectedRow, clean, false);
    saveSettings();
    addRecentProject(clean);
    QString msg = QStringLiteral("Proyecto abierto: %1 pista(s).").arg(m_tracks.size());
    if (!missing.isEmpty())
        msg += QStringLiteral(" %1 archivo(s) original(es) no se encontraron en disco; sus metadatos se han restaurado igualmente.").arg(missing.size());
    showStatus(msg, 15000);
    return true;
}

bool MainWindow::saveProjectAsInteractive()
{
    if (isBusy())
        return false;
    QString startDir = m_projectPath.isEmpty()
                           ? QStandardPaths::writableLocation(QStandardPaths::DocumentsLocation)
                           : QFileInfo(m_projectPath).absolutePath();
    if (startDir.isEmpty())
        startDir = QDir::homePath();
    const QString suggested = m_projectPath.isEmpty()
                                  ? QDir(startDir).filePath(QStringLiteral("Mi proyecto.mmproj"))
                                  : m_projectPath;
    QString path = QFileDialog::getSaveFileName(this, QStringLiteral("Guardar proyecto"), suggested,
                                                ProjectFile::fileFilter());
    if (path.isEmpty())
        return false;
    if (QFileInfo(path).suffix().isEmpty())
        path += QStringLiteral(".mmproj");
    QString err;
    if (!saveProjectFile(path, &err)) {
        QMessageBox::warning(this, QStringLiteral("Guardar proyecto"),
                             QStringLiteral("No se pudo guardar el proyecto:\n%1").arg(err));
        return false;
    }
    showStatus(QStringLiteral("Proyecto guardado: %1").arg(QDir::toNativeSeparators(m_projectPath)), 12000);
    return true;
}

bool MainWindow::saveProjectInteractive()
{
    if (!m_projectPath.isEmpty()) {
        QString err;
        if (!saveProjectFile(m_projectPath, &err)) {
            QMessageBox::warning(this, QStringLiteral("Guardar proyecto"),
                                 QStringLiteral("No se pudo guardar el proyecto:\n%1").arg(err));
            return false;
        }
        showStatus(QStringLiteral("Proyecto guardado: %1").arg(QDir::toNativeSeparators(m_projectPath)), 12000);
        return true;
    }
    return saveProjectAsInteractive();
}

bool MainWindow::promptUnsavedChanges(const QString &title, const QString &message)
{
    QMessageBox box(QMessageBox::Warning, title, message, QMessageBox::NoButton, this);
    QPushButton *saveBtn = box.addButton(QStringLiteral("Guardar proyecto"), QMessageBox::AcceptRole);
    QPushButton *discardBtn = box.addButton(QStringLiteral("No guardar"), QMessageBox::DestructiveRole);
    QPushButton *cancelBtn = box.addButton(QStringLiteral("Cancelar"), QMessageBox::RejectRole);
    box.setDefaultButton(saveBtn);
    box.setEscapeButton(cancelBtn);
    box.exec();
    if (box.clickedButton() == saveBtn)
        return saveProjectInteractive();
    if (box.clickedButton() == discardBtn) {
        removeRecoveryFile();
        return true;
    }
    return false;
}

bool MainWindow::confirmDiscardCurrent(const QString &actionText)
{
    if (!m_projectDirty)
        return true;
    return promptUnsavedChanges(
        QStringLiteral("Proyecto sin guardar"),
        QStringLiteral("Hay cambios sin guardar en el proyecto actual.\n¿Quieres guardarlos antes de %1?")
            .arg(actionText));
}

void MainWindow::onNewProject()
{
    if (isBusy())
        return;
    if (!confirmDiscardCurrent(QStringLiteral("empezar un proyecto nuevo")))
        return;
    replaceTracks(QList<Track>(), -1, QString(), false);
    removeRecoveryFile();
    showStatus(QStringLiteral("Proyecto nuevo. Añade archivos de audio para empezar."));
}

void MainWindow::onOpenProject()
{
    if (isBusy())
        return;
    if (!confirmDiscardCurrent(QStringLiteral("abrir otro proyecto")))
        return;
    const QString startDir = m_projectPath.isEmpty()
                                 ? QStandardPaths::writableLocation(QStandardPaths::DocumentsLocation)
                                 : QFileInfo(m_projectPath).absolutePath();
    const QString path = QFileDialog::getOpenFileName(this, QStringLiteral("Abrir proyecto"), startDir,
                                                      ProjectFile::fileFilter());
    if (path.isEmpty())
        return;
    QString err;
    if (!loadProjectFile(path, &err)) {
        QMessageBox::warning(this, QStringLiteral("Abrir proyecto"),
                             QStringLiteral("No se pudo abrir el proyecto:\n%1").arg(err));
    }
}

void MainWindow::onSaveProject()
{
    if (!isBusy())
        saveProjectInteractive();
}

void MainWindow::onSaveProjectAs()
{
    if (!isBusy())
        saveProjectAsInteractive();
}

void MainWindow::checkRecovery()
{
    const QString rec = AppPaths::recoveryFile();
    if (!QFileInfo::exists(rec) || QFileInfo(rec).size() == 0)
        return;
    QList<Track> tracks;
    int selectedRow = -1;
    QStringList missing;
    QString err;
    if (!ProjectFile::load(rec, &tracks, &selectedRow, &missing, &err) || tracks.isEmpty()) {
        removeRecoveryFile();
        if (!err.isEmpty())
            showStatus(QStringLiteral("La copia de recuperación estaba dañada y se descartó."), 12000);
        return;
    }
    QMessageBox box(QMessageBox::Question, QStringLiteral("Recuperar sesión"),
                    QStringLiteral("Se encontró una sesión sin guardar con %1 pista(s) (copia de recuperación automática).\n"
                                   "¿Quieres restaurarla y continuar donde lo dejaste?").arg(tracks.size()),
                    QMessageBox::NoButton, this);
    QPushButton *restoreBtn = box.addButton(QStringLiteral("Restaurar"), QMessageBox::AcceptRole);
    box.addButton(QStringLiteral("Descartar"), QMessageBox::DestructiveRole);
    box.exec();
    if (box.clickedButton() == restoreBtn) {
        replaceTracks(tracks, selectedRow, QString(), true);
        // La copia sigue en disco hasta guardar el proyecto o descartar al salir.
        m_recoveryDirty = true;
        updateWindowTitle();
        showStatus(QStringLiteral("Sesión recuperada. Guarda el proyecto para conservarla."), 15000);
    } else {
        removeRecoveryFile();
    }
}
