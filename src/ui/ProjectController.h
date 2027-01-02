#pragma once

#include <QObject>
#include <QString>

class ControllerHost;
class QMenu;
class QTimer;
class QWidget;

// Proyectos: estado (ruta y cambios pendientes), guardar y abrir, lista de
// recientes y copia de recuperacion automatica.
class ProjectController : public QObject {
public:
    ProjectController(ControllerHost &host, QWidget *window);

    QString path() const { return m_path; }
    bool isDirty() const { return m_dirty; }
    void markDirty();
    void setState(const QString &path, bool dirty); // al sustituir la lista

    bool save(const QString &path, QString *error);
    bool load(const QString &path, QString *error);

    void newProject();
    void open();
    void saveFromMenu();
    void saveAsFromMenu();
    bool promptUnsavedChanges(const QString &title, const QString &actionText);

    void setRecentMenu(QMenu *menu);
    void updateRecentMenu();

    void updateAutoSaveTimer();
    bool saveRecoveryNow();
    void removeRecoveryFile();
    void checkRecovery();

private:
    bool saveInteractive();
    bool saveAsInteractive();
    bool confirmDiscard(const QString &actionText);
    void addRecentProject(const QString &path);

    ControllerHost &m_host;
    QWidget *m_window = nullptr;
    QMenu *m_recentMenu = nullptr;
    QTimer *m_autoSaveTimer = nullptr;
    QString m_path;
    bool m_dirty = false;
    bool m_recoveryDirty = false;
};
