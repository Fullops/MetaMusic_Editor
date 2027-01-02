#pragma once

#include <QDialog>

class QCheckBox;

// Confirmacion al quitar elementos de una lista (pistas, correcciones o
// nombres; nunca borra archivos). Incluye la casilla para no volver a preguntar
// (se puede reactivar en Ajustes > General).
class RemoveConfirmDialog : public QDialog {
    Q_OBJECT
public:
    enum class Kind { Tracks, Corrections, Names };

    // anyModified solo se aplica a las pistas.
    RemoveConfirmDialog(int count, bool anyModified, QWidget *parent = nullptr,
                        Kind kind = Kind::Tracks);

    bool dontAskAgain() const;

private:
    QCheckBox *m_dontAsk = nullptr;
};
