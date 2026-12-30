#pragma once

#include <QHash>
#include <QList>
#include <QMainWindow>
#include <QPair>
#include <QPoint>
#include <QSet>
#include <QVector>

#include "app/Settings.h"
#include "core/Converter.h"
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
class QMenu;
class QTableView;
class QThread;
class QTimer;
class TrackEditorWidget;
class TrackTableModel;
class ExportWorker;
class ImportWorker;
struct ImportResult;
struct ImportCandidate;

class MainWindow : public QMainWindow {
    Q_OBJECT
public:
    explicit MainWindow(QWidget *parent = nullptr);
    ~MainWindow() override;

    // Anade archivos y/o carpetas (arrastrar y soltar, dialogo o argumentos).
    void appendPaths(const QStringList &paths);

    // --- Proyectos (tambien usados por las pruebas) ---------------------
    // Guarda el proyecto en `path` y lo marca como actual (sin pedir nada).
    bool saveProjectFile(const QString &path, QString *error = nullptr);
    // Carga un proyecto sustituyendo la lista actual (sin pedir confirmacion).
    bool loadProjectFile(const QString &path, QString *error = nullptr);
    // Copia de recuperacion automatica (la escribe el temporizador o main).
    bool saveRecoveryNow();
    // Al arrancar: si hay copia de recuperacion, ofrece restaurarla.
    void checkRecovery();
    QString projectPath() const { return m_projectPath; }
    bool isProjectDirty() const { return m_projectDirty; }
    // Acceso de solo lectura para pruebas y diagnostico.
    const QList<Track> &tracks() const { return m_tracks; }

protected:
    void dragEnterEvent(QDragEnterEvent *event) override;
    void dropEvent(QDropEvent *event) override;
    void closeEvent(QCloseEvent *event) override;
    bool eventFilter(QObject *watched, QEvent *event) override;

private slots:
    void onAddFiles();
    void onAddFolder();
    void onClearList();
    void onNewProject();
    void onOpenProject();
    void onSaveProject();
    void onSaveProjectAs();
    void removeSelectedFromList();
    void onTableContextMenu(const QPoint &pos);
    void selectRelativeTrack(int delta);
    void onDetectClicked();
    void onMusicBrainz();
    void onUndoMusicBrainz();
    void onConvertClicked();
    void onConvertFormat();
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
    void onAppearanceChanged();
    void onCoverTimerTimeout();
    void increaseFontScale();
    void decreaseFontScale();
    void resetFontScale();
    void increaseIconScale();
    void decreaseIconScale();
    void resetIconScale();

private:
    struct Counts {
        int withJp = 0;
        int eligible = 0;
        int modified = 0;
        int converted = 0;
        int mbUndo = 0;
    };
    enum RowFlag : quint8 {
        FlagWithJp = 0x01,
        FlagEligible = 0x02,
        FlagModified = 0x04,
        FlagConverted = 0x08,
        FlagMbUndo = 0x10
    };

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
    bool isBusy() const;
    void applyScaleChange();
    void startConversion(const QString &ffmpeg, const ConvertOptions &options,
                         const QList<ConvertItem> &items);
    void onConversionFinished(const ConvertReport &report);

    int currentRow() const;
    QList<int> selectedRows() const;
    void selectRow(int row);
    void refreshEditor();
    void refreshEditorCover();
    void refreshRow(int row);
    void refreshRowState(int row);
    void updateActions();
    void showStatus(const QString &text, int timeout = 8000);

    // Cache de estado derivado y contadores agregados.
    quint8 enabledConvertMask() const;
    quint8 trackFlags(const Track &t) const;
    void applyFlagDelta(quint8 flags, int delta);
    void rebuildCounts();

    // Proyecto / recuperacion / importacion.
    void markProjectDirty();
    void updateWindowTitle();
    void updateRecentMenu();
    void addRecentProject(const QString &path);
    bool saveProjectInteractive();
    bool saveProjectAsInteractive();
    bool promptUnsavedChanges(const QString &title, const QString &message);
    bool confirmDiscardCurrent(const QString &actionText);
    void replaceTracks(QList<Track> tracks, int selectedRow, const QString &projectPath, bool dirty);
    void updateAutoSaveTimer();
    void removeRecoveryFile();
    void startImport(const QList<ImportCandidate> &candidates);
    void finishImport(const ImportResult &result);

    QList<Field> convertibleFields() const;
    QList<Field> enabledFields() const;
    bool hasJapaneseInEnabled(const TrackFields &f) const;

    // Convierte, dentro de `fields`, los campos candidatos que contengan japones.
    // Devuelve las etiquetas de los campos cambiados; rellena notas y avisos.
    QStringList convertFields(TrackFields &fields, const QList<Field> &candidates,
                              QStringList *notes, QStringList *warnings);

    ExportNaming namingFromSettings() const;
    void rememberNaming(const ExportNaming &naming);
    // Rutas de los archivos cargados: nunca pueden usarse como destino.
    QSet<QString> loadedOriginals() const;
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
    QAction *m_actNewProject = nullptr;
    QAction *m_actOpenProject = nullptr;
    QAction *m_actSaveProject = nullptr;
    QAction *m_actSaveProjectAs = nullptr;
    QMenu *m_recentMenu = nullptr;
    QAction *m_actAddFiles = nullptr;
    QAction *m_actAddFolder = nullptr;
    QAction *m_actClear = nullptr;
    QAction *m_actDetect = nullptr;
    QAction *m_actMusicBrainz = nullptr;
    QAction *m_actUndoMb = nullptr;
    QAction *m_actConvert = nullptr;
    QAction *m_actConvertFormat = nullptr;
    QAction *m_actUndo = nullptr;
    QAction *m_actSave = nullptr;
    QAction *m_actSettings = nullptr;
    QAction *m_actRemove = nullptr;
    QAction *m_actNextTrack = nullptr;
    QAction *m_actPrevTrack = nullptr;
    QAction *m_actFontIncrease = nullptr;
    QAction *m_actFontDecrease = nullptr;
    QAction *m_actFontReset = nullptr;
    QAction *m_actIconIncrease = nullptr;
    QAction *m_actIconDecrease = nullptr;
    QAction *m_actIconReset = nullptr;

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
    QThread *m_convThread = nullptr;
    ConversionWorker *m_convWorker = nullptr;
    QThread *m_importThread = nullptr;
    ImportWorker *m_importWorker = nullptr;

    QTimer *m_coverTimer = nullptr;
    int m_pendingCoverRow = -1;
    int m_lastEditorRow = -2;

    QVector<quint8> m_rowFlags;
    Counts m_counts;

    QString m_projectPath;
    bool m_projectDirty = false;
    bool m_recoveryDirty = false;
    QTimer *m_autoSaveTimer = nullptr;
};
