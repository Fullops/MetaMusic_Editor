#pragma once

#include <QDialog>

#include "app/Settings.h"

class QCheckBox;
class QComboBox;
class QLabel;
class QLineEdit;
class QTableWidget;

class SettingsDialog : public QDialog {
    Q_OBJECT
public:
    SettingsDialog(const Settings &current, QWidget *parent = nullptr);

    // Ajustes resultantes (validos solo si exec() == QDialog::Accepted).
    Settings settings() const { return m_settings; }

private slots:
    void browseDictionary();
    void resetDictionary();
    void addCorrection();
    void removeCorrections();
    void accept() override;

private:
    void updateDictionaryStatus();
    QList<QPair<QString, QString>> correctionsFromTable() const;

    Settings m_settings;
    QComboBox *m_style = nullptr;
    QComboBox *m_cap = nullptr;
    QCheckBox *m_fieldChecks[6] = {};
    Field m_fieldIds[6] = {};
    QLineEdit *m_dictEdit = nullptr;
    QLabel *m_dictStatus = nullptr;
    QTableWidget *m_table = nullptr;

    // MusicBrainz
    QLineEdit *m_mbContact = nullptr;
    QCheckBox *m_mbAutoApply = nullptr;
    QCheckBox *m_mbDownloadCover = nullptr;
    QCheckBox *m_mbWriteIds = nullptr;
};
