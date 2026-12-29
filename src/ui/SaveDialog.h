#pragma once

#include <QDialog>
#include <QList>

#include "core/Exporter.h"

class QComboBox;
class QLabel;
class QLineEdit;
class QPlainTextEdit;
class QPushButton;
class QRadioButton;

// Destino, estructura de carpetas y nombre de los archivos nuevos. Nunca se
// sobrescribe el original. Recuerda las opciones elegidas (via Settings).
class SaveDialog : public QDialog {
    Q_OBJECT
public:
    // `tracks` se usa para la vista previa de las rutas resultantes.
    SaveDialog(const ExportNaming &initial, const QList<ExportPreviewEntry> &tracks,
               const QString &lastFileDir, QWidget *parent = nullptr);
    ExportNaming naming() const;

private slots:
    void browse();
    void accept() override;

private:
    ExportNaming currentNaming() const;
    void updateState();
    void refreshPreview();

    QList<ExportPreviewEntry> m_tracks;
    QRadioButton *m_folderRadio = nullptr;
    QRadioButton *m_nextRadio = nullptr;
    QLineEdit *m_folderEdit = nullptr;
    QPushButton *m_browseBtn = nullptr;
    QLabel *m_lastDirLabel = nullptr;
    QComboBox *m_folderCombo = nullptr;
    QLineEdit *m_folderTemplateEdit = nullptr;
    QComboBox *m_nameCombo = nullptr;
    QLineEdit *m_suffixEdit = nullptr;
    QLineEdit *m_nameTemplateEdit = nullptr;
    QComboBox *m_collision = nullptr;
    QPlainTextEdit *m_preview = nullptr;
    ExportNaming m_result;
};
