#pragma once

#include <QDialog>
#include <QList>

#include <functional>

#include "musicbrainz/MusicBrainzService.h"

class QComboBox;
class QLabel;
class QLineEdit;
class QPlainTextEdit;
class QPushButton;
class QTableWidget;
class QTabWidget;

// Dialogo para los grupos en los que la busqueda automatica no es concluyente
// o no encuentra nada: muestra los candidatos y permite la busqueda manual.
class MusicBrainzDialog : public QDialog {
    Q_OBJECT
public:
    // Devuelve true si el candidato se aplico correctamente a las pistas.
    using ApplyFn = std::function<bool(const MbGroup &, const MbCandidate &)>;

    MusicBrainzDialog(const QList<MbGroupResult> &pending, MusicBrainzClient *client,
                      MusicBrainzService *service, const MbOptions &options, ApplyFn applyFn,
                      QWidget *parent = nullptr);

    void reject() override;

private slots:
    void onGroupChanged(int index);
    void onAutoSelectionChanged();
    void onAutoApply();
    void onManualSearch();
    void onManualSelectionChanged();
    void onManualApply();
    void onSkipGroup();

private:
    void rebuildGroupCombo();
    void loadCurrentGroup();
    void fillAutoTable();
    void updateAutoPreview();
    void fillManualTable();
    void updateManualKindUi();
    void updateManualRow(int row);
    void updateManualPreview();
    void finishGroupAndAdvance();
    MbGroupResult &currentGroup();

    QList<MbGroupResult> m_groups;
    int m_current = 0;
    QList<MbCandidate> m_manualCandidates;
    bool m_busy = false;

    MusicBrainzClient *m_client = nullptr;
    MusicBrainzService *m_service = nullptr;
    MbOptions m_options;
    ApplyFn m_applyFn;

    QComboBox *m_groupCombo = nullptr;
    QLabel *m_groupInfo = nullptr;
    QTabWidget *m_tabs = nullptr;

    QLabel *m_autoInfo = nullptr;
    QTableWidget *m_autoTable = nullptr;
    QPlainTextEdit *m_autoPreview = nullptr;
    QPushButton *m_autoApply = nullptr;

    QComboBox *m_manualKind = nullptr;
    QLineEdit *m_manualArtist = nullptr;
    QLineEdit *m_manualAlbum = nullptr;
    QLineEdit *m_manualTitle = nullptr;
    QLineEdit *m_manualBarcode = nullptr;
    QLabel *m_manualHint = nullptr;
    QPushButton *m_manualSearch = nullptr;
    QLabel *m_manualInfo = nullptr;
    QTableWidget *m_manualTable = nullptr;
    QPlainTextEdit *m_manualPreview = nullptr;
    QPushButton *m_manualApply = nullptr;

    QPushButton *m_skipBtn = nullptr;
    QPushButton *m_closeBtn = nullptr;
};
