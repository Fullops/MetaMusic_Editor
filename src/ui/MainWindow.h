#pragma once

#include <QHash>
#include <QList>
#include <QMainWindow>
#include <QPair>
#include <QPoint>
#include <QSet>

#include "app/Settings.h"
#include "core/Exporter.h"
#include "core/Track.h"
#include "musicbrainz/MusicBrainzClient.h"
#include "musicbrainz/MusicBrainzService.h"
#include "translit/Romanizer.h"

class QAction;
class QCheckBox;
class QCloseEvent;
class QDragEnterEvent;
class QDropEvent;
class QLabel;
class QTableView;
class QThread;
class TrackEditorWidget;
class TrackTableModel;
class ExportWorker;

class MainWindow : public QMainWindow {
    Q_OBJECT
public:
    explicit MainWindow(QWidget *parent = nullptr);
    ~MainWindow() override;

    // Anade archivos y/o carpetas (arrastrar y soltar, dialogo o argumentos).
    void appendPaths(const QStringList &paths);

protected:
    void dragEnterEvent(QDragEnterEvent *event) override;
    void dropEvent(QDropEvent *event) override;
    void closeEvent(QCloseEvent *event) override;
    bool eventFilter(QObject *watched, QEvent *event) override;

private slots:
    void onAddFiles();
    void onAddFolder();
    void onClearList();
    void removeSelectedFromList();
    void onTableContextMenu(const QPoint &pos);
    void selectRelativeTrack(int delta);
    void onDetectClicked();
    void onMusicBrainz();
    void onUndoMusicBrainz();
    void onConvertClicked();
    void onUndoConversion();
    void onSaveAsNew();
    void onSettings();
    void onSelectionChanged();
    void onFieldEdited(Field field, const QString &value);
    void onNumberEdited(Field field, int value);
    void onFieldConvertRequested(Field field);
    void onFieldRevertRequested(Field field);
    void onCoverChanged(const QByteArray &data, const QString &mime);
    void onCoverCleared();
    void onOmitReviewToggled(bool checked);

private:
    void buildUi();
    void buildActions();
    void restoreUiState();
    void saveUiState();
    void saveSettings();
    bool initRomanizer(QString *error = nullptr);
    void configureMusicBrainz();
    bool applyMbCandidate(const MbGroup &group, const MbCandidate &candidate);
    QString fileFilter() const;
    QString defaultOutputFolder() const;

    int currentRow() const;
    QList<int> selectedRows() const;
    void selectRow(int row);
    void refreshEditor();
    void refreshRow(int row);
    void updateActions();
    void showStatus(const QString &text, int timeout = 8000);

    QList<Field> convertibleFields() const;
    QList<Field> enabledFields() const;
    bool hasJapaneseInEnabled(const TrackFields &f) const;

    // Convierte, dentro de `fields`, los campos candidatos que contengan japones.
    // Devuelve las etiquetas de los campos cambiados; rellena notas y avisos.
    QStringList convertFields(TrackFields &fields, const QList<Field> &candidates,
                              QStringList *notes, QStringList *warnings);

    ExportNaming namingFromSettings() const;
    void rememberNaming(const ExportNaming &naming);
    bool buildDestinationItems(const QList<int> &rows, const QList<TrackFields> &fieldSets,
                               const QList<QStringList> &notes, const QList<QStringList> &warnings,
                               const ExportNaming &naming, QList<ExportItem> *items) const;
    void startExport(const QList<ExportItem> &items, bool autoMode);
    void onExportFinished(const ExportReport &report, bool autoMode);
    static bool samePath(const QString &a, const QString &b);

    QList<Track> m_tracks;
    TrackTableModel *m_model = nullptr;
    QTableView *m_table = nullptr;
    TrackEditorWidget *m_editor = nullptr;
    QLabel *m_summaryLabel = nullptr;
    QCheckBox *m_omitReview = nullptr;
    QAction *m_actAddFiles = nullptr;
    QAction *m_actAddFolder = nullptr;
    QAction *m_actClear = nullptr;
    QAction *m_actDetect = nullptr;
    QAction *m_actMusicBrainz = nullptr;
    QAction *m_actUndoMb = nullptr;
    QAction *m_actConvert = nullptr;
    QAction *m_actUndo = nullptr;
    QAction *m_actSave = nullptr;
    QAction *m_actSettings = nullptr;
    QAction *m_actRemove = nullptr;
    QAction *m_actNextTrack = nullptr;
    QAction *m_actPrevTrack = nullptr;

    Settings m_settings;
    RomanizerOptions m_romanOptions;
    Romanizer m_romanizer;
    bool m_romanizerReady = false;

    MusicBrainzClient *m_mbClient = nullptr;
    MusicBrainzService *m_mbService = nullptr;
    MbOptions m_mbOptions;
    QHash<QString, QPair<QByteArray, QString>> m_coverCache; // releaseId -> (datos, mime)
    QSet<QString> m_coverFailed;

    QThread *m_exportThread = nullptr;
    ExportWorker *m_worker = nullptr;
};
