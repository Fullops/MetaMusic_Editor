#include "ui/TaskProgressDialog.h"

#include <QCloseEvent>
#include <QHBoxLayout>
#include <QLabel>
#include <QProgressBar>
#include <QPushButton>
#include <QVBoxLayout>

TaskProgressDialog::TaskProgressDialog(const QString &title, int total, QWidget *parent)
    : QDialog(parent)
{
    setObjectName(QStringLiteral("taskProgressDialog"));
    setWindowTitle(title);
    setWindowModality(Qt::ApplicationModal);
    setMinimumWidth(480);

    auto *layout = new QVBoxLayout(this);
    m_label = new QLabel(QStringLiteral("Preparando…"), this);
    m_label->setWordWrap(true);
    m_label->setMinimumHeight(36);
    m_bar = new QProgressBar(this);
    m_bar->setRange(0, qMax(1, total));
    m_bar->setValue(0);
    m_bar->setFormat(QStringLiteral("%v de %m"));
    auto *row = new QHBoxLayout;
    row->addStretch(1);
    m_cancel = new QPushButton(QStringLiteral("Cancelar"), this);
    row->addWidget(m_cancel);
    layout->addWidget(m_label);
    layout->addWidget(m_bar);
    layout->addLayout(row);

    connect(m_cancel, &QPushButton::clicked, this, [this]() {
        m_cancel->setEnabled(false);
        m_label->setText(QStringLiteral("Cancelando… se terminará el archivo en curso."));
        if (onCancel)
            onCancel();
    });
}

void TaskProgressDialog::setProgress(int done, int total, const QString &name)
{
    m_bar->setMaximum(qMax(1, total));
    m_bar->setValue(done);
    const int shown = qMin(done + 1, total);
    m_label->setText(QStringLiteral("Procesando: %1\n%2 de %3").arg(name).arg(shown).arg(total));
}

void TaskProgressDialog::reject()
{
    if (m_cancel->isEnabled())
        m_cancel->click();
}

void TaskProgressDialog::closeEvent(QCloseEvent *event)
{
    event->ignore();
    if (m_cancel->isEnabled())
        m_cancel->click();
}
