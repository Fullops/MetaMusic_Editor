#include "ui/RemoveConfirmDialog.h"

#include <QCheckBox>
#include <QDialogButtonBox>
#include <QLabel>
#include <QPushButton>
#include <QVBoxLayout>

#include "ui/UiTheme.h"

RemoveConfirmDialog::RemoveConfirmDialog(int count, bool anyModified, QWidget *parent)
    : QDialog(parent)
{
    setObjectName(QStringLiteral("removeConfirmDialog"));
    setWindowTitle(QStringLiteral("Quitar de la lista"));
    setModal(true);
    setMinimumWidth(440);

    auto *layout = new QVBoxLayout(this);
    auto *title = new QLabel(count == 1
                                 ? QStringLiteral("¿Quitar 1 pista de la lista?")
                                 : QStringLiteral("¿Quitar %1 pistas de la lista?").arg(count),
                             this);
    QFont titleFont = title->font();
    titleFont.setBold(true);
    title->setFont(titleFont);
    title->setWordWrap(true);
    layout->addWidget(title);

    auto *detail = new QLabel(
        QStringLiteral("Las pistas se quitan solo de la lista; los archivos del disco no se eliminan ni se modifican."),
        this);
    detail->setWordWrap(true);
    layout->addWidget(detail);

    if (anyModified) {
        auto *warn = new QLabel(
            QStringLiteral("Hay cambios sin guardar en las pistas seleccionadas: se perderán."), this);
        warn->setWordWrap(true);
        warn->setStyleSheet(QStringLiteral("color: #b45309;"));
        layout->addWidget(warn);
    }

    m_dontAsk = new QCheckBox(QStringLiteral("No volver a preguntar la próxima vez"), this);
    m_dontAsk->setObjectName(QStringLiteral("dontAskAgainCheck"));
    m_dontAsk->setToolTip(QStringLiteral("Podrás volver a activar la pregunta en Ajustes → General."));
    layout->addWidget(m_dontAsk);

    auto *buttons = new QDialogButtonBox(this);
    QPushButton *remove = buttons->addButton(QStringLiteral("Quitar"), QDialogButtonBox::AcceptRole);
    QPushButton *cancel = buttons->addButton(QStringLiteral("Cancelar"), QDialogButtonBox::RejectRole);
    remove->setDefault(true);
    UiTheme::markPrimary(remove);
    cancel->setAutoDefault(false);
    layout->addWidget(buttons);

    connect(remove, &QPushButton::clicked, this, &QDialog::accept);
    connect(cancel, &QPushButton::clicked, this, &QDialog::reject);
}

bool RemoveConfirmDialog::dontAskAgain() const
{
    return m_dontAsk && m_dontAsk->isChecked();
}
