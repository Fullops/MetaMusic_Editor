#include "ui/MainWindow.h"

#include <QAction>
#include <QApplication>
#include <QCheckBox>
#include <QCloseEvent>
#include <QDir>
#include <QDirIterator>
#include <QDragEnterEvent>
#include <QDropEvent>
#include <QFile>
#include <QFileDialog>
#include <QFileInfo>
#include <QHBoxLayout>
#include <QHeaderView>
#include <QIcon>
#include <QItemSelectionModel>
#include <QKeyEvent>
#include <QLabel>
#include <QMenu>
#include <QMenuBar>
#include <QMessageBox>
#include <QMimeData>
#include <QProgressBar>
#include <QProgressDialog>
#include <QPushButton>
#include <QScrollArea>
#include <QSet>
#include <QSettings>
#include <QSignalBlocker>
#include <QSplitter>
#include <QStandardPaths>
#include <QStatusBar>
#include <QTableView>
#include <QThread>
#include <QTimer>
#include <QToolBar>
#include <QUrl>
#include <QVBoxLayout>

#include <algorithm>
#include <functional>

#include "app/AppPaths.h"
#include "core/ImportWorker.h"
#include "core/ProjectFile.h"
#include "core/TagIO.h"
#include "ui/ConverterDialog.h"
#include "ui/MusicBrainzDialog.h"
#include "ui/RemoveConfirmDialog.h"
#include "ui/ReportDialog.h"
#include "ui/SaveDialog.h"
#include "ui/SettingsDialog.h"
#include "ui/TaskProgressDialog.h"
#include "ui/TrackEditorWidget.h"
#include "ui/TrackTableModel.h"
#include "ui/UiTheme.h"

namespace {
constexpr int kCoverNoteMax = 3;
constexpr int kSyncImportThreshold = 20;  // mas archivos -> lectura en segundo plano
constexpr int kCoverDelayMs = 120;        // retardo al leer portada al navegar
constexpr int kAutoSaveIntervalMs = 30000; // copia de recuperacion periodica

QString pathKey(const QString &path)
{
    const QString clean = QDir::cleanPath(QFileInfo(path).absoluteFilePath());
#ifdef Q_OS_WIN
    return clean.toLower();
#else
    return clean;
#endif
}

void setUniqueShortcuts(QAction *action, const QList<QKeySequence> &sequences)
{
    QList<QKeySequence> unique;
    for (const QKeySequence &seq : sequences) {
        if (!seq.isEmpty() && !unique.contains(seq))
            unique << seq;
    }
    action->setShortcuts(unique);
}
} // namespace

MainWindow::MainWindow(QWidget *parent)
    : QMainWindow(parent)
{
    qRegisterMetaType<ExportReport>("ExportReport");
    qRegisterMetaType<ImportResult>("ImportResult");

    setWindowTitle(QStringLiteral("MetaMusic Editor"));
    setWindowIcon(QIcon(QStringLiteral(":/icons/app.png")));
    setAcceptDrops(true);
    resize(1340, 820);

    m_settings = Settings::load();
    m_romanOptions = m_settings.romanizerOptions();

    // Tema global: Fusion, tipografia del sistema y color de acento azul.
    UiTheme::install();
    UiTheme::applyAppearance(m_settings.fontScale, m_settings.iconScale);

    m_coverTimer = new QTimer(this);
    m_coverTimer->setSingleShot(true);
    connect(m_coverTimer, &QTimer::timeout, this, &MainWindow::onCoverTimerTimeout);

    m_autoSaveTimer = new QTimer(this);
    m_autoSaveTimer->setInterval(kAutoSaveIntervalMs);
    connect(m_autoSaveTimer, &QTimer::timeout, this, [this]() { saveRecoveryNow(); });

    QString dictError;
    initRomanizer(&dictError);

    m_mbClient = new MusicBrainzClient(this);
    m_mbService = new MusicBrainzService(m_mbClient);
    configureMusicBrainz();

    buildUi();
    buildActions();
    restoreUiState();
    connect(UiTheme::notifier(), &UiTheme::Notifier::appearanceChanged,
            this, &MainWindow::onAppearanceChanged);
    onAppearanceChanged();
    updateRecentMenu();
    updateWindowTitle();
    updateAutoSaveTimer();
    updateActions();

    if (!m_romanizerReady) {
        QTimer::singleShot(300, this, [this, dictError]() {
            QMessageBox::warning(
                this, QStringLiteral("Diccionario no encontrado"),
                QStringLiteral("La conversión a romaji no estará disponible porque no se encontró el diccionario de MeCab (ipadic).\n\n%1\n\n"
                               "Puedes indicar su carpeta en Ajustes → Diccionario. Se esperaba en «data/ipadic» junto a la aplicación.")
                    .arg(dictError));
        });
    }
}

MainWindow::~MainWindow() = default;

// ---------------------------------------------------------------------------
// Construccion de la interfaz
// ---------------------------------------------------------------------------

void MainWindow::buildUi()
{
    auto *splitter = new QSplitter(this);
    splitter->setObjectName(QStringLiteral("mainSplitter"));
    splitter->setChildrenCollapsible(false);

    m_model = new TrackTableModel(&m_tracks, this);
    m_table = new QTableView;
    m_table->setModel(m_model);
    m_table->setSelectionBehavior(QAbstractItemView::SelectRows);
    m_table->setSelectionMode(QAbstractItemView::ExtendedSelection);
    m_table->setAlternatingRowColors(true);
    m_table->setWordWrap(false);
    m_table->setShowGrid(false);
    m_table->setVerticalScrollMode(QAbstractItemView::ScrollPerPixel);
    m_table->setHorizontalScrollMode(QAbstractItemView::ScrollPerPixel);
    m_table->setEditTriggers(QAbstractItemView::NoEditTriggers);
    m_table->verticalHeader()->setVisible(false);
    m_table->verticalHeader()->setDefaultSectionSize(26);
    m_table->horizontalHeader()->setHighlightSections(false);
    m_table->horizontalHeader()->setSectionResizeMode(TrackTableModel::ColState, QHeaderView::ResizeToContents);
    m_table->horizontalHeader()->setSectionResizeMode(TrackTableModel::ColFile, QHeaderView::Interactive);
    m_table->horizontalHeader()->setSectionResizeMode(TrackTableModel::ColTitle, QHeaderView::Stretch);
    m_table->horizontalHeader()->setSectionResizeMode(TrackTableModel::ColArtist, QHeaderView::Interactive);
    m_table->horizontalHeader()->setSectionResizeMode(TrackTableModel::ColAlbum, QHeaderView::Interactive);
    m_table->setColumnWidth(TrackTableModel::ColFile, 190);
    m_table->setColumnWidth(TrackTableModel::ColArtist, 150);
    m_table->setColumnWidth(TrackTableModel::ColAlbum, 150);
    m_table->setToolTip(QStringLiteral("Arrastra archivos o carpetas de audio aquí, o usa «Añadir archivos…».\n"
                                       "Selecciona una pista para editarla; selecciona varias (Ctrl/Mayús) para convertir solo la selección.\n"
                                       "Suprimir: quita las pistas seleccionadas de la lista (no borra archivos).\n"
                                       "Ctrl+Tab / Ctrl+Shift+Tab: pista siguiente / anterior."));
    m_table->setContextMenuPolicy(Qt::CustomContextMenu);
    connect(m_table, &QWidget::customContextMenuRequested, this, &MainWindow::onTableContextMenu);
    // Suprimir solo actúa cuando el foco está en la tabla (no mientras se
    // escribe en un campo del editor).
    m_table->installEventFilter(this);
    m_table->viewport()->installEventFilter(this);

    m_editor = new TrackEditorWidget;
    auto *scroll = new QScrollArea;
    scroll->setWidgetResizable(true);
    scroll->setFrameShape(QFrame::NoFrame);
    scroll->setWidget(m_editor);
    scroll->setMinimumWidth(440);

    splitter->addWidget(m_table);
    splitter->addWidget(scroll);
    splitter->setStretchFactor(0, 3);
    splitter->setStretchFactor(1, 2);
    splitter->setSizes({ 800, 520 });
    setCentralWidget(splitter);

    connect(m_table->selectionModel(), &QItemSelectionModel::selectionChanged,
            this, &MainWindow::onSelectionChanged);
    connect(m_table->selectionModel(), &QItemSelectionModel::currentRowChanged,
            this, &MainWindow::onSelectionChanged);

    connect(m_editor, &TrackEditorWidget::fieldEdited, this, &MainWindow::onFieldEdited);
    connect(m_editor, &TrackEditorWidget::numberEdited, this, &MainWindow::onNumberEdited);
    connect(m_editor, &TrackEditorWidget::convertFieldRequested, this, &MainWindow::onFieldConvertRequested);
    connect(m_editor, &TrackEditorWidget::revertFieldRequested, this, &MainWindow::onFieldRevertRequested);
    connect(m_editor, &TrackEditorWidget::coverChanged, this, &MainWindow::onCoverChanged);
    connect(m_editor, &TrackEditorWidget::coverCleared, this, &MainWindow::onCoverCleared);

    m_summaryLabel = new QLabel;
    m_summaryLabel->setStyleSheet(QStringLiteral("color: #374151; padding: 0 8px;"));
    statusBar()->addPermanentWidget(m_summaryLabel);
    statusBar()->showMessage(QStringLiteral("Listo. Añade archivos de audio o arrástralos a la ventana."));
}

void MainWindow::buildActions()
{
    auto *toolbar = addToolBar(QStringLiteral("Principal"));
    toolbar->setObjectName(QStringLiteral("mainToolBar"));
    toolbar->setMovable(false);
    toolbar->setFloatable(false);
    toolbar->setToolButtonStyle(Qt::ToolButtonTextOnly);

    // Proyectos: guardar/reabrir la sesion completa (pistas, ediciones, estado).
    m_actNewProject = new QAction(QStringLiteral("Nuevo proyecto"), this);
    m_actNewProject->setObjectName(QStringLiteral("actionNewProject"));
    m_actNewProject->setToolTip(QStringLiteral("Empezar una sesión nueva vacía"));
    connect(m_actNewProject, &QAction::triggered, this, &MainWindow::onNewProject);

    m_actOpenProject = new QAction(QStringLiteral("Abrir proyecto…"), this);
    m_actOpenProject->setObjectName(QStringLiteral("actionOpenProject"));
    m_actOpenProject->setShortcut(QKeySequence(QStringLiteral("Ctrl+Alt+O")));
    m_actOpenProject->setToolTip(QStringLiteral("Abrir un proyecto (.mmproj) para continuar donde lo dejaste — Ctrl+Alt+O"));
    connect(m_actOpenProject, &QAction::triggered, this, &MainWindow::onOpenProject);

    m_actSaveProject = new QAction(QStringLiteral("Guardar proyecto"), this);
    m_actSaveProject->setObjectName(QStringLiteral("actionSaveProject"));
    m_actSaveProject->setShortcut(QKeySequence(QStringLiteral("Ctrl+Shift+S")));
    m_actSaveProject->setToolTip(QStringLiteral("Guardar las pistas, los cambios y el estado en un proyecto (.mmproj) — Ctrl+Shift+S"));
    connect(m_actSaveProject, &QAction::triggered, this, &MainWindow::onSaveProject);

    m_actSaveProjectAs = new QAction(QStringLiteral("Guardar proyecto como…"), this);
    m_actSaveProjectAs->setObjectName(QStringLiteral("actionSaveProjectAs"));
    m_actSaveProjectAs->setToolTip(QStringLiteral("Guardar el proyecto en otro archivo (.mmproj)"));
    connect(m_actSaveProjectAs, &QAction::triggered, this, &MainWindow::onSaveProjectAs);

    m_recentMenu = new QMenu(QStringLiteral("Abrir reciente"), this);
    m_recentMenu->setObjectName(QStringLiteral("recentProjectsMenu"));

    m_actAddFiles = new QAction(QStringLiteral("Añadir archivos…"), this);
    m_actAddFiles->setShortcut(QKeySequence::Open);
    m_actAddFiles->setToolTip(QStringLiteral("Añadir archivos de audio (MP3, FLAC, WAV, OGG, Opus, M4A/MP4) — Ctrl+O"));
    connect(m_actAddFiles, &QAction::triggered, this, &MainWindow::onAddFiles);

    m_actAddFolder = new QAction(QStringLiteral("Añadir carpeta…"), this);
    m_actAddFolder->setShortcut(QKeySequence(QStringLiteral("Ctrl+Shift+O")));
    m_actAddFolder->setToolTip(QStringLiteral("Añadir todos los archivos de audio de una carpeta y sus subcarpetas — Ctrl+Shift+O"));
    connect(m_actAddFolder, &QAction::triggered, this, &MainWindow::onAddFolder);

    m_actClear = new QAction(QStringLiteral("Vaciar lista"), this);
    m_actClear->setToolTip(QStringLiteral("Quitar todas las pistas de la lista (no borra archivos)"));
    connect(m_actClear, &QAction::triggered, this, &MainWindow::onClearList);

    m_actDetect = new QAction(QStringLiteral("Detectar japonés"), this);
    m_actDetect->setShortcut(QKeySequence(QStringLiteral("Ctrl+D")));
    m_actDetect->setToolTip(QStringLiteral("Analizar las pistas cargadas en busca de kana o kanji — Ctrl+D"));
    connect(m_actDetect, &QAction::triggered, this, &MainWindow::onDetectClicked);

    m_actMusicBrainz = new QAction(QStringLiteral("MusicBrainz…"), this);
    m_actMusicBrainz->setShortcut(QKeySequence(QStringLiteral("Ctrl+M")));
    m_actMusicBrainz->setToolTip(QStringLiteral(
        "Busca en MusicBrainz usando las etiquetas actuales de las pistas seleccionadas\n"
        "(si no hay selección, de todas las cargadas).\n"
        "Si hay una única coincidencia fiable la aplica directamente; si hay dudas abre\n"
        "un diálogo para elegir y, si no encuentra nada, la búsqueda manual. — Ctrl+M"));
    connect(m_actMusicBrainz, &QAction::triggered, this, &MainWindow::onMusicBrainz);

    m_actUndoMb = new QAction(QStringLiteral("Deshacer MusicBrainz"), this);
    m_actUndoMb->setToolTip(QStringLiteral("Restaurar los campos anteriores a la aplicación de MusicBrainz (solo en memoria)"));
    m_actUndoMb->setVisible(false);
    connect(m_actUndoMb, &QAction::triggered, this, &MainWindow::onUndoMusicBrainz);

    m_actConvert = new QAction(QStringLiteral("Convertir a romaji"), this);
    m_actConvert->setShortcut(QKeySequence(QStringLiteral("Ctrl+R")));
    m_actConvert->setToolTip(QStringLiteral(
        "Convierte a romaji los campos con japonés de todas las pistas cargadas.\n"
        "Si seleccionas varias pistas (Ctrl/Mayús), se limita a la selección.\n"
        "Sin «Omitir revisión»: rellena los campos para que los revises y luego guardes.\n"
        "Con «Omitir revisión»: pide el destino y crea los archivos nuevos directamente."));
    m_actConvert->setVisible(false);
    connect(m_actConvert, &QAction::triggered, this, &MainWindow::onConvertClicked);

    m_actConvertFormat = new QAction(QStringLiteral("Convertir formato…"), this);
    m_actConvertFormat->setObjectName(QStringLiteral("actionConvertFormat"));
    m_actConvertFormat->setToolTip(QStringLiteral(
        "Convierte el audio a otro formato (MP3, FLAC, WAV, OGG Vorbis, Opus o M4A/AAC) con perfiles "
        "simplificados (máxima calidad / equilibrado / reducido) u opciones avanzadas.\n"
        "Actúa sobre las pistas seleccionadas si hay 2 o más; si no, sobre todas las cargadas.\n"
        "Las etiquetas y la portada se copian al archivo convertido; el original no se modifica."));
    connect(m_actConvertFormat, &QAction::triggered, this, &MainWindow::onConvertFormat);

    m_actUndo = new QAction(QStringLiteral("Deshacer conversión"), this);
    m_actUndo->setShortcut(QKeySequence(QStringLiteral("Ctrl+Shift+Z")));
    m_actUndo->setToolTip(QStringLiteral("Devolver los campos convertidos a sus valores anteriores (solo en memoria; Ctrl+Shift+Z)"));
    connect(m_actUndo, &QAction::triggered, this, &MainWindow::onUndoConversion);

    m_actSave = new QAction(QStringLiteral("Guardar como nuevos archivos…"), this);
    m_actSave->setShortcut(QKeySequence::Save);
    m_actSave->setToolTip(QStringLiteral("Crear archivos nuevos con los cambios. Los originales nunca se modifican — Ctrl+S"));
    connect(m_actSave, &QAction::triggered, this, &MainWindow::onSaveAsNew);

    m_actSettings = new QAction(QStringLiteral("Ajustes…"), this);
    m_actSettings->setShortcut(QKeySequence(QStringLiteral("Ctrl+,")));
    connect(m_actSettings, &QAction::triggered, this, &MainWindow::onSettings);

    // Accesibilidad: escala de fuente e iconos.
    m_actFontIncrease = new QAction(QStringLiteral("Aumentar tamaño de fuente"), this);
    m_actFontIncrease->setObjectName(QStringLiteral("actionFontIncrease"));
    m_actFontDecrease = new QAction(QStringLiteral("Disminuir tamaño de fuente"), this);
    m_actFontDecrease->setObjectName(QStringLiteral("actionFontDecrease"));
    m_actFontReset = new QAction(QStringLiteral("Tamaño de fuente normal"), this);
    m_actFontReset->setObjectName(QStringLiteral("actionFontReset"));
    setUniqueShortcuts(m_actFontIncrease, { QKeySequence(QStringLiteral("Ctrl++")),
                                            QKeySequence(Qt::CTRL | Qt::Key_Plus),
                                            QKeySequence(Qt::CTRL | Qt::Key_Equal),
                                            QKeySequence(QStringLiteral("Ctrl+=")) });
    setUniqueShortcuts(m_actFontDecrease, { QKeySequence(QStringLiteral("Ctrl+-")),
                                            QKeySequence(Qt::CTRL | Qt::Key_Minus) });
    setUniqueShortcuts(m_actFontReset, { QKeySequence(Qt::CTRL | Qt::Key_0) });
    connect(m_actFontIncrease, &QAction::triggered, this, &MainWindow::increaseFontScale);
    connect(m_actFontDecrease, &QAction::triggered, this, &MainWindow::decreaseFontScale);
    connect(m_actFontReset, &QAction::triggered, this, &MainWindow::resetFontScale);
    for (QAction *a : { m_actFontIncrease, m_actFontDecrease, m_actFontReset }) {
        a->setShortcutContext(Qt::WindowShortcut);
        addAction(a);
    }

    m_actIconIncrease = new QAction(QStringLiteral("Aumentar tamaño de iconos"), this);
    m_actIconIncrease->setObjectName(QStringLiteral("actionIconIncrease"));
    m_actIconDecrease = new QAction(QStringLiteral("Disminuir tamaño de iconos"), this);
    m_actIconDecrease->setObjectName(QStringLiteral("actionIconDecrease"));
    m_actIconReset = new QAction(QStringLiteral("Tamaño de iconos normal"), this);
    m_actIconReset->setObjectName(QStringLiteral("actionIconReset"));
    setUniqueShortcuts(m_actIconIncrease, { QKeySequence(QStringLiteral("Ctrl+Shift++")),
                                            QKeySequence(Qt::CTRL | Qt::SHIFT | Qt::Key_Plus),
                                            QKeySequence(Qt::CTRL | Qt::SHIFT | Qt::Key_Equal) });
    setUniqueShortcuts(m_actIconDecrease, { QKeySequence(QStringLiteral("Ctrl+Shift+-")),
                                            QKeySequence(Qt::CTRL | Qt::SHIFT | Qt::Key_Minus) });
    setUniqueShortcuts(m_actIconReset, { QKeySequence(Qt::CTRL | Qt::SHIFT | Qt::Key_0) });
    connect(m_actIconIncrease, &QAction::triggered, this, &MainWindow::increaseIconScale);
    connect(m_actIconDecrease, &QAction::triggered, this, &MainWindow::decreaseIconScale);
    connect(m_actIconReset, &QAction::triggered, this, &MainWindow::resetIconScale);
    for (QAction *a : { m_actIconIncrease, m_actIconDecrease, m_actIconReset }) {
        a->setShortcutContext(Qt::WindowShortcut);
        addAction(a);
    }

    // Quitar de la lista (Supr) solo cuando la tabla tiene el foco.
    m_actRemove = new QAction(QStringLiteral("Quitar de la lista"), this);
    m_actRemove->setShortcut(QKeySequence::Delete);
    m_actRemove->setShortcutContext(Qt::WidgetShortcut);
    m_actRemove->setToolTip(QStringLiteral("Quitar las pistas seleccionadas de la lista (no borra archivos) — Supr"));
    connect(m_actRemove, &QAction::triggered, this, &MainWindow::removeSelectedFromList);
    m_table->addAction(m_actRemove);

    // Navegación entre pistas como si fueran pestañas.
    m_actNextTrack = new QAction(QStringLiteral("Siguiente pista"), this);
    m_actNextTrack->setShortcuts({ QKeySequence(QStringLiteral("Ctrl+Tab")),
                                   QKeySequence(QStringLiteral("Ctrl+PgDown")) });
    connect(m_actNextTrack, &QAction::triggered, this, [this]() { selectRelativeTrack(1); });
    addAction(m_actNextTrack);

    m_actPrevTrack = new QAction(QStringLiteral("Pista anterior"), this);
    {
        QList<QKeySequence> seqs;
        for (const QString &s : { QStringLiteral("Ctrl+Shift+Tab"), QStringLiteral("Ctrl+Backtab"),
                                  QStringLiteral("Ctrl+PgUp") }) {
            const QKeySequence seq(s);
            if (!seq.isEmpty() && !seqs.contains(seq))
                seqs << seq;
        }
        m_actPrevTrack->setShortcuts(seqs);
    }
    connect(m_actPrevTrack, &QAction::triggered, this, [this]() { selectRelativeTrack(-1); });
    addAction(m_actPrevTrack);

    toolbar->addAction(m_actAddFiles);
    toolbar->addAction(m_actAddFolder);
    toolbar->addSeparator();
    toolbar->addAction(m_actDetect);
    toolbar->addAction(m_actMusicBrainz);
    toolbar->addAction(m_actConvert);
    toolbar->addAction(m_actConvertFormat);
    m_omitReview = new QCheckBox(QStringLiteral("Omitir revisión"));
    m_omitReview->setChecked(m_settings.omitReview);
    m_omitReview->setToolTip(QStringLiteral(
        "Si está marcado, «Convertir a romaji» pide el destino y crea los archivos nuevos directamente, "
        "sin revisar antes cada campo."));
    connect(m_omitReview, &QCheckBox::toggled, this, &MainWindow::onOmitReviewToggled);
    toolbar->addWidget(m_omitReview);
    toolbar->addSeparator();
    toolbar->addAction(m_actUndo);
    toolbar->addAction(m_actUndoMb);
    toolbar->addAction(m_actSave);
    toolbar->addSeparator();

    auto *spacer = new QWidget;
    spacer->setSizePolicy(QSizePolicy::Expanding, QSizePolicy::Preferred);
    toolbar->addWidget(spacer);
    toolbar->addAction(m_actSettings);

    // Menu Archivo (descubribilidad y accesibilidad).
    QMenu *fileMenu = menuBar()->addMenu(QStringLiteral("&Archivo"));
    fileMenu->addAction(m_actNewProject);
    fileMenu->addAction(m_actOpenProject);
    fileMenu->addMenu(m_recentMenu);
    fileMenu->addAction(m_actSaveProject);
    fileMenu->addAction(m_actSaveProjectAs);
    fileMenu->addSeparator();
    fileMenu->addAction(m_actAddFiles);
    fileMenu->addAction(m_actAddFolder);
    fileMenu->addAction(m_actClear);
    fileMenu->addSeparator();
    fileMenu->addAction(m_actDetect);
    fileMenu->addAction(m_actMusicBrainz);
    fileMenu->addAction(m_actConvert);
    fileMenu->addAction(m_actConvertFormat);
    fileMenu->addAction(m_actUndo);
    fileMenu->addAction(m_actUndoMb);
    fileMenu->addSeparator();
    fileMenu->addAction(m_actSave);
    fileMenu->addSeparator();
    fileMenu->addAction(m_actSettings);
    fileMenu->addSeparator();
    QAction *quit = fileMenu->addAction(QStringLiteral("Salir"));
    quit->setShortcut(QKeySequence::Quit);
    connect(quit, &QAction::triggered, this, &QWidget::close);

    QMenu *editMenu = menuBar()->addMenu(QStringLiteral("&Edición"));
    editMenu->addAction(m_actRemove);
    editMenu->addSeparator();
    editMenu->addAction(m_actNextTrack);
    editMenu->addAction(m_actPrevTrack);

    QMenu *viewMenu = menuBar()->addMenu(QStringLiteral("&Ver"));
    viewMenu->addAction(m_actFontIncrease);
    viewMenu->addAction(m_actFontDecrease);
    viewMenu->addAction(m_actFontReset);
    viewMenu->addSeparator();
    viewMenu->addAction(m_actIconIncrease);
    viewMenu->addAction(m_actIconDecrease);
    viewMenu->addAction(m_actIconReset);
    viewMenu->addSeparator();
    QAction *appearance = viewMenu->addAction(QStringLiteral("Apariencia…"));
    connect(appearance, &QAction::triggered, this, &MainWindow::onSettings);
}

void MainWindow::restoreUiState()
{
    QSettings in(AppPaths::settingsFile(), QSettings::IniFormat);
    in.beginGroup(QStringLiteral("ui"));
    const QByteArray geo = in.value(QStringLiteral("geometry")).toByteArray();
    if (!geo.isEmpty())
        restoreGeometry(geo);
    const QByteArray state = in.value(QStringLiteral("windowState")).toByteArray();
    if (!state.isEmpty())
        restoreState(state);
    if (auto *splitter = findChild<QSplitter *>(QStringLiteral("mainSplitter"))) {
        const QByteArray sp = in.value(QStringLiteral("splitter")).toByteArray();
        if (!sp.isEmpty())
            splitter->restoreState(sp);
    }
    in.endGroup();
}

void MainWindow::saveUiState()
{
    QSettings out(AppPaths::settingsFile(), QSettings::IniFormat);
    out.beginGroup(QStringLiteral("ui"));
    out.setValue(QStringLiteral("geometry"), saveGeometry());
    out.setValue(QStringLiteral("windowState"), saveState());
    if (auto *splitter = findChild<QSplitter *>(QStringLiteral("mainSplitter")))
        out.setValue(QStringLiteral("splitter"), splitter->saveState());
    out.endGroup();
}

void MainWindow::saveSettings()
{
    m_settings.omitReview = m_omitReview && m_omitReview->isChecked();
    m_settings.save();
}

bool MainWindow::initRomanizer(QString *error)
{
    m_romanizerReady = false;
    const QString dir = AppPaths::resolveDictionary(m_settings.dictDir);
    if (dir.isEmpty()) {
        if (error)
            *error = m_settings.dictDir.isEmpty()
                         ? QStringLiteral("No se encontró la carpeta ipadic en ninguna ubicación conocida.")
                         : QStringLiteral("La carpeta configurada «%1» no es un diccionario válido.").arg(m_settings.dictDir);
        return false;
    }
    QString err;
    if (!m_romanizer.init(dir, &err)) {
        if (error)
            *error = err;
        return false;
    }
    m_romanizerReady = true;
    return true;
}

QString MainWindow::fileFilter() const
{
    return QStringLiteral("Archivos de audio (*.mp3 *.flac *.wav *.ogg *.opus *.m4a *.mp4);;Todos los archivos (*)");
}

QString MainWindow::defaultOutputFolder() const
{
    if (!m_settings.exportFolder.isEmpty())
        return m_settings.exportFolder;
    if (!m_tracks.isEmpty())
        return QDir(QFileInfo(m_tracks.first().filePath).absolutePath()).filePath(QStringLiteral("Convertidos"));
    return {};
}

// ---------------------------------------------------------------------------
// Proyectos, recuperacion y proyectos recientes
// ---------------------------------------------------------------------------

void MainWindow::updateWindowTitle()
{
    QString title = QStringLiteral("MetaMusic Editor");
    if (!m_projectPath.isEmpty())
        title = QFileInfo(m_projectPath).fileName() + QStringLiteral(" — ") + title;
    else if (m_projectDirty)
        title = QStringLiteral("Proyecto sin guardar — ") + title;
    if (m_projectDirty)
        title += QStringLiteral(" *");
    setWindowTitle(title);
}

void MainWindow::markProjectDirty()
{
    m_recoveryDirty = true;
    if (!m_projectDirty) {
        m_projectDirty = true;
        updateWindowTitle();
    }
    if (m_autoSaveTimer && m_settings.autoSaveRecovery && !m_autoSaveTimer->isActive())
        m_autoSaveTimer->start(kAutoSaveIntervalMs);
}

void MainWindow::removeRecoveryFile()
{
    QFile::remove(AppPaths::recoveryFile());
    m_recoveryDirty = false;
}

void MainWindow::updateAutoSaveTimer()
{
    if (!m_autoSaveTimer)
        return;
    if (m_settings.autoSaveRecovery) {
        if (!m_autoSaveTimer->isActive())
            m_autoSaveTimer->start(kAutoSaveIntervalMs);
    } else {
        m_autoSaveTimer->stop();
    }
}

bool MainWindow::saveRecoveryNow()
{
    if (!m_settings.autoSaveRecovery || m_tracks.isEmpty() || isBusy())
        return false;
    if (!m_recoveryDirty)
        return true;
    QString err;
    if (!ProjectFile::save(AppPaths::recoveryFile(), m_tracks, currentRow(), &err))
        return false;
    m_recoveryDirty = false;
    return true;
}

void MainWindow::addRecentProject(const QString &path)
{
    const QString clean = QDir::cleanPath(QFileInfo(path).absoluteFilePath());
    m_settings.recentProjects.removeAll(clean);
    m_settings.recentProjects.prepend(clean);
    while (m_settings.recentProjects.size() > 10)
        m_settings.recentProjects.removeLast();
    m_settings.save();
    updateRecentMenu();
}

void MainWindow::updateRecentMenu()
{
    if (!m_recentMenu)
        return;
    m_recentMenu->clear();
    QStringList valid;
    for (const QString &p : m_settings.recentProjects) {
        if (QFileInfo::exists(p))
            valid << p;
    }
    if (valid.size() != m_settings.recentProjects.size()) {
        m_settings.recentProjects = valid;
        m_settings.save();
    }
    if (valid.isEmpty()) {
        QAction *none = m_recentMenu->addAction(QStringLiteral("(sin proyectos recientes)"));
        none->setEnabled(false);
        return;
    }
    for (const QString &p : valid) {
        const QFileInfo fi(p);
        const QString label = fi.fileName() + QStringLiteral("  —  ") + QDir::toNativeSeparators(fi.absolutePath());
        QAction *a = m_recentMenu->addAction(label);
        a->setToolTip(QDir::toNativeSeparators(p));
        connect(a, &QAction::triggered, this, [this, p]() {
            if (isBusy() || !confirmDiscardCurrent(QStringLiteral("abrir otro proyecto")))
                return;
            QString err;
            if (!loadProjectFile(p, &err)) {
                QMessageBox::warning(this, QStringLiteral("Abrir proyecto"),
                                     QStringLiteral("No se pudo abrir el proyecto:\n%1").arg(err));
            }
        });
    }
    m_recentMenu->addSeparator();
    QAction *clear = m_recentMenu->addAction(QStringLiteral("Vaciar lista de recientes"));
    connect(clear, &QAction::triggered, this, [this]() {
        m_settings.recentProjects.clear();
        m_settings.save();
        updateRecentMenu();
    });
}

bool MainWindow::saveProjectFile(const QString &path, QString *error)
{
    if (isBusy())
        return false;
    QString err;
    if (!ProjectFile::save(path, m_tracks, currentRow(), &err)) {
        if (error)
            *error = err;
        return false;
    }
    m_projectPath = QDir::cleanPath(QFileInfo(path).absoluteFilePath());
    m_projectDirty = false;
    removeRecoveryFile();
    updateWindowTitle();
    addRecentProject(m_projectPath);
    updateActions();
    return true;
}

void MainWindow::replaceTracks(QList<Track> tracks, int selectedRow, const QString &projectPath, bool dirty)
{
    if (m_coverTimer)
        m_coverTimer->stop();
    m_pendingCoverRow = -1;
    m_lastEditorRow = -2;
    m_tracks = std::move(tracks);
    m_projectPath = projectPath;
    m_projectDirty = dirty;
    m_recoveryDirty = dirty;
    if (m_editor)
        m_editor->clearCoverCache();
    m_model->refreshAll();
    rebuildCounts();
    if (m_tracks.isEmpty()) {
        refreshEditor();
    } else {
        selectRow(qBound(0, selectedRow, static_cast<int>(m_tracks.size()) - 1));
    }
    updateWindowTitle();
    updateActions();
}

bool MainWindow::loadProjectFile(const QString &path, QString *error)
{
    if (isBusy())
        return false;
    QList<Track> tracks;
    int selectedRow = -1;
    QStringList missing;
    QString err;
    if (!ProjectFile::load(path, &tracks, &selectedRow, &missing, &err)) {
        if (error)
            *error = err;
        return false;
    }
    const QString clean = QDir::cleanPath(QFileInfo(path).absoluteFilePath());
    replaceTracks(tracks, selectedRow, clean, false);
    saveSettings();
    addRecentProject(clean);
    QString msg = QStringLiteral("Proyecto abierto: %1 pista(s).").arg(m_tracks.size());
    if (!missing.isEmpty())
        msg += QStringLiteral(" %1 archivo(s) original(es) no se encontraron en disco; sus metadatos se han restaurado igualmente.").arg(missing.size());
    showStatus(msg, 15000);
    return true;
}

bool MainWindow::saveProjectAsInteractive()
{
    if (isBusy())
        return false;
    QString startDir = m_projectPath.isEmpty()
                           ? QStandardPaths::writableLocation(QStandardPaths::DocumentsLocation)
                           : QFileInfo(m_projectPath).absolutePath();
    if (startDir.isEmpty())
        startDir = QDir::homePath();
    const QString suggested = m_projectPath.isEmpty()
                                  ? QDir(startDir).filePath(QStringLiteral("Mi proyecto.mmproj"))
                                  : m_projectPath;
    QString path = QFileDialog::getSaveFileName(this, QStringLiteral("Guardar proyecto"), suggested,
                                                ProjectFile::fileFilter());
    if (path.isEmpty())
        return false;
    if (QFileInfo(path).suffix().isEmpty())
        path += QStringLiteral(".mmproj");
    QString err;
    if (!saveProjectFile(path, &err)) {
        QMessageBox::warning(this, QStringLiteral("Guardar proyecto"),
                             QStringLiteral("No se pudo guardar el proyecto:\n%1").arg(err));
        return false;
    }
    showStatus(QStringLiteral("Proyecto guardado: %1").arg(QDir::toNativeSeparators(m_projectPath)), 12000);
    return true;
}

bool MainWindow::saveProjectInteractive()
{
    if (!m_projectPath.isEmpty()) {
        QString err;
        if (!saveProjectFile(m_projectPath, &err)) {
            QMessageBox::warning(this, QStringLiteral("Guardar proyecto"),
                                 QStringLiteral("No se pudo guardar el proyecto:\n%1").arg(err));
            return false;
        }
        showStatus(QStringLiteral("Proyecto guardado: %1").arg(QDir::toNativeSeparators(m_projectPath)), 12000);
        return true;
    }
    return saveProjectAsInteractive();
}

bool MainWindow::promptUnsavedChanges(const QString &title, const QString &message)
{
    QMessageBox box(QMessageBox::Warning, title, message, QMessageBox::NoButton, this);
    QPushButton *saveBtn = box.addButton(QStringLiteral("Guardar proyecto"), QMessageBox::AcceptRole);
    QPushButton *discardBtn = box.addButton(QStringLiteral("No guardar"), QMessageBox::DestructiveRole);
    QPushButton *cancelBtn = box.addButton(QStringLiteral("Cancelar"), QMessageBox::RejectRole);
    box.setDefaultButton(saveBtn);
    box.setEscapeButton(cancelBtn);
    box.exec();
    if (box.clickedButton() == saveBtn)
        return saveProjectInteractive();
    if (box.clickedButton() == discardBtn) {
        removeRecoveryFile();
        return true;
    }
    return false;
}

bool MainWindow::confirmDiscardCurrent(const QString &actionText)
{
    if (!m_projectDirty)
        return true;
    return promptUnsavedChanges(
        QStringLiteral("Proyecto sin guardar"),
        QStringLiteral("Hay cambios sin guardar en el proyecto actual.\n¿Quieres guardarlos antes de %1?")
            .arg(actionText));
}

void MainWindow::onNewProject()
{
    if (isBusy())
        return;
    if (!confirmDiscardCurrent(QStringLiteral("empezar un proyecto nuevo")))
        return;
    replaceTracks(QList<Track>(), -1, QString(), false);
    removeRecoveryFile();
    showStatus(QStringLiteral("Proyecto nuevo. Añade archivos de audio para empezar."));
}

void MainWindow::onOpenProject()
{
    if (isBusy())
        return;
    if (!confirmDiscardCurrent(QStringLiteral("abrir otro proyecto")))
        return;
    const QString startDir = m_projectPath.isEmpty()
                                 ? QStandardPaths::writableLocation(QStandardPaths::DocumentsLocation)
                                 : QFileInfo(m_projectPath).absolutePath();
    const QString path = QFileDialog::getOpenFileName(this, QStringLiteral("Abrir proyecto"), startDir,
                                                      ProjectFile::fileFilter());
    if (path.isEmpty())
        return;
    QString err;
    if (!loadProjectFile(path, &err)) {
        QMessageBox::warning(this, QStringLiteral("Abrir proyecto"),
                             QStringLiteral("No se pudo abrir el proyecto:\n%1").arg(err));
    }
}

void MainWindow::onSaveProject()
{
    if (!isBusy())
        saveProjectInteractive();
}

void MainWindow::onSaveProjectAs()
{
    if (!isBusy())
        saveProjectAsInteractive();
}

void MainWindow::checkRecovery()
{
    const QString rec = AppPaths::recoveryFile();
    if (!QFileInfo::exists(rec) || QFileInfo(rec).size() == 0)
        return;
    QList<Track> tracks;
    int selectedRow = -1;
    QStringList missing;
    QString err;
    if (!ProjectFile::load(rec, &tracks, &selectedRow, &missing, &err) || tracks.isEmpty()) {
        removeRecoveryFile();
        if (!err.isEmpty())
            showStatus(QStringLiteral("La copia de recuperación estaba dañada y se descartó."), 12000);
        return;
    }
    QMessageBox box(QMessageBox::Question, QStringLiteral("Recuperar sesión"),
                    QStringLiteral("Se encontró una sesión sin guardar con %1 pista(s) (copia de recuperación automática).\n"
                                   "¿Quieres restaurarla y continuar donde lo dejaste?").arg(tracks.size()),
                    QMessageBox::NoButton, this);
    QPushButton *restoreBtn = box.addButton(QStringLiteral("Restaurar"), QMessageBox::AcceptRole);
    box.addButton(QStringLiteral("Descartar"), QMessageBox::DestructiveRole);
    box.exec();
    if (box.clickedButton() == restoreBtn) {
        replaceTracks(tracks, selectedRow, QString(), true);
        // La copia sigue en disco hasta guardar el proyecto o descartar al salir.
        m_recoveryDirty = true;
        updateWindowTitle();
        showStatus(QStringLiteral("Sesión recuperada. Guarda el proyecto para conservarla."), 15000);
    } else {
        removeRecoveryFile();
    }
}

// ---------------------------------------------------------------------------
// Carga de archivos
// ---------------------------------------------------------------------------

void MainWindow::onAddFiles()
{
    const QStringList files = QFileDialog::getOpenFileNames(
        this, QStringLiteral("Añadir archivos de audio"), m_settings.lastOpenDir, fileFilter());
    if (files.isEmpty())
        return;
    m_settings.lastOpenDir = QFileInfo(files.first()).absolutePath();
    appendPaths(files);
}

void MainWindow::onAddFolder()
{
    const QString dir = QFileDialog::getExistingDirectory(
        this, QStringLiteral("Añadir carpeta"), m_settings.lastOpenDir);
    if (dir.isEmpty())
        return;
    m_settings.lastOpenDir = dir;
    appendPaths({ dir });
}

void MainWindow::appendPaths(const QStringList &paths)
{
    if (isBusy())
        return;
    QSet<QString> known;
    for (const Track &t : m_tracks)
        known.insert(pathKey(t.filePath));

    QList<ImportCandidate> candidates;
    QStringList problems;

    for (const QString &raw : paths) {
        const QFileInfo fi(raw);
        if (!fi.exists()) {
            problems << QStringLiteral("No existe: %1").arg(raw);
            continue;
        }
        QList<ImportCandidate> foundCandidates;
        if (fi.isDir()) {
            const QString root = QDir::cleanPath(fi.absoluteFilePath());
            QStringList found;
            QDirIterator it(root, QDir::Files | QDir::Readable, QDirIterator::Subdirectories);
            while (it.hasNext()) {
                const QString f = it.next();
                if (Export::isSupportedExtension(QFileInfo(f).suffix()))
                    found << QDir::cleanPath(f);
            }
            std::sort(found.begin(), found.end(), [](const QString &a, const QString &b) {
                return QString::localeAwareCompare(a, b) < 0;
            });
            for (const QString &f : found)
                foundCandidates.append({ f, root });
        } else if (fi.isFile() && Export::isSupportedExtension(fi.suffix())) {
            foundCandidates.append({ QDir::cleanPath(fi.absoluteFilePath()), QString() });
        } else {
            problems << QStringLiteral("Formato no soportado: %1").arg(fi.fileName());
        }
        for (const ImportCandidate &c : foundCandidates) {
            const QString key = pathKey(c.filePath);
            if (known.contains(key))
                continue;
            known.insert(key);
            candidates.append(c);
        }
    }

    if (candidates.isEmpty()) {
        if (!problems.isEmpty())
            QMessageBox::warning(this, QStringLiteral("Añadir archivos"),
                                 QStringLiteral("No se pudo añadir nada:\n\n%1")
                                     .arg(problems.mid(0, 10).join(QLatin1Char('\n'))));
        return;
    }

    // Lotes grandes: lectura en segundo plano con progreso y Cancelar.
    if (candidates.size() > kSyncImportThreshold) {
        if (!problems.isEmpty()) {
            QStringList shown = problems.mid(0, 12);
            if (problems.size() > shown.size())
                shown << QStringLiteral("… y %1 más").arg(problems.size() - shown.size());
            QMessageBox::warning(this, QStringLiteral("Añadir archivos"),
                                 QStringLiteral("Incidencias:\n%1").arg(shown.join(QLatin1Char('\n'))));
        }
        startImport(candidates);
        return;
    }

    // Lotes pequenos: lectura inmediata (sin portadas: carga diferida).
    QApplication::setOverrideCursor(Qt::WaitCursor);
    QList<Track> added;
    for (const ImportCandidate &c : candidates) {
        const QFileInfo fi(c.filePath);
        const QString suffix = fi.suffix().toLower();
        Track t;
        t.filePath = QDir::cleanPath(fi.absoluteFilePath());
        t.rootDir = c.rootDir;
        t.suffix = suffix;
        QString err;
        if (!TagIO::read(t.filePath, suffix, &t.original, &err, &t.durationMs, false)) {
            problems << QStringLiteral("%1: %2").arg(fi.fileName(), err);
            continue;
        }
        t.current = t.original;
        added.append(t);
    }
    QApplication::restoreOverrideCursor();

    const int firstAdded = static_cast<int>(m_tracks.size());
    if (!added.isEmpty()) {
        m_model->beginAppendRows(firstAdded, static_cast<int>(added.size()));
        for (const Track &t : added)
            m_tracks.append(t);
        m_model->endAppendRows();
        rebuildCounts();
        markProjectDirty();
        m_table->resizeColumnToContents(TrackTableModel::ColState);

        showStatus(QStringLiteral("Se añadieron %1 pista(s).").arg(added.size()));
    }

    if (!problems.isEmpty()) {
        QStringList shown = problems.mid(0, 12);
        if (problems.size() > shown.size())
            shown << QStringLiteral("… y %1 más").arg(problems.size() - shown.size());
        QMessageBox::warning(this, QStringLiteral("Algunos archivos no se pudieron añadir"),
                             QStringLiteral("Se añadieron %1 pista(s).\n\nIncidencias:\n%2")
                                 .arg(added.size()).arg(shown.join(QLatin1Char('\n'))));
    }
    updateActions();
    if (!added.isEmpty() && currentRow() < 0)
        selectRow(firstAdded);
}

void MainWindow::startImport(const QList<ImportCandidate> &candidates)
{
    if (candidates.isEmpty() || isBusy())
        return;
    auto *thread = new QThread(this);
    auto *worker = new ImportWorker(candidates);
    worker->moveToThread(thread);
    m_importThread = thread;
    m_importWorker = worker;

    auto *progress = new TaskProgressDialog(QStringLiteral("Leyendo etiquetas"), candidates.size(), this);
    progress->onCancel = [worker]() { worker->requestCancel(); };
    progress->show();

    connect(worker, &ImportWorker::progress, this,
            [progress](int done, int total, const QString &name) { progress->setProgress(done, total, name); });
    connect(worker, &ImportWorker::finished, this,
            [this, progress, thread](const ImportResult &result) {
                progress->hide();
                progress->deleteLater();
                thread->quit();
                thread->wait();
                thread->deleteLater();
                m_importThread = nullptr;
                m_importWorker = nullptr;
                finishImport(result);
            });
    connect(thread, &QThread::finished, worker, &QObject::deleteLater);
    connect(thread, &QThread::started, worker, &ImportWorker::run);
    connect(thread, &QThread::finished, this, &MainWindow::updateActions);
    thread->start();
    updateActions();
}

void MainWindow::finishImport(const ImportResult &result)
{
    const int firstAdded = static_cast<int>(m_tracks.size());
    if (!result.tracks.isEmpty()) {
        m_model->beginAppendRows(firstAdded, static_cast<int>(result.tracks.size()));
        for (const Track &t : result.tracks)
            m_tracks.append(t);
        m_model->endAppendRows();
        rebuildCounts();
        markProjectDirty();
        m_table->resizeColumnToContents(TrackTableModel::ColState);
        showStatus(result.cancelled
                       ? QStringLiteral("Lectura cancelada: se añadieron %1 pista(s).").arg(result.tracks.size())
                       : QStringLiteral("Se añadieron %1 pista(s).").arg(result.tracks.size()));
    } else if (result.cancelled) {
        showStatus(QStringLiteral("Lectura cancelada."));
    }

    if (!result.problems.isEmpty()) {
        QStringList shown = result.problems.mid(0, 12);
        if (result.problems.size() > shown.size())
            shown << QStringLiteral("… y %1 más").arg(result.problems.size() - shown.size());
        QMessageBox::warning(this, QStringLiteral("Algunos archivos no se pudieron añadir"),
                             QStringLiteral("Se añadieron %1 pista(s).\n\nIncidencias:\n%2")
                                 .arg(result.tracks.size()).arg(shown.join(QLatin1Char('\n'))));
    }
    updateActions();
    if (!result.tracks.isEmpty() && currentRow() < 0)
        selectRow(firstAdded);
}

// ---------------------------------------------------------------------------
// Helpers de estado
// ---------------------------------------------------------------------------

bool MainWindow::samePath(const QString &a, const QString &b)
{
    return pathKey(a) == pathKey(b);
}

int MainWindow::currentRow() const
{
    if (!m_table || !m_table->selectionModel() || !m_table->selectionModel()->hasSelection())
        return -1;
    const int row = m_table->selectionModel()->currentIndex().row();
    if (row < 0 || row >= m_tracks.size())
        return -1;
    return row;
}

QList<int> MainWindow::selectedRows() const
{
    QList<int> rows;
    if (!m_table || !m_table->selectionModel())
        return rows;
    const QModelIndexList idx = m_table->selectionModel()->selectedRows();
    for (const QModelIndex &i : idx)
        rows << i.row();
    std::sort(rows.begin(), rows.end());
    rows.erase(std::unique(rows.begin(), rows.end()), rows.end());
    return rows;
}

void MainWindow::selectRow(int row)
{
    if (row < 0 || row >= m_tracks.size())
        return;
    const QModelIndex idx = m_model->index(row, TrackTableModel::ColFile);
    m_table->selectionModel()->setCurrentIndex(
        idx, QItemSelectionModel::ClearAndSelect | QItemSelectionModel::Rows);
    m_table->scrollTo(idx);
}

void MainWindow::refreshEditor()
{
    const int row = currentRow();
    m_lastEditorRow = row;
    if (m_coverTimer)
        m_coverTimer->stop();
    m_pendingCoverRow = -1;
    if (row < 0 || row >= m_tracks.size()) {
        m_editor->setTrack(nullptr);
        m_editor->setCover(QByteArray(), QString(), QString());
        return;
    }
    const Track &t = m_tracks.at(row);
    m_editor->setTrack(&t, row, static_cast<int>(m_tracks.size()));
    refreshEditorCover();
}

void MainWindow::refreshEditorCover()
{
    const int row = currentRow();
    if (row < 0 || row >= m_tracks.size() || row != m_lastEditorRow)
        return;
    const Track &t = m_tracks.at(row);
    if (t.coverStored) {
        // Portada cambiada/eliminada en memoria: siempre disponible.
        m_editor->setCover(t.current.cover, t.current.coverMime, QString());
        return;
    }
    const QString key = pathKey(t.filePath);
    if (m_editor->hasCachedCover(key)) {
        m_editor->setCover(QByteArray(), QString(), key);
        return;
    }
    // Portada original bajo demanda: se pide tras una pequena pausa para no
    // leer/decodificar portadas intermedias al navegar rapido entre pistas.
    m_editor->setCoverLoading();
    m_pendingCoverRow = row;
    if (m_coverTimer)
        m_coverTimer->start(kCoverDelayMs);
}

void MainWindow::onCoverTimerTimeout()
{
    const int row = m_pendingCoverRow;
    m_pendingCoverRow = -1;
    if (row < 0 || row >= m_tracks.size() || row != currentRow())
        return;
    const Track &t = m_tracks.at(row);
    if (t.coverStored) {
        refreshEditorCover();
        return;
    }
    const QString key = pathKey(t.filePath);
    if (m_editor->hasCachedCover(key)) {
        m_editor->setCover(QByteArray(), QString(), key);
        return;
    }
    QByteArray data;
    QString mime;
    QString err;
    if (!TagIO::readCover(t.filePath, t.suffix, &data, &mime, &err)) {
        data.clear();
        mime.clear();
    }
    if (row == currentRow() && row < m_tracks.size()) {
        if (m_tracks.at(row).coverStored) {
            refreshEditorCover();
            return;
        }
        m_editor->setCover(data, mime, key);
    }
}

void MainWindow::refreshRow(int row)
{
    m_model->refreshRow(row);
}

quint8 MainWindow::enabledConvertMask() const
{
    quint8 mask = 0;
    int i = 0;
    for (Field f : Fields::kConvertible) {
        if (m_settings.convertField(f))
            mask |= static_cast<quint8>(1u << i);
        ++i;
    }
    return mask;
}

quint8 MainWindow::trackFlags(const Track &t) const
{
    quint8 flags = 0;
    const quint8 jp = t.jpMask();
    if (jp != 0)
        flags |= FlagWithJp;
    if ((jp & enabledConvertMask()) != 0)
        flags |= FlagEligible;
    if (t.isModified())
        flags |= FlagModified;
    if (t.converted || !t.preConvert.isEmpty())
        flags |= FlagConverted;
    if (t.hasPreMb)
        flags |= FlagMbUndo;
    return flags;
}

void MainWindow::applyFlagDelta(quint8 flags, int delta)
{
    if (flags & FlagWithJp) m_counts.withJp += delta;
    if (flags & FlagEligible) m_counts.eligible += delta;
    if (flags & FlagModified) m_counts.modified += delta;
    if (flags & FlagConverted) m_counts.converted += delta;
    if (flags & FlagMbUndo) m_counts.mbUndo += delta;
}

void MainWindow::rebuildCounts()
{
    m_rowFlags.resize(static_cast<qsizetype>(m_tracks.size()));
    m_counts = Counts();
    for (int i = 0; i < m_tracks.size(); ++i) {
        Track &t = m_tracks[i];
        t.invalidateCache();
        const quint8 f = trackFlags(t);
        m_rowFlags[i] = f;
        applyFlagDelta(f, 1);
    }
}

void MainWindow::refreshRowState(int row)
{
    if (row < 0 || row >= m_tracks.size())
        return;
    Track &t = m_tracks[row];
    t.invalidateCache();
    if (row < m_rowFlags.size()) {
        applyFlagDelta(m_rowFlags.at(row), -1);
        const quint8 nf = trackFlags(t);
        m_rowFlags[row] = nf;
        applyFlagDelta(nf, 1);
    } else {
        rebuildCounts();
    }
    m_model->refreshRow(row);
}

QList<Field> MainWindow::convertibleFields() const
{
    QList<Field> list;
    for (Field f : Fields::kConvertible)
        list << f;
    return list;
}

QList<Field> MainWindow::enabledFields() const
{
    QList<Field> list;
    for (Field f : Fields::kConvertible) {
        if (m_settings.convertField(f))
            list << f;
    }
    return list;
}

bool MainWindow::hasJapaneseInEnabled(const TrackFields &f) const
{
    for (Field field : Fields::kConvertible) {
        if (m_settings.convertField(field) && TrackUtil::fieldHasJapanese(f, field))
            return true;
    }
    return false;
}

bool MainWindow::isBusy() const
{
    return m_exportThread != nullptr || m_convThread != nullptr || m_importThread != nullptr;
}

void MainWindow::onAppearanceChanged()
{
    if (m_table && m_table->verticalHeader()) {
        const int rowHeight = qMax(24, qRound(26.0 * UiTheme::fontScale() / 100.0));
        m_table->verticalHeader()->setDefaultSectionSize(rowHeight);
        m_table->resizeColumnToContents(TrackTableModel::ColState);
    }
    if (m_editor)
        m_editor->applyAppearance();
}

void MainWindow::applyScaleChange()
{
    UiTheme::applyAppearance(m_settings.fontScale, m_settings.iconScale);
    m_settings.save();
    showStatus(QStringLiteral("Fuente: %1 % · iconos: %2 %")
                   .arg(m_settings.fontScale).arg(m_settings.iconScale), 4000);
}

void MainWindow::increaseFontScale()
{
    m_settings.fontScale = UiTheme::clampFontScale(m_settings.fontScale + UiTheme::kFontScaleStep);
    applyScaleChange();
}

void MainWindow::decreaseFontScale()
{
    m_settings.fontScale = UiTheme::clampFontScale(m_settings.fontScale - UiTheme::kFontScaleStep);
    applyScaleChange();
}

void MainWindow::resetFontScale()
{
    m_settings.fontScale = 100;
    applyScaleChange();
}

void MainWindow::increaseIconScale()
{
    m_settings.iconScale = UiTheme::clampIconScale(m_settings.iconScale + UiTheme::kIconScaleStep);
    applyScaleChange();
}

void MainWindow::decreaseIconScale()
{
    m_settings.iconScale = UiTheme::clampIconScale(m_settings.iconScale - UiTheme::kIconScaleStep);
    applyScaleChange();
}

void MainWindow::resetIconScale()
{
    m_settings.iconScale = 100;
    applyScaleChange();
}

void MainWindow::updateActions()
{
    const bool busy = isBusy();
    const int withJp = m_counts.withJp;
    const int eligibleAll = m_counts.eligible;
    const int modified = m_counts.modified;
    const int converted = m_counts.converted;
    const bool hasMbUndo = m_counts.mbUndo > 0;

    const QList<int> sel = selectedRows();
    const bool scopeSelection = sel.size() >= 2;
    int eligibleScope = 0;
    if (scopeSelection) {
        const quint8 mask = enabledConvertMask();
        for (int row : sel) {
            if (row >= 0 && row < m_tracks.size() && (m_tracks.at(row).jpMask() & mask) != 0)
                ++eligibleScope;
        }
    } else {
        eligibleScope = eligibleAll;
    }

    m_actConvert->setVisible(eligibleAll > 0 || (scopeSelection && eligibleScope > 0));
    if (scopeSelection) {
        m_actConvert->setText(QStringLiteral("Convertir a romaji (selección, %1)").arg(eligibleScope));
        m_actConvert->setEnabled(eligibleScope > 0 && m_romanizerReady && !busy);
    } else {
        m_actConvert->setText(QStringLiteral("Convertir a romaji (todas, %1)").arg(eligibleAll));
        m_actConvert->setEnabled(eligibleAll > 0 && m_romanizerReady && !busy);
    }

    const bool hasContent = !m_tracks.isEmpty() || !m_projectPath.isEmpty();
    if (m_actNewProject)
        m_actNewProject->setEnabled(!busy && hasContent);
    if (m_actOpenProject)
        m_actOpenProject->setEnabled(!busy);
    if (m_actSaveProject)
        m_actSaveProject->setEnabled(!busy && hasContent);
    if (m_actSaveProjectAs)
        m_actSaveProjectAs->setEnabled(!busy && hasContent);
    if (m_actAddFiles)
        m_actAddFiles->setEnabled(!busy);
    if (m_actAddFolder)
        m_actAddFolder->setEnabled(!busy);

    m_actDetect->setEnabled(!m_tracks.isEmpty() && !busy);
    m_actMusicBrainz->setEnabled(!m_tracks.isEmpty() && !busy);
    m_actUndoMb->setVisible(hasMbUndo);
    m_actUndoMb->setEnabled(hasMbUndo && !busy);
    m_actClear->setEnabled(!m_tracks.isEmpty() && !busy);
    m_actUndo->setEnabled(converted > 0 && !busy);
    if (m_actConvertFormat)
        m_actConvertFormat->setEnabled(!m_tracks.isEmpty() && !busy);
    // Guardar siempre disponible mientras haya pistas: tambien se puede
    // volver a guardar justo despues de guardar.
    m_actSave->setEnabled(!m_tracks.isEmpty() && !busy);
    m_actSave->setText(modified > 0
                           ? QStringLiteral("Guardar como nuevos archivos (%1)…").arg(modified)
                           : QStringLiteral("Guardar como nuevos archivos…"));
    m_omitReview->setEnabled(eligibleAll > 0 && !busy);

    QString summary = QStringLiteral("%1 pista(s) · %2 con japonés").arg(m_tracks.size()).arg(withJp);
    if (m_romanizerReady)
        summary += QStringLiteral(" · %1 modificada(s)").arg(modified);
    else
        summary += QStringLiteral(" · sin diccionario");
    m_summaryLabel->setText(summary);
}

void MainWindow::showStatus(const QString &text, int timeout)
{
    statusBar()->showMessage(text, timeout);
}

// ---------------------------------------------------------------------------
// Edicion
// ---------------------------------------------------------------------------

void MainWindow::onSelectionChanged()
{
    const int row = currentRow();
    // selectionChanged y currentRowChanged llegan por el mismo cambio: solo
    // recargamos el editor (y su portada) si de verdad cambio la pista actual.
    if (row != m_lastEditorRow)
        refreshEditor();
    updateActions();
}

void MainWindow::onFieldEdited(Field field, const QString &value)
{
    const int row = currentRow();
    if (row < 0)
        return;
    Track &t = m_tracks[row];
    if (Fields::text(t.current, field) == value)
        return;
    Fields::setText(t.current, field, value);
    t.preConvert.remove(static_cast<int>(field));
    m_editor->updateButtons(t);
    refreshRowState(row);
    markProjectDirty();
    updateActions();
}

void MainWindow::onNumberEdited(Field field, int value)
{
    const int row = currentRow();
    if (row < 0)
        return;
    Track &t = m_tracks[row];
    TrackFields &f = t.current;
    switch (field) {
    case Field::Year:       if (f.year == value) return; f.year = value; break;
    case Field::Track:      if (f.track == value) return; f.track = value; break;
    case Field::TrackTotal: if (f.trackTotal == value) return; f.trackTotal = value; break;
    case Field::Disc:       if (f.disc == value) return; f.disc = value; break;
    case Field::DiscTotal:  if (f.discTotal == value) return; f.discTotal = value; break;
    default: return;
    }
    refreshRowState(row);
    markProjectDirty();
    updateActions();
}

void MainWindow::onCoverChanged(const QByteArray &data, const QString &mime)
{
    const int row = currentRow();
    if (row < 0)
        return;
    Track &t = m_tracks[row];
    t.current.cover = data;
    t.current.coverMime = mime;
    t.coverStored = true;
    t.coverDirty = true;
    refreshRowState(row);
    refreshEditor();
    markProjectDirty();
    updateActions();
}

void MainWindow::onCoverCleared()
{
    const int row = currentRow();
    if (row < 0)
        return;
    Track &t = m_tracks[row];
    t.current.cover.clear();
    t.current.coverMime.clear();
    t.coverStored = true;
    t.coverDirty = true;
    refreshRowState(row);
    refreshEditor();
    markProjectDirty();
    updateActions();
}

QStringList MainWindow::convertFields(TrackFields &fields, const QList<Field> &candidates,
                                      QStringList *notes, QStringList *warnings)
{
    QStringList changed;
    if (!m_romanizerReady)
        return changed;
    for (Field f : candidates) {
        const QString before = Fields::text(fields, f);
        if (before.isEmpty() || !hasJapanese(before))
            continue;
        QStringList w;
        const QString after = m_romanizer.romanize(before, m_romanOptions, &w);
        if (warnings) {
            for (const QString &tok : w) {
                const QString note = QStringLiteral("%1: «%2»").arg(Fields::label(f), tok);
                if (!warnings->contains(note))
                    warnings->append(note);
            }
        }
        if (after == before || after.isEmpty())
            continue;
        Fields::setText(fields, f, after);
        changed << Fields::label(f);
        if (notes)
            notes->append(QStringLiteral("%1: «%2» → «%3»").arg(Fields::label(f), before, after));
    }
    return changed;
}

void MainWindow::onFieldConvertRequested(Field field)
{
    if (!m_romanizerReady) {
        QMessageBox::information(this, QStringLiteral("Convertir a romaji"),
                                 QStringLiteral("No hay diccionario de MeCab cargado. Revísalo en Ajustes → Diccionario."));
        return;
    }
    const int row = currentRow();
    if (row < 0)
        return;
    Track &t = m_tracks[row];
    const QString before = Fields::text(t.current, field);
    if (before.isEmpty() || !hasJapanese(before))
        return;
    QStringList w;
    const QString after = m_romanizer.romanize(before, m_romanOptions, &w);
    if (after.isEmpty() || after == before) {
        showStatus(QStringLiteral("No se pudo convertir «%1» a romaji.").arg(before));
        return;
    }
    t.preConvert.insert(static_cast<int>(field), before);
    Fields::setText(t.current, field, after);
    t.converted = true;
    for (const QString &tok : w) {
        const QString note = QStringLiteral("%1: «%2»").arg(Fields::label(field), tok);
        if (!t.warnings.contains(note))
            t.warnings.append(note);
    }
    refreshRowState(row);
    refreshEditor();
    markProjectDirty();
    updateActions();
    if (w.isEmpty())
        showStatus(QStringLiteral("%1: «%2» → «%3»").arg(Fields::label(field), before, after), 10000);
    else
        showStatus(QStringLiteral("%1 convertido con avisos: sin lectura fiable para %2").arg(Fields::label(field), w.join(QStringLiteral(", "))), 12000);
}

void MainWindow::onFieldRevertRequested(Field field)
{
    const int row = currentRow();
    if (row < 0)
        return;
    Track &t = m_tracks[row];
    if (!t.preConvert.contains(static_cast<int>(field)))
        return;
    const QString old = t.preConvert.take(static_cast<int>(field));
    Fields::setText(t.current, field, old);
    if (t.preConvert.isEmpty()) {
        t.converted = false;
        t.warnings.clear();
    }
    refreshRowState(row);
    refreshEditor();
    markProjectDirty();
    updateActions();
    showStatus(QStringLiteral("%1 restaurado a «%2».").arg(Fields::label(field), old));
}

// ---------------------------------------------------------------------------
// Deteccion y conversion
// ---------------------------------------------------------------------------

void MainWindow::onDetectClicked()
{
    const int withJp = m_counts.withJp;
    const int eligible = m_counts.eligible;
    int tracksWithKanji = 0;
    for (const Track &t : m_tracks) {
        if (!t.hasJapaneseInConvertible())
            continue;
        bool hasKanji = false;
        for (Field f : Fields::kConvertible) {
            if (detectJapanese(Fields::text(t.current, f)).hasKanji) {
                hasKanji = true;
                break;
            }
        }
        if (hasKanji)
            ++tracksWithKanji;
    }
    if (m_tracks.isEmpty()) {
        showStatus(QStringLiteral("No hay pistas cargadas."));
        return;
    }
    showStatus(QStringLiteral("Detección: %1 de %2 pista(s) contienen japonés (kanji en %3); %4 son convertibles con los campos habilitados.")
                   .arg(withJp).arg(m_tracks.size()).arg(tracksWithKanji).arg(eligible), 12000);
}

// ---------------------------------------------------------------------------
// MusicBrainz
// ---------------------------------------------------------------------------

void MainWindow::configureMusicBrainz()
{
    if (m_mbClient)
        m_mbClient->setUserAgent(m_settings.mbContact);
    m_mbOptions.writeIds = m_settings.mbWriteIds;
    m_mbOptions.downloadCover = m_settings.mbDownloadCover;
}

bool MainWindow::applyMbCandidate(const MbGroup &group, const MbCandidate &candidate)
{
    if (!candidate.detailsLoaded)
        return false;
    const MbMappingResult map = MusicBrainzService::mapCandidate(group, candidate, m_mbOptions.writeIds);
    if (!map.anyMapped())
        return false;

    // Portada del Cover Art Archive (opcional, con cache por edicion).
    bool setCover = false;
    QByteArray coverData;
    QString coverMime;
    QString coverErr;
    if (m_mbOptions.downloadCover && candidate.release.coverFront && !candidate.release.id.isEmpty()) {
        const QString rid = candidate.release.id;
        if (m_coverCache.contains(rid)) {
            coverData = m_coverCache.value(rid).first;
            coverMime = m_coverCache.value(rid).second;
            setCover = !coverData.isEmpty();
        } else if (!m_coverFailed.contains(rid)) {
            QProgressDialog progress(QStringLiteral("Descargando la portada del Cover Art Archive…"), QString(), 0, 0, this);
            progress.setWindowTitle(QStringLiteral("MusicBrainz"));
            progress.setWindowModality(Qt::ApplicationModal);
            progress.setMinimumDuration(0);
            progress.setCancelButton(nullptr);
            progress.show();
            QApplication::processEvents();
            const bool ok = m_mbClient->downloadCover(rid, &coverData, &coverMime, &coverErr);
            progress.close();
            if (ok && !coverData.isEmpty()) {
                m_coverCache.insert(rid, { coverData, coverMime });
                setCover = true;
            } else {
                m_coverFailed.insert(rid);
                coverData.clear();
                coverMime.clear();
            }
        }
    }

    int applied = 0;
    for (int j = 0; j < group.rows.size(); ++j) {
        if (map.mappedIndex.value(j, -1) < 0)
            continue;
        const int row = group.rows.at(j);
        if (row < 0 || row >= m_tracks.size())
            continue;
        Track &t = m_tracks[row];
        if (!t.hasPreMb) {
            t.preMbFields = t.current;
            t.preMbCoverStored = t.coverStored;
            t.preMbCoverDirty = t.coverDirty;
            t.hasPreMb = true;
        }
        const QByteArray prevCover = t.current.cover;
        const QString prevCoverMime = t.current.coverMime;
        const bool prevCoverStored = t.coverStored;
        const bool prevCoverDirty = t.coverDirty;
        t.current = map.fields.at(j);
        if (setCover) {
            t.current.cover = coverData;
            t.current.coverMime = coverMime;
            t.coverStored = true;
            t.coverDirty = true;
        } else {
            // Se conserva la portada que tuviera la pista (propia o diferida).
            t.current.cover = prevCover;
            t.current.coverMime = prevCoverMime;
            t.coverStored = prevCoverStored;
            t.coverDirty = prevCoverDirty;
        }
        // Los datos de MusicBrainz sustituyen a la conversion pendiente.
        t.preConvert.clear();
        t.converted = false;
        t.warnings.clear();
        refreshRowState(row);
        ++applied;
    }
    if (applied == 0)
        return false;

    if (!coverErr.isEmpty() && m_mbOptions.downloadCover && candidate.release.coverFront)
        showStatus(QStringLiteral("MusicBrainz: no se pudo descargar la portada (%1). Se conserva la actual.").arg(coverErr), 12000);
    markProjectDirty();
    refreshEditor();
    updateActions();
    return true;
}

void MainWindow::onMusicBrainz()
{
    if (m_tracks.isEmpty() || isBusy())
        return;
    configureMusicBrainz();

    QList<int> scope = selectedRows();
    if (scope.isEmpty()) {
        for (int i = 0; i < m_tracks.size(); ++i)
            scope << i;
    }
    const QList<MbGroup> groups = MusicBrainzService::groupRows(m_tracks, scope);
    if (groups.isEmpty())
        return;

    // Fase 1: busqueda automatica (con barra de progreso y cancelacion).
    QProgressDialog progress(QStringLiteral("Consultando MusicBrainz…"), QStringLiteral("Cancelar"), 0, static_cast<int>(groups.size()), this);
    progress.setWindowTitle(QStringLiteral("MusicBrainz"));
    progress.setWindowModality(Qt::ApplicationModal);
    progress.setMinimumDuration(0);
    progress.setAutoClose(false);
    progress.setAutoReset(false);
    progress.setMinimumWidth(480);
    bool cancelled = false;
    connect(&progress, &QProgressDialog::canceled, &progress, [&cancelled]() { cancelled = true; });
    progress.show();
    QApplication::processEvents();

    QList<MbGroupResult> results;
    for (int i = 0; i < groups.size(); ++i) {
        if (cancelled)
            break;
        progress.setValue(i);
        progress.setLabelText(QStringLiteral("Consultando MusicBrainz (%1 de %2)…\n%3")
                                  .arg(i + 1).arg(groups.size()).arg(groups.at(i).label()));
        QCoreApplication::processEvents();
        const MbGroup group = groups.at(i);
        MbGroupResult res = m_mbService->searchGroup(
            group,
            [&cancelled]() { return cancelled; },
            [&progress, i, &groups](const QString &msg) {
                progress.setLabelText(QStringLiteral("Consultando MusicBrainz (%1 de %2)…\n%3\n%4")
                                          .arg(i + 1).arg(groups.size()).arg(groups.at(i).label(), msg.left(90)));
                QCoreApplication::processEvents();
            });
        if (cancelled)
            break;
        results.append(res);
    }
    progress.close();
    if (cancelled) {
        showStatus(QStringLiteral("Consulta a MusicBrainz cancelada."), 6000);
        return;
    }

    // Fase 2: aplicar los grupos con una unica coincidencia fiable.
    int autoTracks = 0;
    int autoGroups = 0;
    QList<MbGroupResult> pending;
    for (const MbGroupResult &res : results) {
        if (m_settings.mbAutoApply && res.autoConfident && !res.candidates.isEmpty()
            && applyMbCandidate(res.group, res.candidates.first())) {
            autoTracks += static_cast<int>(res.group.rows.size());
            ++autoGroups;
        } else {
            pending.append(res);
        }
    }

    // Fase 3: dialogo para los grupos dudosos o sin resultados.
    int dialogGroups = 0;
    if (!pending.isEmpty()) {
        bool allErrors = true;
        QString firstError;
        for (const MbGroupResult &r : pending) {
            if (r.error.isEmpty() || !r.candidates.isEmpty()) {
                allErrors = false;
                break;
            }
            if (firstError.isEmpty())
                firstError = r.error;
        }
        if (allErrors && autoTracks == 0) {
            QMessageBox::warning(this, QStringLiteral("MusicBrainz"),
                                 QStringLiteral("No se pudo consultar MusicBrainz:\n\n%1\n\nComprueba la conexión a internet e inténtalo de nuevo.").arg(firstError));
            return;
        }
        MusicBrainzDialog dlg(pending, m_mbClient, m_mbService, m_mbOptions,
                              [this, &dialogGroups](const MbGroup &group, const MbCandidate &cand) {
                                  if (applyMbCandidate(group, cand)) {
                                      ++dialogGroups;
                                      return true;
                                  }
                                  return false;
                              },
                              this);
        dlg.exec();
    }

    refreshEditor();
    updateActions();

    QString msg;
    if (autoTracks > 0)
        msg += QStringLiteral("%1 pista(s) actualizadas automáticamente desde MusicBrainz (%2 grupo(s))").arg(autoTracks).arg(autoGroups);
    if (dialogGroups > 0) {
        if (!msg.isEmpty())
            msg += QStringLiteral("; ");
        msg += QStringLiteral("%1 grupo(s) aplicados desde el diálogo").arg(dialogGroups);
    }
    if (msg.isEmpty())
        msg = QStringLiteral("MusicBrainz: no se aplicó ningún cambio.");
    else
        msg += QStringLiteral(". Revisa los campos y pulsa «Guardar como nuevos archivos».");
    showStatus(msg, 15000);
}

void MainWindow::onUndoMusicBrainz()
{
    int restored = 0;
    for (int row = 0; row < m_tracks.size(); ++row) {
        Track &t = m_tracks[row];
        if (!t.hasPreMb)
            continue;
        t.current = t.preMbFields;
        t.coverStored = t.preMbCoverStored;
        t.coverDirty = t.preMbCoverDirty;
        t.hasPreMb = false;
        t.preMbFields = TrackFields();
        t.preMbCoverStored = false;
        t.preMbCoverDirty = false;
        refreshRowState(row);
        ++restored;
    }
    if (restored == 0) {
        showStatus(QStringLiteral("No hay cambios de MusicBrainz que deshacer."));
        return;
    }
    markProjectDirty();
    refreshEditor();
    updateActions();
    showStatus(QStringLiteral("MusicBrainz deshecho en %1 pista(s).").arg(restored), 10000);
}

void MainWindow::onConvertClicked()
{
    if (!m_romanizerReady) {
        QMessageBox::information(this, QStringLiteral("Convertir a romaji"),
                                 QStringLiteral("No hay diccionario de MeCab cargado. Revísalo en Ajustes → Diccionario."));
        return;
    }
    if (m_tracks.isEmpty() || isBusy())
        return;

    const QList<int> sel = selectedRows();
    const QList<int> scope = (sel.size() >= 2) ? sel : [this]() {
        QList<int> all;
        for (int i = 0; i < m_tracks.size(); ++i)
            all << i;
        return all;
    }();
    const QList<Field> fields = enabledFields();

    if (m_omitReview->isChecked()) {
        // ---------------- Modo directo: convertir y guardar sin revisar ----------------
        QList<int> pendingRows;
        QList<TrackFields> pendingFields;
        QList<QStringList> pendingNotes;
        QList<QStringList> pendingWarnings;
        for (int row : scope) {
            TrackFields out = m_tracks.at(row).current;
            QStringList notes, warns;
            const QStringList changed = convertFields(out, fields, &notes, &warns);
            if (changed.isEmpty())
                continue;
            pendingRows << row;
            pendingFields << out;
            pendingNotes << notes;
            pendingWarnings << warns;
        }
        if (pendingRows.isEmpty()) {
            QMessageBox::information(this, QStringLiteral("Convertir a romaji"),
                                     QStringLiteral("No se encontró japonés en los campos habilitados de las pistas seleccionadas."));
            return;
        }

        ExportNaming init = namingFromSettings();
        if (init.outputFolder.isEmpty())
            init.outputFolder = defaultOutputFolder();
        QList<ExportPreviewEntry> previews;
        previews.reserve(pendingRows.size());
        for (int i = 0; i < pendingRows.size(); ++i) {
            const Track &t = m_tracks.at(pendingRows.at(i));
            previews.append({ t.filePath, t.rootDir, pendingFields.at(i) });
        }
        SaveDialog dlg(init, previews, m_settings.exportLastFileDir, this);
        if (dlg.exec() != QDialog::Accepted)
            return;
        const ExportNaming naming = dlg.naming();
        rememberNaming(naming);
        saveSettings();

        QList<ExportItem> items;
        buildDestinationItems(pendingRows, pendingFields, pendingNotes, pendingWarnings, naming, &items);
        startExport(items, true);
        return;
    }

    // ---------------- Modo revisión: convertir en memoria ----------------
    int convertedTracks = 0;
    int convertedFields = 0;
    int firstRow = -1;
    QStringList allWarnings;
    for (int row : scope) {
        Track &t = m_tracks[row];
        TrackFields out = t.current;
        QStringList notes, warns;
        const QStringList changedLabels = convertFields(out, fields, &notes, &warns);
        if (changedLabels.isEmpty())
            continue;
        for (Field f : fields) {
            const QString before = Fields::text(t.current, f);
            const QString after = Fields::text(out, f);
            if (before != after) {
                if (!t.preConvert.contains(static_cast<int>(f)))
                    t.preConvert.insert(static_cast<int>(f), before);
                Fields::setText(t.current, f, after);
                ++convertedFields;
            }
        }
        t.converted = true;
        if (!warns.isEmpty()) {
            for (const QString &w : warns) {
                if (!t.warnings.contains(w))
                    t.warnings.append(w);
                if (!allWarnings.contains(w))
                    allWarnings.append(w);
            }
        }
        ++convertedTracks;
        if (firstRow < 0)
            firstRow = row;
        refreshRowState(row);
    }

    if (convertedTracks == 0) {
        QMessageBox::information(this, QStringLiteral("Convertir a romaji"),
                                 QStringLiteral("No se encontró japonés en los campos habilitados de las pistas seleccionadas."));
        return;
    }

    markProjectDirty();
    if (firstRow >= 0 && currentRow() != firstRow)
        selectRow(firstRow);
    refreshEditor();
    updateActions();
    QString msg = QStringLiteral("Conversión aplicada a %1 pista(s) (%2 campo(s)). Revisa los valores y pulsa «Guardar como nuevos archivos».")
                      .arg(convertedTracks).arg(convertedFields);
    if (!allWarnings.isEmpty())
        msg += QStringLiteral(" Avisos: %1.").arg(allWarnings.join(QStringLiteral("; ")));
    showStatus(msg, 15000);
}

void MainWindow::onUndoConversion()
{
    int restored = 0;
    for (int row = 0; row < m_tracks.size(); ++row) {
        Track &t = m_tracks[row];
        if (t.preConvert.isEmpty())
            continue;
        for (auto it = t.preConvert.constBegin(); it != t.preConvert.constEnd(); ++it)
            Fields::setText(t.current, static_cast<Field>(it.key()), it.value());
        t.preConvert.clear();
        t.converted = false;
        t.warnings.clear();
        ++restored;
        refreshRowState(row);
    }
    if (restored == 0) {
        showStatus(QStringLiteral("No hay conversiones que deshacer."));
        return;
    }
    markProjectDirty();
    refreshEditor();
    updateActions();
    showStatus(QStringLiteral("Conversión deshecha en %1 pista(s).").arg(restored), 10000);
}

void MainWindow::onOmitReviewToggled(bool checked)
{
    m_settings.omitReview = checked;
    m_settings.save();
}

// ---------------------------------------------------------------------------
// Guardar como nuevos archivos
// ---------------------------------------------------------------------------

ExportNaming MainWindow::namingFromSettings() const
{
    ExportNaming n;
    n.mode = m_settings.exportMode;
    n.outputFolder = m_settings.exportFolder;
    n.folderMode = m_settings.exportFolderMode;
    n.folderTemplate = m_settings.exportFolderTemplate;
    n.nameMode = m_settings.exportNameMode;
    n.nameTemplate = m_settings.exportNameTemplate;
    n.suffix = m_settings.exportSuffix;
    n.collision = m_settings.collision;
    return n;
}

void MainWindow::rememberNaming(const ExportNaming &naming)
{
    m_settings.exportMode = naming.mode;
    m_settings.exportFolder = naming.outputFolder;
    m_settings.exportFolderMode = naming.folderMode;
    m_settings.exportFolderTemplate = naming.folderTemplate;
    m_settings.exportNameMode = naming.nameMode;
    m_settings.exportNameTemplate = naming.nameTemplate;
    m_settings.exportSuffix = naming.suffix;
    m_settings.collision = naming.collision;
}

QSet<QString> MainWindow::loadedOriginals() const
{
    QSet<QString> keys;
    keys.reserve(m_tracks.size());
    for (const Track &t : m_tracks)
        keys.insert(Export::pathKey(t.filePath));
    return keys;
}

bool MainWindow::buildDestinationItems(const QList<int> &rows, const QList<TrackFields> &fieldSets,
                                       const QList<QStringList> &notesList,
                                       const QList<QStringList> &warningsList,
                                       const ExportNaming &naming, QList<ExportItem> *items) const
{
    if (!items || rows.size() != fieldSets.size())
        return false;
    QSet<QString> reserved;
    const QSet<QString> originals = loadedOriginals();
    for (int i = 0; i < rows.size(); ++i) {
        const Track &t = m_tracks.at(rows.at(i));
        const QString candidate = Export::destinationFor(t.filePath, t.rootDir, fieldSets.at(i), naming);
        const QString dest = Export::resolveDestination(candidate, t.filePath, naming.collision, reserved, originals);
        ExportItem item;
        item.sourcePath = t.filePath;
        item.suffix = t.suffix;
        item.destPath = dest;
        item.original = t.original;
        item.fields = fieldSets.at(i);
        item.coverFromSource = !t.coverStored;
        item.coverChanged = t.coverDirty;
        item.notes = notesList.value(i);
        item.warnings = warningsList.value(i);
        items->append(item);
    }
    return !items->isEmpty();
}

void MainWindow::onSaveAsNew()
{
    if (isBusy() || m_tracks.isEmpty())
        return;
    QList<int> rows;
    QList<TrackFields> fieldSets;
    for (int i = 0; i < m_tracks.size(); ++i) {
        if (m_tracks.at(i).isModified()) {
            rows << i;
            fieldSets << m_tracks.at(i).current;
        }
    }
    // Sin cambios pendientes (p. ej. justo despues de guardar): se pueden
    // volver a guardar las pistas seleccionadas (si hay 2 o mas) o todas las
    // cargadas, con los valores actuales y el destino que se elija.
    if (rows.isEmpty()) {
        const QList<int> sel = selectedRows();
        if (sel.size() >= 2) {
            for (int row : sel) {
                if (row >= 0 && row < m_tracks.size()) {
                    rows << row;
                    fieldSets << m_tracks.at(row).current;
                }
            }
        } else {
            for (int i = 0; i < m_tracks.size(); ++i) {
                rows << i;
                fieldSets << m_tracks.at(i).current;
            }
        }
    }
    if (rows.isEmpty())
        return;

    ExportNaming init = namingFromSettings();
    if (init.outputFolder.isEmpty())
        init.outputFolder = defaultOutputFolder();
    QList<ExportPreviewEntry> previews;
    previews.reserve(rows.size());
    for (int i = 0; i < rows.size(); ++i) {
        const Track &t = m_tracks.at(rows.at(i));
        previews.append({ t.filePath, t.rootDir, fieldSets.at(i) });
    }
    SaveDialog dlg(init, previews, m_settings.exportLastFileDir, this);
    if (dlg.exec() != QDialog::Accepted)
        return;
    const ExportNaming naming = dlg.naming();
    rememberNaming(naming);
    saveSettings();

    QList<ExportItem> items;
    const QList<QStringList> noNotes(rows.size());
    buildDestinationItems(rows, fieldSets, noNotes, noNotes, naming, &items);
    startExport(items, false);
}

// ---------------------------------------------------------------------------
// Conversor de formato (FFmpeg)
// ---------------------------------------------------------------------------

void MainWindow::onConvertFormat()
{
    if (m_tracks.isEmpty() || isBusy())
        return;

    const QList<int> sel = selectedRows();
    QList<int> scope;
    if (sel.size() >= 2) {
        scope = sel;
    } else {
        for (int i = 0; i < m_tracks.size(); ++i)
            scope << i;
    }
    if (scope.isEmpty())
        return;

    Settings working = m_settings;
    ConverterDialog dlg(m_tracks, scope, &working, this);
    connect(&dlg, &ConverterDialog::ffmpegPathChanged, this, [this](const QString &path) {
        m_settings.ffmpegPath = path;
        m_settings.save();
    });
    if (dlg.exec() != QDialog::Accepted) {
        // La ruta de FFmpeg elegida con Examinar ya se guardo en el aviso anterior.
        return;
    }
    m_settings.ffmpegPath = working.ffmpegPath;
    m_settings.convTarget = working.convTarget;
    m_settings.convProfile = working.convProfile;
    m_settings.convAdvanced = working.convAdvanced;
    saveSettings();

    const QString target = dlg.targetFormat();
    const ConvertOptions options = dlg.options();
    const QList<int> rows = dlg.eligibleRows();
    if (rows.isEmpty()) {
        QMessageBox::information(this, QStringLiteral("Convertir formato"),
                                 QStringLiteral("No hay pistas que convertir al formato elegido."));
        return;
    }
    const QString ffmpeg = Converter::resolveFfmpeg(m_settings.ffmpegPath);
    if (ffmpeg.isEmpty()) {
        QMessageBox::warning(this, QStringLiteral("Convertir formato"),
                             QStringLiteral("No se encontró FFmpeg. Indica su ruta en Ajustes → Conversión."));
        return;
    }

    // Destino de los archivos convertidos: mismo dialogo, con la extension destino.
    ExportNaming init = namingFromSettings();
    if (init.outputFolder.isEmpty())
        init.outputFolder = defaultOutputFolder();
    init.outputSuffix = Converter::outputExtension(target);
    QList<ExportPreviewEntry> previews;
    previews.reserve(rows.size());
    for (int row : rows) {
        if (row < 0 || row >= m_tracks.size())
            continue;
        const Track &t = m_tracks.at(row);
        previews.append({ t.filePath, t.rootDir, t.current });
    }
    SaveDialog saveDlg(init, previews, m_settings.exportLastFileDir, this);
    if (saveDlg.exec() != QDialog::Accepted)
        return;
    ExportNaming naming = saveDlg.naming();
    rememberNaming(naming);
    saveSettings();

    naming.outputSuffix = Converter::outputExtension(target);
    QSet<QString> reserved;
    const QSet<QString> originals = loadedOriginals();
    QList<ConvertItem> items;
    for (int row : rows) {
        if (row < 0 || row >= m_tracks.size())
            continue;
        const Track &t = m_tracks.at(row);
        const QString candidate = Export::destinationFor(t.filePath, t.rootDir, t.current, naming);
        const QString dest = Export::resolveDestination(candidate, t.filePath, naming.collision, reserved, originals);
        ConvertItem item;
        item.sourcePath = t.filePath;
        item.destPath = dest;
        item.fields = t.current;
        item.coverFromSource = !t.coverStored;
        items.append(item);
    }
    if (items.isEmpty())
        return;
    startConversion(ffmpeg, options, items);
}

void MainWindow::startConversion(const QString &ffmpeg, const ConvertOptions &options,
                                 const QList<ConvertItem> &items)
{
    if (items.isEmpty() || isBusy())
        return;

    auto *thread = new QThread(this);
    auto *worker = new ConversionWorker(ffmpeg, options, items);
    worker->moveToThread(thread);
    m_convThread = thread;
    m_convWorker = worker;

    auto *progress = new TaskProgressDialog(
        QStringLiteral("Convirtiendo a %1").arg(Converter::displayName(options.target)),
        static_cast<int>(items.size()), this);
    progress->onCancel = [worker]() { worker->requestCancel(); };
    progress->show();

    connect(worker, &ConversionWorker::progress, this,
            [progress](int done, int total, const QString &name) { progress->setProgress(done, total, name); });
    connect(worker, &ConversionWorker::finished, this,
            [this, progress, thread](const ConvertReport &report) {
                progress->hide();
                progress->deleteLater();
                thread->quit();
                thread->wait();
                thread->deleteLater();
                m_convThread = nullptr;
                m_convWorker = nullptr;
                onConversionFinished(report);
            });
    connect(thread, &QThread::finished, worker, &QObject::deleteLater);
    connect(thread, &QThread::started, worker, &ConversionWorker::run);
    thread->start();
    updateActions();
}

void MainWindow::onConversionFinished(const ConvertReport &report)
{
    int ok = 0, skipped = 0, failed = 0;
    QString lastOkDir;
    for (const ConvertOutcome &o : report.outcomes) {
        if (o.status == ConvertOutcome::Status::Ok) {
            ++ok;
            lastOkDir = QFileInfo(o.destPath).absolutePath();
        } else if (o.status == ConvertOutcome::Status::Skipped) {
            ++skipped;
        } else {
            ++failed;
        }
    }
    if (!lastOkDir.isEmpty()) {
        m_settings.exportLastFileDir = lastOkDir;
        saveSettings();
    }
    updateActions();

    QString summary = QStringLiteral("%1 archivo(s) convertido(s) · %2 omitido(s) · %3 con error")
                          .arg(ok).arg(skipped).arg(failed);
    if (report.cancelled)
        summary += QStringLiteral(" · cancelado (%1 sin procesar)").arg(report.pending);
    ReportDialog dlg(QStringLiteral("Conversión de formato"), summary, Converter::reportText(report), this);
    dlg.exec();
    showStatus(summary, 12000);
}

void MainWindow::startExport(const QList<ExportItem> &items, bool autoMode)
{
    if (items.isEmpty() || isBusy())
        return;

    auto *thread = new QThread(this);
    auto *worker = new ExportWorker(items);
    worker->moveToThread(thread);
    m_exportThread = thread;
    m_worker = worker;

    auto *progress = new TaskProgressDialog(
        autoMode ? QStringLiteral("Convirtiendo y guardando") : QStringLiteral("Guardando archivos nuevos"),
        static_cast<int>(items.size()), this);
    progress->onCancel = [worker]() { worker->requestCancel(); };
    progress->show();

    connect(worker, &ExportWorker::progress, this,
            [progress](int done, int total, const QString &name) { progress->setProgress(done, total, name); });
    connect(worker, &ExportWorker::finished, this,
            [this, progress, thread, worker, autoMode](const ExportReport &report) {
                progress->hide();
                progress->deleteLater();
                thread->quit();
                thread->wait();
                thread->deleteLater();
                m_exportThread = nullptr;
                m_worker = nullptr;
                Q_UNUSED(worker);
                onExportFinished(report, autoMode);
            });
    connect(thread, &QThread::finished, worker, &QObject::deleteLater);
    connect(thread, &QThread::started, worker, &ExportWorker::run);
    thread->start();
}

void MainWindow::onExportFinished(const ExportReport &report, bool autoMode)
{
    // Las pistas exportadas con exito quedan como "Guardado" y se pueden
    // volver a guardar cuando se quiera.
    QHash<QString, int> rowByPath;
    rowByPath.reserve(m_tracks.size());
    for (int i = 0; i < m_tracks.size(); ++i)
        rowByPath.insert(pathKey(m_tracks.at(i).filePath), i);

    QString lastOkDir;
    bool touched = false;
    for (const ExportOutcome &o : report.outcomes) {
        if (o.status != ExportOutcome::Status::Ok)
            continue;
        lastOkDir = QFileInfo(o.destPath).absolutePath();
        const auto it = rowByPath.constFind(pathKey(o.sourcePath));
        if (it == rowByPath.constEnd())
            continue;
        const int row = it.value();
        Track &t = m_tracks[row];
        if (!autoMode) {
            // La linea base pasa a ser el estado actual; la portada original
            // sigue siendo diferida si no se modifico.
            t.original = t.current;
            t.original.cover.clear();
            t.original.coverMime.clear();
            t.coverDirty = false;
            t.preConvert.clear();
            t.converted = false;
            t.warnings.clear();
            t.hasPreMb = false;
            t.preMbFields = TrackFields();
            t.preMbCoverStored = false;
            t.preMbCoverDirty = false;
        }
        t.savedOnce = true;
        refreshRowState(row);
        touched = true;
    }
    if (!lastOkDir.isEmpty()) {
        // Recordar la ruta donde se guardo el ultimo archivo generado.
        m_settings.exportLastFileDir = lastOkDir;
        saveSettings();
    }
    if (touched)
        markProjectDirty();
    refreshEditor();
    updateActions();

    int ok = 0, skipped = 0, failed = 0;
    for (const ExportOutcome &o : report.outcomes) {
        if (o.status == ExportOutcome::Status::Ok) ++ok;
        else if (o.status == ExportOutcome::Status::Skipped) ++skipped;
        else ++failed;
    }
    QString summary = QStringLiteral("%1 archivo(s) creado(s) · %2 omitido(s) · %3 con error").arg(ok).arg(skipped).arg(failed);
    if (report.cancelled)
        summary += QStringLiteral(" · cancelado (%1 sin procesar)").arg(report.pending);

    const QString details = ReportDialog::buildReport(report, autoMode, static_cast<int>(report.outcomes.size()));
    ReportDialog dlg(autoMode ? QStringLiteral("Conversión y guardado") : QStringLiteral("Archivos nuevos"),
                     summary, details, this);
    dlg.exec();
    showStatus(summary, 12000);
}

// ---------------------------------------------------------------------------
// Ajustes y lista
// ---------------------------------------------------------------------------

void MainWindow::onSettings()
{
    SettingsDialog dlg(m_settings, this);
    if (dlg.exec() != QDialog::Accepted)
        return;
    m_settings = dlg.settings();
    m_settings.save();
    configureMusicBrainz();
    UiTheme::applyAppearance(m_settings.fontScale, m_settings.iconScale);
    updateAutoSaveTimer();
    rebuildCounts();
    m_romanOptions = m_settings.romanizerOptions();
    QString err;
    const bool wasReady = m_romanizerReady;
    const QString before = m_romanizer.dictionaryDir();
    if (!initRomanizer(&err)) {
        updateActions();
        QMessageBox::warning(this, QStringLiteral("Diccionario"),
                             QStringLiteral("No se pudo cargar el diccionario de MeCab:\n%1").arg(err));
        return;
    }
    Q_UNUSED(wasReady);
    Q_UNUSED(before);
    m_romanizerReady = true;
    m_romanOptions = m_settings.romanizerOptions();
    updateActions();
    if (!m_romanizer.dictionaryDir().isEmpty())
        showStatus(QStringLiteral("Diccionario cargado: %1").arg(m_romanizer.dictionaryDir()));
}

void MainWindow::onClearList()
{
    if (isBusy() || m_tracks.isEmpty())
        return;
    const bool modified = std::any_of(m_tracks.cbegin(), m_tracks.cend(),
                                      [](const Track &t) { return t.isModified(); });
    if (modified || m_projectDirty) {
        QMessageBox box(QMessageBox::Question, QStringLiteral("Vaciar lista"),
                        QStringLiteral("Se quitarán todas las pistas de la lista (los archivos del disco no se modifican).\n"
                                       "Si hay cambios sin guardar en el proyecto, se perderán.\n¿Vaciar la lista de todos modos?"),
                        QMessageBox::Yes | QMessageBox::No, this);
        box.setDefaultButton(QMessageBox::No);
        if (box.exec() != QMessageBox::Yes)
            return;
    }
    m_lastEditorRow = -2;
    m_tracks.clear();
    m_rowFlags.clear();
    m_counts = Counts();
    m_model->refreshAll();
    refreshEditor();
    markProjectDirty();
    if (m_tracks.isEmpty())
        removeRecoveryFile();
    updateActions();
    showStatus(QStringLiteral("Lista vaciada."));
}

// ---------------------------------------------------------------------------
// Quitar de la lista y navegacion entre pistas
// ---------------------------------------------------------------------------

bool MainWindow::eventFilter(QObject *watched, QEvent *event)
{
    if (event->type() == QEvent::KeyPress && (watched == m_table || watched == m_table->viewport())) {
        auto *ke = static_cast<QKeyEvent *>(event);
        const Qt::KeyboardModifiers mods =
            ke->modifiers() & (Qt::ControlModifier | Qt::ShiftModifier | Qt::AltModifier | Qt::MetaModifier | Qt::KeypadModifier);
        const bool onlyKeypad = (mods & ~Qt::KeypadModifier) == Qt::NoModifier;
        if (ke->key() == Qt::Key_Delete && onlyKeypad) {
            removeSelectedFromList();
            return true;
        }
        // Respaldo por si el atajo de ventana no se resuelve (p. ej. Ctrl+Shift+Tab
        // llega como Key_Backtab).
        if (ke->key() == Qt::Key_Tab && ke->modifiers() == Qt::ControlModifier) {
            selectRelativeTrack(1);
            return true;
        }
        if ((ke->key() == Qt::Key_Backtab && ke->modifiers() == (Qt::ControlModifier | Qt::ShiftModifier))
            || (ke->key() == Qt::Key_Tab && ke->modifiers() == (Qt::ControlModifier | Qt::ShiftModifier))) {
            selectRelativeTrack(-1);
            return true;
        }
    }
    return QMainWindow::eventFilter(watched, event);
}

void MainWindow::selectRelativeTrack(int delta)
{
    if (m_tracks.isEmpty() || isBusy() || delta == 0)
        return;
    const int n = static_cast<int>(m_tracks.size());
    const int cur = currentRow();
    int next;
    if (cur < 0)
        next = delta > 0 ? 0 : n - 1;
    else
        next = ((cur + delta) % n + n) % n;
    selectRow(next);
    const Track &t = m_tracks.at(next);
    const QString name = t.current.title.trimmed().isEmpty() ? t.fileName() : t.current.title.trimmed();
    showStatus(QStringLiteral("Pista %1 de %2: %3").arg(next + 1).arg(n).arg(name), 4000);
}

void MainWindow::removeSelectedFromList()
{
    if (isBusy() || m_tracks.isEmpty())
        return;
    QList<int> rows = selectedRows();
    if (rows.isEmpty()) {
        const int cur = currentRow();
        if (cur >= 0)
            rows << cur;
    }
    if (rows.isEmpty())
        return;

    bool anyModified = false;
    for (int r : rows) {
        if (r >= 0 && r < m_tracks.size() && m_tracks.at(r).isModified()) {
            anyModified = true;
            break;
        }
    }
    if (m_settings.confirmRemoveFromList) {
        RemoveConfirmDialog dlg(static_cast<int>(rows.size()), anyModified, this);
        if (dlg.exec() != QDialog::Accepted)
            return;
        if (dlg.dontAskAgain()) {
            m_settings.confirmRemoveFromList = false;
            saveSettings();
            showStatus(QStringLiteral("No se volverá a preguntar al quitar pistas. Puedes reactivarlo en Ajustes → General."), 10000);
        }
    }

    std::sort(rows.begin(), rows.end());
    rows.erase(std::unique(rows.begin(), rows.end()), rows.end());
    const int firstRemoved = rows.first();
    const int removedCount = static_cast<int>(rows.size());
    m_lastEditorRow = -2;
    {
        // Evitar recargas intermedias del editor mientras se quitan filas.
        const QSignalBlocker blocker(m_table->selectionModel());
        for (int k = removedCount - 1; k >= 0; --k)
            m_model->removeRowAt(rows.at(k));
    }
    rebuildCounts();
    markProjectDirty();
    if (m_tracks.isEmpty()) {
        removeRecoveryFile();
        refreshEditor();
    } else {
        const int next = qMin(firstRemoved, static_cast<int>(m_tracks.size()) - 1);
        selectRow(next); // recarga el editor y las acciones
    }
    updateActions();
    showStatus(removedCount == 1
                   ? QStringLiteral("Pista quitada de la lista. El archivo no se ha modificado.")
                   : QStringLiteral("%1 pistas quitadas de la lista. Los archivos no se han modificado.").arg(removedCount),
               8000);
}

void MainWindow::onTableContextMenu(const QPoint &pos)
{
    const QModelIndex idx = m_table->indexAt(pos);
    if (idx.isValid()) {
        bool alreadySelected = false;
        for (const QModelIndex &s : m_table->selectionModel()->selectedRows()) {
            if (s.row() == idx.row()) {
                alreadySelected = true;
                break;
            }
        }
        if (!alreadySelected)
            m_table->selectionModel()->setCurrentIndex(idx, QItemSelectionModel::ClearAndSelect | QItemSelectionModel::Rows);
    }

    QMenu menu(this);
    QAction *remove = menu.addAction(QStringLiteral("Quitar de la lista"));
    remove->setShortcut(QKeySequence::Delete);
    remove->setEnabled(!m_tracks.isEmpty());
    connect(remove, &QAction::triggered, this, &MainWindow::removeSelectedFromList);
    menu.addSeparator();
    QAction *next = menu.addAction(QStringLiteral("Siguiente pista"));
    next->setEnabled(!m_tracks.isEmpty());
    connect(next, &QAction::triggered, this, [this]() { selectRelativeTrack(1); });
    QAction *prev = menu.addAction(QStringLiteral("Pista anterior"));
    prev->setEnabled(!m_tracks.isEmpty());
    connect(prev, &QAction::triggered, this, [this]() { selectRelativeTrack(-1); });
    menu.exec(m_table->viewport()->mapToGlobal(pos));
}

// ---------------------------------------------------------------------------
// Arrastrar y soltar / cierre
// ---------------------------------------------------------------------------

void MainWindow::dragEnterEvent(QDragEnterEvent *event)
{
    if (event->mimeData()->hasUrls())
        event->acceptProposedAction();
}

void MainWindow::dropEvent(QDropEvent *event)
{
    QStringList paths;
    for (const QUrl &url : event->mimeData()->urls()) {
        if (url.isLocalFile())
            paths << url.toLocalFile();
    }
    if (!paths.isEmpty()) {
        event->acceptProposedAction();
        appendPaths(paths);
    }
}

void MainWindow::closeEvent(QCloseEvent *event)
{
    if (isBusy()) {
        event->ignore();
        return;
    }
    if (m_projectDirty) {
        const bool proceed = promptUnsavedChanges(
            QStringLiteral("Salir"),
            QStringLiteral("Hay cambios sin guardar en el proyecto.\n"
                           "Los archivos originales de audio no se han modificado.\n"
                           "¿Quieres guardar el proyecto antes de salir?"));
        if (!proceed) {
            event->ignore();
            return;
        }
    }
    saveUiState();
    saveSettings();
    removeRecoveryFile();
    event->accept();
}
