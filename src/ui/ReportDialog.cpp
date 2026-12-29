#include "ui/ReportDialog.h"

#include <QApplication>
#include <QClipboard>
#include <QDialogButtonBox>
#include <QFileInfo>
#include <QLabel>
#include <QPlainTextEdit>
#include <QPushButton>
#include <QVBoxLayout>

ReportDialog::ReportDialog(const QString &title, const QString &summary, const QString &details,
                           QWidget *parent)
    : QDialog(parent)
{
    setWindowTitle(title);
    resize(760, 520);
    auto *layout = new QVBoxLayout(this);

    auto *summaryLabel = new QLabel(summary);
    summaryLabel->setWordWrap(true);
    summaryLabel->setStyleSheet(QStringLiteral("font-weight: bold;"));
    layout->addWidget(summaryLabel);

    auto *text = new QPlainTextEdit;
    text->setReadOnly(true);
    text->setPlainText(details);
    text->setLineWrapMode(QPlainTextEdit::NoWrap);
    layout->addWidget(text, 1);

    auto *buttons = new QDialogButtonBox(QDialogButtonBox::Close);
    auto *copyBtn = buttons->addButton(QStringLiteral("Copiar informe"), QDialogButtonBox::ActionRole);
    buttons->button(QDialogButtonBox::Close)->setText(QStringLiteral("Cerrar"));
    layout->addWidget(buttons);

    connect(copyBtn, &QPushButton::clicked, this, [summary, details]() {
        QApplication::clipboard()->setText(summary + QLatin1Char('\n') + QLatin1Char('\n') + details);
    });
    connect(buttons, &QDialogButtonBox::rejected, this, &QDialog::accept);
}

QString ReportDialog::buildReport(const ExportReport &report, bool autoMode, int requested)
{
    int ok = 0, skipped = 0, failed = 0;
    for (const ExportOutcome &o : report.outcomes) {
        switch (o.status) {
        case ExportOutcome::Status::Ok: ++ok; break;
        case ExportOutcome::Status::Skipped: ++skipped; break;
        case ExportOutcome::Status::Failed: ++failed; break;
        }
    }

    QString out;
    out += QStringLiteral("Archivos creados: %1   Omitidos: %2   Con error: %3\n").arg(ok).arg(skipped).arg(failed);
    if (report.cancelled)
        out += QStringLiteral("Cancelado: quedaron %1 pista(s) sin procesar.\n").arg(report.pending);
    if (!autoMode)
        out += QStringLiteral("Los archivos originales no se han modificado.\n");
    else
        out += QStringLiteral("Conversión y guardado directo (sin revisión). Los originales no se han modificado.\n");
    Q_UNUSED(requested);
    out += QLatin1Char('\n');

    for (const ExportOutcome &o : report.outcomes) {
        const QString srcName = QFileInfo(o.sourcePath).fileName();
        if (o.status == ExportOutcome::Status::Ok) {
            out += QStringLiteral("[OK] %1\n").arg(srcName);
            out += QStringLiteral("     → %1\n").arg(o.destPath);
            if (!o.changedFields.isEmpty())
                out += QStringLiteral("     Campos escritos: %1\n").arg(o.changedFields.join(QStringLiteral(", ")));
            for (const QString &n : o.notes)
                out += QStringLiteral("     %1\n").arg(n);
            for (const QString &w : o.warnings)
                out += QStringLiteral("     Aviso: sin lectura fiable para %1 (se dejó tal cual).\n").arg(w);
        } else if (o.status == ExportOutcome::Status::Skipped) {
            out += QStringLiteral("[OMITIDO] %1: %2\n").arg(srcName, o.message);
        } else {
            out += QStringLiteral("[ERROR] %1: %2\n").arg(srcName, o.message);
        }
    }
    return out;
}
