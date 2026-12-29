#pragma once

#include <QDialog>
#include <QString>

#include "core/Exporter.h"

// Muestra el informe de una exportacion (archivos creados, omitidos, errores).
class ReportDialog : public QDialog {
    Q_OBJECT
public:
    ReportDialog(const QString &title, const QString &summary, const QString &details,
                 QWidget *parent = nullptr);

    static QString buildReport(const ExportReport &report, bool autoMode, int requested);
};
