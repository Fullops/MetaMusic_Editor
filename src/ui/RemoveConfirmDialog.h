#pragma once

#include <QDialog>

class QCheckBox;

// Confirmacion al quitar pistas de la lista (no borra archivos). Incluye la
// casilla para no volver a preguntar (se puede reactivar en Ajustes > General).
class RemoveConfirmDialog : public QDialog {
    Q_OBJECT
public:
    RemoveConfirmDialog(int count, bool anyModified, QWidget *parent = nullptr);

    bool dontAskAgain() const;

private:
    QCheckBox *m_dontAsk = nullptr;
};
