#pragma once

#include <QDialog>

#include <functional>

class QLabel;
class QProgressBar;
class QPushButton;

// Dialogo de progreso propio para tareas en segundo plano (exportar/convertir).
// No procesa eventos en sus setters (QProgressDialog podia ejecutar la
// finalizacion de forma reentrante al llegar al maximo). Cerrar con Esc o con
// la X equivale a pulsar Cancelar.
class TaskProgressDialog : public QDialog {
    Q_OBJECT
public:
    TaskProgressDialog(const QString &title, int total, QWidget *parent = nullptr);

    void setProgress(int done, int total, const QString &name);
    void reject() override;

    std::function<void()> onCancel;

protected:
    void closeEvent(QCloseEvent *event) override;

private:
    QLabel *m_label = nullptr;
    QProgressBar *m_bar = nullptr;
    QPushButton *m_cancel = nullptr;
};
