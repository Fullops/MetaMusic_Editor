#pragma once

#include <QList>
#include <QString>

#include "app/Settings.h"
#include "core/Track.h"

// Lo que los controladores de proyectos y exportacion necesitan de la ventana
// principal. La ventana es la duenia de las pistas y de los ajustes.
class ControllerHost {
public:
    virtual QList<Track> &hostTracks() = 0;
    virtual Settings &settings() = 0;
    virtual void saveSettings() = 0;

    virtual int currentRow() const = 0;
    virtual QList<int> selectedRows() const = 0;
    virtual bool isBusy() const = 0;
    virtual QString defaultOutputFolder() const = 0;

    // Sustituye la lista entera y el estado del proyecto.
    virtual void replaceTracks(QList<Track> tracks, int selectedRow, const QString &projectPath, bool dirty) = 0;
    virtual void markProjectDirty() = 0;

    virtual void refreshRowState(int row) = 0;
    virtual void refreshEditor() = 0;
    virtual void updateActions() = 0;
    virtual void updateWindowTitle() = 0;
    virtual void showStatus(const QString &text, int timeout = 8000) = 0;

protected:
    ~ControllerHost() = default;
};
