#pragma once

#include <QString>
#include <QHash>
#include <QList>
#include <QMainWindow>
#include <QPoint>
#include <QSet>
#include <QVector>

#include "app/Settings.h"
#include "core/Converter.h"
#include "core/Exporter.h"
#include "core/Track.h"
#include "translit/RomanizationChain.h"
#include "ui/ControllerHost.h"
#include "ui/ExportController.h"
#include "ui/ProjectController.h"
#include "ui/MusicBrainzController.h"

class QAction;
class QCheckBox;
class QCloseEvent;
class QDragEnterEvent;
class QDropEvent;
class QLabel;
class QMenu;
class QLineEdit;
class LetterIndex;
class QTableView;
class QThread;
class QTimer;
class AdaptiveLayout;
class QAbstractItemDelegate;
class QButtonGroup;
class TrackListDelegate;
class TrackEditorWidget;
class TrackTableModel;
class ExportWorker;
class ImportWorker;
struct ImportResult;
struct ImportCandidate;

class MainWindow : public QMainWindow, private ControllerHost {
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
    QString projectPath() const;
    bool isProjectDirty() const;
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
    void removeSelectedFromList();
    void onTableContextMenu(const QPoint &pos);
    void selectRelativeTrack(int delta);
    // Indice alfabetico de la lista, segun el criterio de «Ordenar».
    void refreshLetterIndex();
    void filterTracks(); // oculta las pistas que no coinciden con el buscador
    void onDetectClicked();
    void onMusicBrainz();
    void onUndoMusicBrainz();
    void onConvertClicked();
    void onUndoConversion();
    void onNormalizeArtists();
    void onSettings();
    void onSelectionChanged();
    void onFieldEdited(Field field, const QString &value);
    void onNumberEdited(Field field, int value);
    void onFieldConvertRequested(Field field);
    void onFieldRevertRequested(Field field);
    void onCoverRevertRequested();
    void showAbout();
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
        int modifiedNoJp = 0; // modificadas a las que ya no les queda japones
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
    bool initRomanizer(QString *error = nullptr);
    void configureMusicBrainz();
    bool applyMbCandidate(const MbGroup &group, const MbCandidate &candidate);
    QString fileFilter() const;
    void applyScaleChange();

    void selectRow(int row);
    void refreshEditorCover();
    void refreshRow(int row);

    // Cache de estado derivado y contadores agregados.
    quint8 enabledConvertMask() const;
    quint8 trackFlags(const Track &t) const;
    void applyFlagDelta(quint8 flags, int delta);
    void rebuildCounts();
    void applySortOrder();   // reaplica la columna elegida
    void resetSortIndicator();

    // Proyecto / recuperacion / importacion.
    void startImport(const QList<ImportCandidate> &candidates);
    void finishImport(const ImportResult &result);

    QList<Field> convertibleFields() const;
    QList<Field> enabledFields() const;
    bool hasJapaneseInEnabled(const TrackFields &f) const;

    // Convierte, dentro de `fields`, los campos candidatos que contengan japones.
    // Devuelve las etiquetas de los campos cambiados; rellena notas y avisos.
    void showEngineErrors();
    void addPreferredName(const QString &name);
    void addCorrectionFor(const QString &japanese, const QString &romaji);
    QStringList convertFields(TrackFields &fields, const QList<Field> &candidates,
                              QStringList *notes, QStringList *warnings);

    static bool samePath(const QString &a, const QString &b);

    // ControllerHost
    QList<Track> &hostTracks() override { return m_tracks; }
    Settings &settings() override { return m_settings; }
    void saveSettings() override;
    int currentRow() const override;
    QList<int> selectedRows() const override;
    bool isBusy() const override;
    QString defaultOutputFolder() const override;
    void replaceTracks(QList<Track> tracks, int selectedRow, const QString &projectPath, bool dirty) override;
    void markProjectDirty() override;
    void refreshRowState(int row) override;
    void refreshEditor() override;
    void updateActions() override;
    void updateWindowTitle() override;
    void showStatus(const QString &text, int timeout = 8000) override;

    ProjectController *m_project = nullptr;
    ExportController *m_export = nullptr;

    QList<Track> m_tracks;
    TrackTableModel *m_model = nullptr;
    QTableView *m_table = nullptr;
    QLineEdit *m_trackSearch = nullptr;
    TrackEditorWidget *m_editor = nullptr;
    AdaptiveLayout *m_layout = nullptr;
    QAction *m_omitReview = nullptr;
    QAction *m_actNewProject = nullptr;
    QAction *m_actOpenProject = nullptr;
    QAction *m_actSaveProject = nullptr;
    QAction *m_actSaveProjectAs = nullptr;
    QAction *m_actAddFiles = nullptr;
    QAction *m_actAddFolder = nullptr;
    QAction *m_actClear = nullptr;
    QAction *m_actDetect = nullptr;
    QAction *m_actMusicBrainz = nullptr;
    QAction *m_actUndoMb = nullptr;
    QAction *m_actConvert = nullptr;
    QAction *m_actConvertFormat = nullptr;
    QAction *m_actUndo = nullptr;
    QAction *m_actNormalize = nullptr;
    bool m_conversionDone = false; // habilita «Normalizar artistas»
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
    RomanizationChain m_chain;
    bool m_romanizerReady = false;

    MusicBrainzController m_musicBrainz;
    MbOptions m_mbOptions;

    QThread *m_importThread = nullptr;
    ImportWorker *m_importWorker = nullptr;

    QTimer *m_coverTimer = nullptr;
    // Lista: filtros, orden y cambio entre dos lineas y tabla.
    void setTableView(bool table);
    void updateChips();
    TrackListDelegate *m_cards = nullptr;
    LetterIndex *m_letterIndex = nullptr;
    QTimer *m_letterTimer = nullptr; // junta varios cambios en un solo repaso
    QHash<QChar, int> m_letterRows;  // primera fila visible de cada letra
    QAbstractItemDelegate *m_cells = nullptr;
    QButtonGroup *m_filters = nullptr;
    QWidget *m_sortButton = nullptr;
    QAction *m_actTableView = nullptr;
    int m_pendingCoverRow = -1;
    int m_lastEditorRow = -2;

    QVector<quint8> m_rowFlags;
    Counts m_counts;

};
