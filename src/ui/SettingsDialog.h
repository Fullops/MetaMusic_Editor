#pragma once

#include <QDialog>
#include <QList>
#include <QPair>
#include <QString>

#include "app/Settings.h"

class QCheckBox;
class LetterIndex;
class QComboBox;
class QGroupBox;
class QHBoxLayout;
class QLabel;
class QLineEdit;
class QListWidget;
class QPushButton;
class QTableWidget;

class SettingsDialog : public QDialog {
    Q_OBJECT
public:
    SettingsDialog(const Settings &current, QWidget *parent = nullptr);

    // Ajustes resultantes tal y como estan en el dialogo ahora mismo.
    Settings settings() const;

    // Utilidades usadas por los botones de la pestana Copias y por las pruebas.
    // No muestran dialogos de archivo ni piden confirmacion.
    bool exportSettingsFile(const QString &path, QString *error = nullptr) const;
    bool importSettingsFile(const QString &path, QString *error = nullptr);
    bool exportCorrectionsFile(const QString &path, QString *error = nullptr) const;
    bool importCorrectionsFile(const QString &path, bool replace, QString *error = nullptr);

    bool exportNamesFile(const QString &path, QString *error = nullptr) const;
    bool importNamesFile(const QString &path, bool replace, QString *error = nullptr);

    QList<QPair<QString, QString>> corrections() const;
    void setCorrections(const QList<QPair<QString, QString>> &list);

private slots:
    void browseDictionary();
    void resetDictionary();
    void addCorrection();
    void removeCorrections();
    void removeNames();
    // Pregunta antes de quitar, segun la casilla de Ajustes > General.
    bool confirmRemoval(int count, bool names);
    void accept() override;

    void adjustFontScale(int delta);
    void adjustIconScale(int delta);
    void updateAppearanceLabels();
    void browseFfmpeg();
    void resetFfmpeg();
    void updateFfmpegStatus();
    void updateEngineUi();
    void setEngines(const QList<EngineSetting> &engines);
    QList<EngineSetting> engines() const;
    void moveEngine(int step);
    void testEngine();

    void onExportSettings();
    void onImportSettings();
    void onExportCorrections();
    void onImportCorrections();
    void onExportNames();
    void onImportNames();

private:
    Settings collectSettings() const;
    void applySettingsToUi(const Settings &s);
    void updateDictionaryStatus();
    // Marca en rojo los repetidos y devuelve la fila del primero (o -1).
    int markDuplicateCorrections();
    int markDuplicateNames();
    void warnIfDuplicateCorrection(int row);
    void warnIfDuplicateName(int row);
    QList<QPair<QString, QString>> correctionsFromTable() const;
    QWidget *buildGeneralTab();
    QWidget *buildAppearanceTab();
    QWidget *buildConversionTab();
    QWidget *buildBackupTab();
    QWidget *buildEngineTab();
    QWidget *buildNamesTab();
    void setPreferredNames(const QStringList &names);
    // Buscador y orden A-Z/Z-A que van encima de una lista.
    QHBoxLayout *buildSearchRow(const QString &prefix, const QString &placeholder, QLineEdit **search,
                                QComboBox **order);
    void sortCorrections();
    void filterCorrections();
    void sortNames();
    void filterNames();

    Settings m_settings;
    int m_fontScale = 100;
    int m_iconScale = 100;

    // General
    QComboBox *m_language = nullptr;
    QCheckBox *m_confirmRemove = nullptr;
    QCheckBox *m_autoSave = nullptr;

    // Apariencia
    QLabel *m_fontValue = nullptr;
    QLabel *m_iconValue = nullptr;

    // Conversion
    QLineEdit *m_ffmpegEdit = nullptr;
    QLabel *m_ffmpegStatus = nullptr;

    // Copias
    QLabel *m_backupStatus = nullptr;

    // Nombres preferidos
    QListWidget *m_names = nullptr;
    QLineEdit *m_namesSearch = nullptr;
    QComboBox *m_namesOrder = nullptr;
    QLineEdit *m_corrSearch = nullptr;
    QComboBox *m_corrOrder = nullptr;
    LetterIndex *m_corrIndex = nullptr;
    LetterIndex *m_namesIndex = nullptr;

    // Motor de romanizacion
    QListWidget *m_engines = nullptr;
    QPushButton *m_engineUp = nullptr;
    QPushButton *m_engineDown = nullptr;
    QGroupBox *m_webGroup = nullptr;
    QGroupBox *m_cloudGroup = nullptr;
    QLineEdit *m_webUrl = nullptr;
    QLineEdit *m_userAgent = nullptr;
    QLineEdit *m_cloudProject = nullptr;
    QPushButton *m_engineTest = nullptr;
    QLabel *m_engineStatus = nullptr;

    // Romanizacion / diccionario / correcciones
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
    QCheckBox *m_listCovers = nullptr;
    QCheckBox *m_mbWriteIds = nullptr;
};
