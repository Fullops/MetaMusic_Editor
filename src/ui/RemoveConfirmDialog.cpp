#include "ui/RemoveConfirmDialog.h"

#include <QCheckBox>
#include <QDialogButtonBox>
#include <QLabel>
#include <QPushButton>
#include <QVBoxLayout>

#include "ui/UiTheme.h"
#include "app/I18n.h"

RemoveConfirmDialog::RemoveConfirmDialog(int count, bool anyModified, QWidget *parent, Kind kind)
    : QDialog(parent)
{
    setObjectName(QStringLiteral("removeConfirmDialog"));
    setWindowTitle(I18n::t("Quitar de la lista"));
    setModal(true);
    setMinimumWidth(440);

    auto *layout = new QVBoxLayout(this);
    QString question;
    QString explanation;
    switch (kind) {
    case Kind::Tracks:
        question = count == 1 ? I18n::t("¿Quitar 1 pista de la lista?")
                              : I18n::t("¿Quitar %1 pistas de la lista?").arg(count);
        explanation = I18n::t("Las pistas se quitan solo de la lista; los archivos del disco no se eliminan ni se modifican.");
        break;
    case Kind::Corrections:
        question = count == 1 ? I18n::t("¿Quitar 1 corrección?")
                              : I18n::t("¿Quitar %1 correcciones?").arg(count);
        explanation = I18n::t("El cambio queda guardado al pulsar Guardar en Ajustes.");
        break;
    case Kind::Names:
        question = count == 1 ? I18n::t("¿Quitar 1 nombre?")
                              : I18n::t("¿Quitar %1 nombres?").arg(count);
        explanation = I18n::t("El cambio queda guardado al pulsar Guardar en Ajustes.");
        break;
    }
    auto *title = new QLabel(question, this);
    QFont titleFont = title->font();
    titleFont.setBold(true);
    title->setFont(titleFont);
    title->setWordWrap(true);
    layout->addWidget(title);

    auto *detail = new QLabel(explanation, this);
    detail->setWordWrap(true);
    layout->addWidget(detail);

    if (anyModified) {
        auto *warn = new QLabel(
            I18n::t("Hay cambios sin guardar en las pistas seleccionadas: se perderán."), this);
        warn->setWordWrap(true);
        warn->setStyleSheet(QStringLiteral("color: #b45309;"));
        layout->addWidget(warn);
    }

    m_dontAsk = new QCheckBox(I18n::t("No volver a preguntar la próxima vez"), this);
    m_dontAsk->setObjectName(QStringLiteral("dontAskAgainCheck"));
    m_dontAsk->setToolTip(I18n::t("Podrás volver a activar la pregunta en Ajustes → General."));
    layout->addWidget(m_dontAsk);

    auto *buttons = new QDialogButtonBox(this);
    QPushButton *remove = buttons->addButton(I18n::t("Quitar"), QDialogButtonBox::AcceptRole);
    QPushButton *cancel = buttons->addButton(I18n::t("Cancelar"), QDialogButtonBox::RejectRole);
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
