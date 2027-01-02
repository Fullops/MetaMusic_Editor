#include "ui/ProjectController.h"
#include "ui/UiIcons.h"
#include "ui/UiTheme.h"

#include <QAction>
#include <QDir>
#include <QFile>
#include <QFileDialog>
#include <QFileInfo>
#include <QMenu>
#include <QDialogButtonBox>
#include <QMessageBox>
#include <QPushButton>
#include <QStandardPaths>
#include <QTimer>

#include "app/AppPaths.h"
#include "core/ProjectFile.h"
#include "ui/ControllerHost.h"

namespace {
constexpr int kAutoSaveIntervalMs = 30000; // copia de recuperacion periodica
} // namespace

ProjectController::ProjectController(ControllerHost &host, QWidget *window)
    : QObject(window), m_host(host), m_window(window), m_autoSaveTimer(new QTimer(this))
{
    m_autoSaveTimer->setInterval(kAutoSaveIntervalMs);
    connect(m_autoSaveTimer, &QTimer::timeout, this, [this]() { saveRecoveryNow(); });
}

void ProjectController::setRecentMenu(QMenu *menu)
{
    m_recentMenu = menu;
}

void ProjectController::markDirty()
{
    m_recoveryDirty = true;
    if (!m_dirty) {
        m_dirty = true;
        m_host.updateWindowTitle();
    }
    if (m_autoSaveTimer->isActive() || !m_host.settings().autoSaveRecovery)
        return;
    m_autoSaveTimer->start(kAutoSaveIntervalMs);
}

void ProjectController::setState(const QString &path, bool dirty)
{
    m_path = path;
    m_dirty = dirty;
    m_recoveryDirty = dirty;
}

void ProjectController::removeRecoveryFile()
{
    QFile::remove(AppPaths::recoveryFile());
    m_recoveryDirty = false;
}

void ProjectController::updateAutoSaveTimer()
{
    if (m_host.settings().autoSaveRecovery) {
        if (!m_autoSaveTimer->isActive())
            m_autoSaveTimer->start(kAutoSaveIntervalMs);
    } else {
        m_autoSaveTimer->stop();
    }
}

bool ProjectController::saveRecoveryNow()
{
    if (!m_host.settings().autoSaveRecovery || m_host.hostTracks().isEmpty() || m_host.isBusy())
        return false;
    if (!m_recoveryDirty)
        return true;
    QString err;
    if (!ProjectFile::save(AppPaths::recoveryFile(), m_host.hostTracks(), m_host.currentRow(), &err))
        return false;
    m_recoveryDirty = false;
    return true;
}

void ProjectController::addRecentProject(const QString &path)
{
    const QString clean = QDir::cleanPath(QFileInfo(path).absoluteFilePath());
    m_host.settings().recentProjects.removeAll(clean);
    m_host.settings().recentProjects.prepend(clean);
    while (m_host.settings().recentProjects.size() > 10)
        m_host.settings().recentProjects.removeLast();
    m_host.settings().save();
    updateRecentMenu();
}

void ProjectController::updateRecentMenu()
{
    if (!m_recentMenu)
        return;
    m_recentMenu->clear();
    QStringList valid;
    for (const QString &p : m_host.settings().recentProjects) {
        if (QFileInfo::exists(p))
            valid << p;
    }
    if (valid.size() != m_host.settings().recentProjects.size()) {
        m_host.settings().recentProjects = valid;
        m_host.settings().save();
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
            if (m_host.isBusy() || !confirmDiscard(QStringLiteral("abrir otro proyecto")))
                return;
            QString err;
            if (!load(p, &err)) {
                QMessageBox::warning(m_window, QStringLiteral("Abrir proyecto"),
                                     QStringLiteral("No se pudo abrir el proyecto:\n%1").arg(err));
            }
        });
    }
    m_recentMenu->addSeparator();
    QAction *clear = m_recentMenu->addAction(QStringLiteral("Vaciar lista de recientes"));
    connect(clear, &QAction::triggered, this, [this]() {
        m_host.settings().recentProjects.clear();
        m_host.settings().save();
        updateRecentMenu();
    });
}

bool ProjectController::save(const QString &path, QString *error)
{
    if (m_host.isBusy())
        return false;
    QString err;
    if (!ProjectFile::save(path, m_host.hostTracks(), m_host.currentRow(), &err)) {
        if (error)
            *error = err;
        return false;
    }
    m_path = QDir::cleanPath(QFileInfo(path).absoluteFilePath());
    m_dirty = false;
    removeRecoveryFile();
    m_host.updateWindowTitle();
    addRecentProject(m_path);
    m_host.updateActions();
    return true;
}

bool ProjectController::load(const QString &path, QString *error)
{
    if (m_host.isBusy())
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
    m_host.replaceTracks(tracks, selectedRow, clean, false);
    m_host.saveSettings();
    addRecentProject(clean);
    QString msg = QStringLiteral("Proyecto abierto: %1 pista(s).").arg(m_host.hostTracks().size());
    if (!missing.isEmpty())
        msg += QStringLiteral(" %1 archivo(s) original(es) no se encontraron en disco; sus metadatos se han restaurado igualmente.").arg(missing.size());
    m_host.showStatus(msg, 15000);
    return true;
}

bool ProjectController::saveAsInteractive()
{
    if (m_host.isBusy())
        return false;
    QString startDir = m_path.isEmpty()
                           ? QStandardPaths::writableLocation(QStandardPaths::DocumentsLocation)
                           : QFileInfo(m_path).absolutePath();
    if (startDir.isEmpty())
        startDir = QDir::homePath();
    const QString suggested = m_path.isEmpty()
                                  ? QDir(startDir).filePath(QStringLiteral("Mi proyecto.mmproj"))
                                  : m_path;
    QString path = QFileDialog::getSaveFileName(m_window, QStringLiteral("Guardar proyecto"), suggested,
                                                ProjectFile::fileFilter());
    if (path.isEmpty())
        return false;
    if (QFileInfo(path).suffix().isEmpty())
        path += QStringLiteral(".mmproj");
    QString err;
    if (!save(path, &err)) {
        QMessageBox::warning(m_window, QStringLiteral("Guardar proyecto"),
                             QStringLiteral("No se pudo guardar el proyecto:\n%1").arg(err));
        return false;
    }
    m_host.showStatus(QStringLiteral("Proyecto guardado: %1").arg(QDir::toNativeSeparators(m_path)), 12000);
    return true;
}

bool ProjectController::saveInteractive()
{
    if (!m_path.isEmpty()) {
        QString err;
        if (!save(m_path, &err)) {
            QMessageBox::warning(m_window, QStringLiteral("Guardar proyecto"),
                                 QStringLiteral("No se pudo guardar el proyecto:\n%1").arg(err));
            return false;
        }
        m_host.showStatus(QStringLiteral("Proyecto guardado: %1").arg(QDir::toNativeSeparators(m_path)), 12000);
        return true;
    }
    return saveAsInteractive();
}

bool ProjectController::promptUnsavedChanges(const QString &title, const QString &actionText)
{
    // La pregunta arriba, en grande, y debajo lo que hay en juego.
    QMessageBox box(m_window);
    box.setObjectName(QStringLiteral("unsavedDialog"));
    box.setWindowTitle(title);
    box.setIconPixmap(UiIcons::icon(UiIcons::Glyph::Save, UiTheme::accentColor()).pixmap(40, 40));
    box.setText(QStringLiteral("¿Guardar el proyecto antes de %1?").arg(actionText));
    box.setInformativeText(QStringLiteral("Hay cambios sin guardar en el proyecto. "
                                          "Los archivos de audio originales no se han modificado."));
    QPushButton *saveBtn = box.addButton(QStringLiteral("Guardar proyecto"), QMessageBox::AcceptRole);
    QPushButton *discardBtn = box.addButton(QStringLiteral("No guardar"), QMessageBox::DestructiveRole);
    QPushButton *cancelBtn = box.addButton(QStringLiteral("Cancelar"), QMessageBox::RejectRole);
    UiTheme::markPrimary(saveBtn);
    box.setDefaultButton(saveBtn);
    box.setEscapeButton(cancelBtn);
    if (auto *buttons = box.findChild<QDialogButtonBox *>())
        buttons->setCenterButtons(true);
    box.exec();
    if (box.clickedButton() == saveBtn)
        return saveInteractive();
    if (box.clickedButton() == discardBtn) {
        removeRecoveryFile();
        return true;
    }
    return false;
}

bool ProjectController::confirmDiscard(const QString &actionText)
{
    if (!m_dirty)
        return true;
    return promptUnsavedChanges(QStringLiteral("Proyecto sin guardar"), actionText);
}

void ProjectController::newProject()
{
    if (m_host.isBusy())
        return;
    if (!confirmDiscard(QStringLiteral("empezar un proyecto nuevo")))
        return;
    m_host.replaceTracks(QList<Track>(), -1, QString(), false);
    removeRecoveryFile();
    m_host.showStatus(QStringLiteral("Proyecto nuevo. Añade archivos de audio para empezar."));
}

void ProjectController::open()
{
    if (m_host.isBusy())
        return;
    if (!confirmDiscard(QStringLiteral("abrir otro proyecto")))
        return;
    const QString startDir = m_path.isEmpty()
                                 ? QStandardPaths::writableLocation(QStandardPaths::DocumentsLocation)
                                 : QFileInfo(m_path).absolutePath();
    const QString path = QFileDialog::getOpenFileName(m_window, QStringLiteral("Abrir proyecto"), startDir,
                                                      ProjectFile::fileFilter());
    if (path.isEmpty())
        return;
    QString err;
    if (!load(path, &err)) {
        QMessageBox::warning(m_window, QStringLiteral("Abrir proyecto"),
                             QStringLiteral("No se pudo abrir el proyecto:\n%1").arg(err));
    }
}

void ProjectController::saveFromMenu()
{
    if (!m_host.isBusy())
        saveInteractive();
}

void ProjectController::saveAsFromMenu()
{
    if (!m_host.isBusy())
        saveAsInteractive();
}

void ProjectController::checkRecovery()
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
            m_host.showStatus(QStringLiteral("La copia de recuperación estaba dañada y se descartó."), 12000);
        return;
    }
    QMessageBox box(QMessageBox::Question, QStringLiteral("Recuperar sesión"),
                    QStringLiteral("Se encontró una sesión sin guardar con %1 pista(s) (copia de recuperación automática).\n"
                                   "¿Quieres restaurarla y continuar donde lo dejaste?").arg(tracks.size()),
                    QMessageBox::NoButton, m_window);
    QPushButton *restoreBtn = box.addButton(QStringLiteral("Restaurar"), QMessageBox::AcceptRole);
    box.addButton(QStringLiteral("Descartar"), QMessageBox::DestructiveRole);
    box.exec();
    if (box.clickedButton() == restoreBtn) {
        m_host.replaceTracks(tracks, selectedRow, QString(), true);
        // La copia sigue en disco hasta guardar el proyecto o descartar al salir.
        m_recoveryDirty = true;
        m_host.updateWindowTitle();
        m_host.showStatus(QStringLiteral("Sesión recuperada. Guarda el proyecto para conservarla."), 15000);
    } else {
        removeRecoveryFile();
    }
}
