#include "ui/MainWindow.h"
#include "ui/LetterIndex.h"
#include "core/ArtistNormalizer.h"
#include "app/I18n.h"
#include "core/Duplicates.h"
#include "ui/ListTools.h"
#include "ui/NormalizeDialog.h"
#include "ui/ProgressCount.h"

#include <QDialogButtonBox>
#include <QFormLayout>
#include <QAction>
#include <QActionGroup>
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
#include <QLineEdit>
#include <QShortcut>
#include <QLabel>
#include <QMenu>
#include <QMenuBar>
#include <QMessageBox>
#include <QMimeData>
#include <QPainter>
#include <QPixmap>
#include <QToolButton>
#include <QProgressBar>
#include <QPointer>
#include <QProgressDialog>
#include <memory>
#include <QPushButton>
#include <QSet>
#include <QSettings>
#include <QSignalBlocker>
#include <QSplitter>
#include <QStandardPaths>
#include <QStatusBar>
#include <QTableView>
#include <QThread>
#include <QTimer>
#include <QButtonGroup>
#include <QToolBar>
#include <QUrl>
#include <QVBoxLayout>

#include <algorithm>
#include <functional>

#include "app/AppPaths.h"
#include "core/ImportWorker.h"
#include "core/ProjectFile.h"
#include "core/TagIO.h"
#include "ui/AdaptiveLayout.h"
#include "ui/ConverterDialog.h"
#include "ui/MusicBrainzDialog.h"
#include "ui/RemoveConfirmDialog.h"
#include "ui/ReportDialog.h"
#include "ui/SaveDialog.h"
#include "ui/SettingsDialog.h"
#include "ui/TaskProgressDialog.h"
#include "ui/TrackEditorWidget.h"
#include "ui/TrackListDelegate.h"
#include "ui/TrackTableModel.h"
#include "ui/UiIcons.h"
#include "ui/UiTheme.h"

using Export::pathKey;

namespace {
constexpr int kSyncImportThreshold = 20;  // mas archivos -> lectura en segundo plano
constexpr int kCoverDelayMs = 120;        // retardo al leer portada al navegar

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

    m_project = new ProjectController(*this, this);
    m_export = new ExportController(*this, this);

    QString dictError;
    initRomanizer(&dictError);

    configureMusicBrainz();

    buildUi();
    buildActions();
    restoreUiState();
    connect(UiTheme::notifier(), &UiTheme::Notifier::appearanceChanged,
            this, &MainWindow::onAppearanceChanged);
    onAppearanceChanged();
    setTableView(m_settings.tableView);
    updateChips();
    m_project->updateRecentMenu();
    updateWindowTitle();
    m_project->updateAutoSaveTimer();
    updateActions();

    if (!m_romanizerReady) {
        QTimer::singleShot(300, this, [this, dictError]() {
            QMessageBox::warning(
                this, I18n::t("Diccionario no encontrado"),
                I18n::t("La conversión a romaji no estará disponible porque no se encontró el diccionario de MeCab (ipadic).\n\n%1\n\n"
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
    // Pulsar el nombre de una columna ordena; al pulsar otra vez se invierte.
    // Sin indicador inicial para respetar el orden en que se cargan las pistas.
    m_table->horizontalHeader()->setSortIndicator(-1, Qt::AscendingOrder);
    m_table->setSortingEnabled(true);
    m_table->horizontalHeader()->setSortIndicatorClearable(true);
    connect(m_model, &QAbstractItemModel::layoutChanged, this, [this]() {
        rebuildCounts(); // los indicadores por fila cambian de posicion
        refreshEditor();
        if (currentRow() >= 0)
            m_table->scrollTo(m_model->index(currentRow(), TrackTableModel::ColFile));
    });
    m_table->setToolTip(I18n::t("Arrastra archivos o carpetas de audio aquí, o usa «Añadir archivos…».\n"
                                       "Selecciona una pista para editarla; selecciona varias (Ctrl/Mayús) para convertir solo la selección.\n"
                                       "Suprimir: quita las pistas seleccionadas de la lista (no borra archivos).\n"
                                       "Ctrl+Tab / Shift+Tab: pista siguiente / anterior."));
    m_table->setContextMenuPolicy(Qt::CustomContextMenu);
    connect(m_table, &QWidget::customContextMenuRequested, this, &MainWindow::onTableContextMenu);
    // Suprimir solo actúa cuando el foco está en la tabla (no mientras se
    // escribe en un campo del editor).
    m_table->installEventFilter(this);
    m_table->viewport()->installEventFilter(this);

    m_editor = new TrackEditorWidget;
    m_cells = m_table->itemDelegate();
    m_cards = new TrackListDelegate(&m_tracks, m_table);
    m_cards->setShowCovers(m_settings.listCovers);
    m_table->setFrameShape(QFrame::NoFrame);
    m_table->setMouseTracking(true);

    auto *listPane = new QWidget;
    listPane->setObjectName(QStringLiteral("listPane"));
    auto *central = new QWidget;
    auto *centralLayout = new QVBoxLayout(central);
    centralLayout->setContentsMargins(0, 0, 0, 0);
    auto *listLayout = new QVBoxLayout(listPane);
    listLayout->setContentsMargins(10, 10, 6, 0);
    listLayout->setSpacing(8);
    m_trackSearch = new QLineEdit;
    m_trackSearch->setObjectName(QStringLiteral("trackSearch"));
    m_trackSearch->setPlaceholderText(I18n::t("Buscar canciones (Ctrl+F)"));
    m_trackSearch->setClearButtonEnabled(true);
    m_trackSearch->setToolTip(I18n::t("Busca por archivo, título, artista o álbum"));
    m_trackSearch->addAction(UiIcons::icon(UiIcons::Glyph::Search), QLineEdit::LeadingPosition);
    listLayout->addWidget(m_trackSearch);

    // Filtros rapidos y orden (en la vista de tabla se ordena por columnas).
    auto *chips = new QHBoxLayout;
    chips->setSpacing(6);
    m_filters = new QButtonGroup(this);
    for (int i = 0; i < 4; ++i) {
        auto *chip = new QToolButton;
        chip->setObjectName(QStringLiteral("filterChip%1").arg(i));
        chip->setCheckable(true);
        chip->setChecked(i == 0);
        chip->setProperty("chip", true);
        m_filters->addButton(chip, i);
        chips->addWidget(chip);
    }
    connect(m_filters, &QButtonGroup::idClicked, this, [this]() { filterTracks(); });
    chips->addStretch(1);
    auto *sort = new QToolButton;
    sort->setObjectName(QStringLiteral("sortButton"));
    sort->setText(I18n::t("Ordenar"));
    sort->setIcon(UiIcons::icon(UiIcons::Glyph::Sort));
    sort->setToolButtonStyle(Qt::ToolButtonTextBesideIcon);
    sort->setPopupMode(QToolButton::InstantPopup);
    sort->setProperty("chip", true);
    auto *sortMenu = new QMenu(sort);
    // Criterio (-1 es el orden de carga) y sentido, con la opcion activa marcada.
    const std::pair<int, QString> columns[] = {
        { -1, I18n::t("Orden de carga") },
        { TrackTableModel::ColFile, I18n::t("Archivo") },
        { TrackTableModel::ColTitle, I18n::t("Título") },
        { TrackTableModel::ColArtist, I18n::t("Artista") },
        { TrackTableModel::ColAlbum, I18n::t("Álbum") },
        { TrackTableModel::ColState, I18n::t("Estado") }
    };
    auto *columnGroup = new QActionGroup(sortMenu);
    for (const auto &[column, name] : columns) {
        QAction *action = sortMenu->addAction(name);
        action->setData(column);
        action->setCheckable(true);
        columnGroup->addAction(action);
        connect(action, &QAction::triggered, this, [this, column = column]() {
            m_table->sortByColumn(column, m_table->horizontalHeader()->sortIndicatorOrder());
        });
    }
    sortMenu->addSeparator();
    auto *orderGroup = new QActionGroup(sortMenu);
    const auto addOrder = [this, sortMenu, orderGroup](const QString &name, const char *id,
                                                       Qt::SortOrder order) {
        QAction *action = sortMenu->addAction(name);
        action->setObjectName(QLatin1String(id));
        action->setCheckable(true);
        orderGroup->addAction(action);
        connect(action, &QAction::triggered, this, [this, order]() {
            m_table->sortByColumn(m_table->horizontalHeader()->sortIndicatorSection(), order);
        });
        return action;
    };
    QAction *ascending = addOrder(I18n::t("Ascendente (A-Z)"), "actionSortAscending",
                                  Qt::AscendingOrder);
    QAction *descending = addOrder(I18n::t("Descendente (Z-A)"), "actionSortDescending",
                                   Qt::DescendingOrder);
    connect(sortMenu, &QMenu::aboutToShow, this, [this, columnGroup, ascending, descending]() {
        const QHeaderView *header = m_table->horizontalHeader();
        for (QAction *action : columnGroup->actions())
            action->setChecked(action->data().toInt() == header->sortIndicatorSection());
        const bool sorted = header->sortIndicatorSection() >= 0;
        (header->sortIndicatorOrder() == Qt::AscendingOrder ? ascending : descending)->setChecked(true);
        ascending->setEnabled(sorted);
        descending->setEnabled(sorted);
    });
    sort->setMenu(sortMenu);
    m_sortButton = sort;
    chips->addWidget(sort);
    listLayout->addLayout(chips);
    m_letterIndex = new LetterIndex(
        [this]() { return m_letterRows; },
        [this](int row) {
            selectRow(row);
            m_table->scrollTo(m_model->index(row, TrackTableModel::ColFile),
                              QAbstractItemView::PositionAtTop);
            m_letterIndex->update();
        });
    m_letterIndex->setObjectName(QStringLiteral("trackIndex"));
    m_letterIndex->follow(m_table, [this]() { return m_table->horizontalHeader()->sortIndicatorSection(); });
    m_letterIndex->hide();
    auto *listRow = new QHBoxLayout;
    listRow->setSpacing(2);
    listRow->addWidget(m_table, 1);
    listRow->addWidget(m_letterIndex);
    listLayout->addLayout(listRow, 1);
    // Se crea con la lista ya montada: asi el foco y el tabulador la recorren
    // antes que el editor.
    m_layout = new AdaptiveLayout(listPane, m_table, m_editor, this);
    centralLayout->addWidget(m_layout, 1);
    setCentralWidget(central);
    connect(m_trackSearch, &QLineEdit::textChanged, this, &MainWindow::filterTracks);
    auto *find = new QShortcut(QKeySequence::Find, this);
    connect(find, &QShortcut::activated, this, [this]() { ListTools::focusSearch(m_trackSearch); });
    // Las filas ocultas se vuelven a calcular al cambiar la lista o su orden.
    connect(m_model, &QAbstractItemModel::rowsInserted, this, &MainWindow::filterTracks);
    connect(m_model, &QAbstractItemModel::rowsRemoved, this, &MainWindow::filterTracks);
    connect(m_model, &QAbstractItemModel::modelReset, this, &MainWindow::filterTracks);
    connect(m_model, &QAbstractItemModel::layoutChanged, this, &MainWindow::filterTracks);
    m_letterTimer = new QTimer(this);
    m_letterTimer->setSingleShot(true);
    connect(m_letterTimer, &QTimer::timeout, this, &MainWindow::refreshLetterIndex);
    connect(m_model, &QAbstractItemModel::dataChanged, m_letterTimer, qOverload<>(&QTimer::start));
    connect(m_table->horizontalHeader(), &QHeaderView::sortIndicatorChanged, m_letterTimer,
            qOverload<>(&QTimer::start));

    // En ventanas estrechas el editor se abre al pulsar (o Intro en) una pista;
    // con Ctrl o Mayus se esta seleccionando varias y no se abre.
    const auto openEditor = [this]() {
        if (!(QApplication::keyboardModifiers() & (Qt::ControlModifier | Qt::ShiftModifier))
            && currentRow() >= 0)
            m_layout->openPanel();
    };
    connect(m_table, &QAbstractItemView::clicked, this, openEditor);
    connect(m_table, &QAbstractItemView::activated, this, openEditor);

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
    connect(m_editor, &TrackEditorWidget::revertCoverRequested, this, &MainWindow::onCoverRevertRequested);
    connect(m_editor, &TrackEditorWidget::addNameRequested, this, &MainWindow::addPreferredName);
    connect(m_editor, &TrackEditorWidget::addCorrectionRequested, this, &MainWindow::addCorrectionFor);

    // La barra de abajo solo aparece mientras hay un aviso que mostrar: los
    // recuentos ya estan en los filtros de la lista.
    connect(statusBar(), &QStatusBar::messageChanged, this,
            [this](const QString &text) { statusBar()->setVisible(!text.isEmpty()); });
    showStatus(I18n::t("Listo. Añade archivos de audio o arrástralos a la ventana."), 10000);
}

void MainWindow::buildActions()
{
    auto *toolbar = addToolBar(I18n::t("Principal"));
    toolbar->setObjectName(QStringLiteral("mainToolBar"));
    toolbar->setMovable(false);
    toolbar->setFloatable(false);
    toolbar->setToolButtonStyle(Qt::ToolButtonTextBesideIcon);

    // Proyectos: guardar/reabrir la sesion completa (pistas, ediciones, estado).
    m_actNewProject = new QAction(I18n::t("Nuevo proyecto"), this);
    m_actNewProject->setObjectName(QStringLiteral("actionNewProject"));
    m_actNewProject->setToolTip(I18n::t("Empezar una sesión nueva vacía"));
    connect(m_actNewProject, &QAction::triggered, m_project, &ProjectController::newProject);

    m_actOpenProject = new QAction(I18n::t("Abrir proyecto…"), this);
    m_actOpenProject->setObjectName(QStringLiteral("actionOpenProject"));
    m_actOpenProject->setShortcut(QKeySequence(QStringLiteral("Ctrl+Alt+O")));
    m_actOpenProject->setToolTip(I18n::t("Abrir un proyecto (.mmproj) para continuar donde lo dejaste — Ctrl+Alt+O"));
    connect(m_actOpenProject, &QAction::triggered, m_project, &ProjectController::open);

    m_actSaveProject = new QAction(I18n::t("Guardar proyecto"), this);
    m_actSaveProject->setObjectName(QStringLiteral("actionSaveProject"));
    m_actSaveProject->setShortcut(QKeySequence(QStringLiteral("Ctrl+Shift+S")));
    m_actSaveProject->setToolTip(I18n::t("Guardar las pistas, los cambios y el estado en un proyecto (.mmproj) — Ctrl+Shift+S"));
    connect(m_actSaveProject, &QAction::triggered, m_project, &ProjectController::saveFromMenu);

    m_actSaveProjectAs = new QAction(I18n::t("Guardar proyecto como…"), this);
    m_actSaveProjectAs->setObjectName(QStringLiteral("actionSaveProjectAs"));
    m_actSaveProjectAs->setToolTip(I18n::t("Guardar el proyecto en otro archivo (.mmproj)"));
    connect(m_actSaveProjectAs, &QAction::triggered, m_project, &ProjectController::saveAsFromMenu);

    auto *recentMenu = new QMenu(I18n::t("Abrir reciente"), this);
    recentMenu->setObjectName(QStringLiteral("recentProjectsMenu"));
    m_project->setRecentMenu(recentMenu);

    m_actAddFiles = new QAction(I18n::t("Añadir archivos…"), this);
    m_actAddFiles->setShortcut(QKeySequence::Open);
    m_actAddFiles->setToolTip(I18n::t("Añadir archivos de audio (MP3, FLAC, WAV, OGG, Opus, M4A/MP4) — Ctrl+O"));
    connect(m_actAddFiles, &QAction::triggered, this, &MainWindow::onAddFiles);

    m_actAddFolder = new QAction(I18n::t("Añadir carpeta…"), this);
    m_actAddFolder->setShortcut(QKeySequence(QStringLiteral("Ctrl+Shift+O")));
    m_actAddFolder->setToolTip(I18n::t("Añadir todos los archivos de audio de una carpeta y sus subcarpetas — Ctrl+Shift+O"));
    connect(m_actAddFolder, &QAction::triggered, this, &MainWindow::onAddFolder);

    m_actClear = new QAction(I18n::t("Vaciar lista"), this);
    m_actClear->setToolTip(I18n::t("Quitar todas las pistas de la lista (no borra archivos)"));
    connect(m_actClear, &QAction::triggered, this, &MainWindow::onClearList);

    m_actDetect = new QAction(I18n::t("Detectar japonés"), this);
    m_actDetect->setShortcut(QKeySequence(QStringLiteral("Ctrl+D")));
    m_actDetect->setToolTip(I18n::t("Analizar las pistas cargadas en busca de kana o kanji — Ctrl+D"));
    connect(m_actDetect, &QAction::triggered, this, &MainWindow::onDetectClicked);

    m_actMusicBrainz = new QAction(I18n::t("MusicBrainz…"), this);
    m_actMusicBrainz->setShortcut(QKeySequence(QStringLiteral("Ctrl+M")));
    m_actMusicBrainz->setToolTip(I18n::t(
        "Busca en MusicBrainz usando las etiquetas actuales de las pistas seleccionadas\n"
        "(si no hay selección, de todas las cargadas).\n"
        "Si hay una única coincidencia fiable la aplica directamente; si hay dudas abre\n"
        "un diálogo para elegir y, si no encuentra nada, la búsqueda manual. — Ctrl+M"));
    connect(m_actMusicBrainz, &QAction::triggered, this, &MainWindow::onMusicBrainz);

    m_actUndoMb = new QAction(I18n::t("Deshacer MusicBrainz"), this);
    m_actUndoMb->setToolTip(I18n::t("Restaurar los campos anteriores a la aplicación de MusicBrainz (solo en memoria)"));
    m_actUndoMb->setVisible(false);
    connect(m_actUndoMb, &QAction::triggered, this, &MainWindow::onUndoMusicBrainz);

    m_actConvert = new QAction(I18n::t("Convertir a romaji"), this);
    m_actConvert->setShortcut(QKeySequence(QStringLiteral("Ctrl+R")));
    m_actConvert->setToolTip(I18n::t(
        "Convierte a romaji los campos con japonés de todas las pistas cargadas.\n"
        "Si seleccionas varias pistas (Ctrl/Mayús), se limita a la selección.\n"
        "Sin «Omitir revisión»: rellena los campos para que los revises y luego guardes.\n"
        "Con «Omitir revisión»: pide el destino y crea los archivos nuevos directamente."));
    m_actConvert->setVisible(false);
    connect(m_actConvert, &QAction::triggered, this, &MainWindow::onConvertClicked);

    m_actConvertFormat = new QAction(I18n::t("Convertir formato…"), this);
    m_actConvertFormat->setObjectName(QStringLiteral("actionConvertFormat"));
    m_actConvertFormat->setToolTip(I18n::t(
        "Convierte el audio a otro formato (MP3, FLAC, WAV, OGG Vorbis, Opus o M4A/AAC) con perfiles "
        "simplificados (máxima calidad / equilibrado / reducido) u opciones avanzadas.\n"
        "Actúa sobre las pistas seleccionadas si hay 2 o más; si no, sobre todas las cargadas.\n"
        "Las etiquetas y la portada se copian al archivo convertido; el original no se modifica."));
    connect(m_actConvertFormat, &QAction::triggered, m_export, &ExportController::convertFormat);

    m_actNormalize = new QAction(I18n::t("Normalizar artistas…"), this);
    m_actNormalize->setObjectName(QStringLiteral("actionNormalize"));
    m_actNormalize->setToolTip(I18n::t(
        "Unifica las distintas formas de escribir un mismo artista, artista del álbum o compositor\n"
        "en toda la lista. Disponible después de convertir a romaji."));
    connect(m_actNormalize, &QAction::triggered, this, &MainWindow::onNormalizeArtists);

    m_actUndo = new QAction(I18n::t("Deshacer conversión"), this);
    m_actUndo->setShortcut(QKeySequence(QStringLiteral("Ctrl+Shift+Z")));
    m_actUndo->setToolTip(I18n::t("Devolver los campos convertidos a sus valores anteriores (solo en memoria; Ctrl+Shift+Z)"));
    connect(m_actUndo, &QAction::triggered, this, &MainWindow::onUndoConversion);

    m_actSave = new QAction(I18n::t("Guardar como nuevos archivos…"), this);
    m_actSave->setShortcut(QKeySequence::Save);
    m_actSave->setToolTip(I18n::t("Crear archivos nuevos con los cambios. Los originales nunca se modifican — Ctrl+S"));
    connect(m_actSave, &QAction::triggered, m_export, &ExportController::saveAsNew);

    m_actSettings = new QAction(I18n::t("Ajustes…"), this);
    m_actSettings->setShortcut(QKeySequence(QStringLiteral("Ctrl+,")));
    connect(m_actSettings, &QAction::triggered, this, &MainWindow::onSettings);

    // Accesibilidad: escala de fuente e iconos.
    m_actFontIncrease = new QAction(I18n::t("Aumentar tamaño de fuente"), this);
    m_actFontIncrease->setObjectName(QStringLiteral("actionFontIncrease"));
    m_actFontDecrease = new QAction(I18n::t("Disminuir tamaño de fuente"), this);
    m_actFontDecrease->setObjectName(QStringLiteral("actionFontDecrease"));
    m_actFontReset = new QAction(I18n::t("Tamaño de fuente normal"), this);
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

    m_actIconIncrease = new QAction(I18n::t("Aumentar tamaño de iconos"), this);
    m_actIconIncrease->setObjectName(QStringLiteral("actionIconIncrease"));
    m_actIconDecrease = new QAction(I18n::t("Disminuir tamaño de iconos"), this);
    m_actIconDecrease->setObjectName(QStringLiteral("actionIconDecrease"));
    m_actIconReset = new QAction(I18n::t("Tamaño de iconos normal"), this);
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
    m_actRemove = new QAction(I18n::t("Quitar de la lista"), this);
    m_actRemove->setShortcut(QKeySequence::Delete);
    m_actRemove->setShortcutContext(Qt::WidgetShortcut);
    m_actRemove->setToolTip(I18n::t("Quitar las pistas seleccionadas de la lista (no borra archivos) — Supr"));
    connect(m_actRemove, &QAction::triggered, this, &MainWindow::removeSelectedFromList);
    m_table->addAction(m_actRemove);

    // Navegación entre pistas como si fueran pestañas.
    m_actNextTrack = new QAction(I18n::t("Siguiente pista"), this);
    m_actNextTrack->setShortcuts({ QKeySequence(QStringLiteral("Ctrl+Tab")),
                                   QKeySequence(QStringLiteral("Ctrl+PgDown")) });
    connect(m_actNextTrack, &QAction::triggered, this, [this]() { selectRelativeTrack(1); });
    addAction(m_actNextTrack);

    m_actPrevTrack = new QAction(I18n::t("Pista anterior"), this);
    {
        QList<QKeySequence> seqs;
        // Shift+Tab llega como Backtab con Shift pulsado.
        for (const QString &s : { QStringLiteral("Shift+Tab"), QStringLiteral("Shift+Backtab"),
                                  QStringLiteral("Ctrl+PgUp") }) {
            const QKeySequence seq(s);
            if (!seq.isEmpty() && !seqs.contains(seq))
                seqs << seq;
        }
        m_actPrevTrack->setShortcuts(seqs);
    }
    connect(m_actPrevTrack, &QAction::triggered, this, [this]() { selectRelativeTrack(-1); });
    addAction(m_actPrevTrack);

    // En la barra, texto corto junto a su icono; los menus conservan el nombre
    // completo y la descripcion emergente explica cada accion.
    const auto decorate = [](QAction *action, UiIcons::Glyph glyph, const QString &shortText) {
        action->setIcon(UiIcons::icon(glyph));
        action->setIconText(shortText);
        action->setIconVisibleInMenu(false);
    };
    decorate(m_actAddFiles, UiIcons::Glyph::AddFiles, I18n::t("Archivos"));
    decorate(m_actAddFolder, UiIcons::Glyph::AddFolder, I18n::t("Carpeta"));
    decorate(m_actDetect, UiIcons::Glyph::Detect, I18n::t("Detectar"));
    decorate(m_actConvert, UiIcons::Glyph::Romaji, QStringLiteral("Romaji"));
    decorate(m_actNormalize, UiIcons::Glyph::Normalize, I18n::t("Normalizar"));
    decorate(m_actMusicBrainz, UiIcons::Glyph::MusicBrainz, QStringLiteral("MusicBrainz"));
    decorate(m_actConvertFormat, UiIcons::Glyph::ConvertFormat, I18n::t("Formato"));
    decorate(m_actUndo, UiIcons::Glyph::Undo, I18n::t("Deshacer"));
    decorate(m_actUndoMb, UiIcons::Glyph::Undo, I18n::t("Deshacer MusicBrainz"));
    decorate(m_actSave, UiIcons::Glyph::Save, I18n::t("Guardar"));
    decorate(m_actSettings, UiIcons::Glyph::Settings, I18n::t("Ajustes"));
    // El boton principal va tintado de azul, como su icono.
    m_actConvert->setIcon(UiIcons::icon(UiIcons::Glyph::Romaji, UiTheme::accentTextColor()));
    m_actSettings->setToolTip(I18n::t("Ajustes — Ctrl+,"));

    // Grupos: cargar | japones | datos y formato ... deshacer y guardar | ajustes.
    auto *add = new QToolButton;
    add->setObjectName(QStringLiteral("addButton"));
    add->setText(I18n::t("Añadir"));
    add->setIcon(UiIcons::icon(UiIcons::Glyph::Plus));
    add->setToolButtonStyle(Qt::ToolButtonTextBesideIcon);
    add->setPopupMode(QToolButton::InstantPopup);
    add->setToolTip(I18n::t("Añadir archivos (Ctrl+O) o una carpeta (Ctrl+Shift+O)"));
    auto *addMenu = new QMenu(add);
    addMenu->addAction(m_actAddFiles);
    addMenu->addAction(m_actAddFolder);
    add->setMenu(addMenu);
    toolbar->addWidget(add);
    toolbar->addSeparator();
    toolbar->addAction(m_actConvert);
    m_omitReview = new QAction(I18n::t("Omitir revisión"), this);
    m_omitReview->setObjectName(QStringLiteral("actionOmitReview"));
    m_omitReview->setCheckable(true);
    m_omitReview->setChecked(m_settings.omitReview);
    m_omitReview->setToolTip(I18n::t(
        "Si está marcado, «Convertir a romaji» pide el destino y crea los archivos nuevos directamente, "
        "sin revisar antes cada campo."));
    connect(m_omitReview, &QAction::toggled, this, &MainWindow::onOmitReviewToggled);
    toolbar->addAction(m_actNormalize);
    toolbar->addSeparator();
    toolbar->addAction(m_actMusicBrainz);
    toolbar->addAction(m_actConvertFormat);

    auto *spacer = new QWidget;
    spacer->setSizePolicy(QSizePolicy::Expanding, QSizePolicy::Preferred);
    toolbar->addWidget(spacer);
    toolbar->addAction(m_actUndo);
    toolbar->addAction(m_actUndoMb);
    toolbar->addAction(m_actSave);
    toolbar->addSeparator();
    toolbar->addAction(m_actSettings);

    if (auto *convert = qobject_cast<QToolButton *>(toolbar->widgetForAction(m_actConvert))) {
        // La flecha reune lo que acompaña a la conversion.
        auto *romajiMenu = new QMenu(convert);
        romajiMenu->addAction(m_omitReview);
        romajiMenu->addAction(m_actDetect);
        convert->setMenu(romajiMenu);
        convert->setPopupMode(QToolButton::MenuButtonPopup);
        UiTheme::markPrimary(convert);
    }
    if (auto *settings = qobject_cast<QToolButton *>(toolbar->widgetForAction(m_actSettings))) {
        settings->setToolButtonStyle(Qt::ToolButtonIconOnly);
        settings->setAccessibleName(I18n::t("Ajustes"));
    }

    // En ventanas estrechas los botones que no caben pasan a un desplegable. Su
    // flecha estandar es oscura y no se ve con tema oscuro: se dibuja otra.
    if (auto *more = toolbar->findChild<QToolButton *>(QStringLiteral("qt_toolbar_ext_button"))) {
        QPixmap arrow(32, 32);
        arrow.fill(Qt::transparent);
        QPainter painter(&arrow);
        QFont font = painter.font();
        font.setPixelSize(30);
        painter.setFont(font);
        painter.setPen(palette().color(QPalette::ButtonText));
        painter.drawText(arrow.rect(), Qt::AlignCenter, QStringLiteral("»"));
        painter.end();
        more->setIcon(QIcon(arrow));
        more->setToolTip(I18n::t("Más acciones"));
    }

    // Menu Archivo (descubribilidad y accesibilidad).
    QMenu *fileMenu = menuBar()->addMenu(I18n::t("&Archivo"));
    fileMenu->addAction(m_actNewProject);
    fileMenu->addAction(m_actOpenProject);
    fileMenu->addMenu(findChild<QMenu *>(QStringLiteral("recentProjectsMenu")));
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
    fileMenu->addAction(m_omitReview);
    fileMenu->addAction(m_actNormalize);
    fileMenu->addAction(m_actConvertFormat);
    fileMenu->addAction(m_actUndo);
    fileMenu->addAction(m_actUndoMb);
    fileMenu->addSeparator();
    fileMenu->addAction(m_actSave);
    fileMenu->addSeparator();
    fileMenu->addAction(m_actSettings);
    fileMenu->addSeparator();
    QAction *quit = fileMenu->addAction(I18n::t("Salir"));
    quit->setShortcut(QKeySequence::Quit);
    connect(quit, &QAction::triggered, this, &QWidget::close);

    QMenu *editMenu = menuBar()->addMenu(I18n::t("&Edición"));
    editMenu->addAction(m_actRemove);
    editMenu->addSeparator();
    editMenu->addAction(m_actNextTrack);
    editMenu->addAction(m_actPrevTrack);

    QMenu *viewMenu = menuBar()->addMenu(I18n::t("&Ver"));
    m_actTableView = viewMenu->addAction(I18n::t("Lista detallada (tabla)"));
    m_actTableView->setObjectName(QStringLiteral("actionTableView"));
    m_actTableView->setCheckable(true);
    m_actTableView->setChecked(m_settings.tableView);
    connect(m_actTableView, &QAction::toggled, this, [this](bool on) {
        m_settings.tableView = on;
        setTableView(on);
        saveSettings();
    });
    viewMenu->addSeparator();
    viewMenu->addAction(m_actFontIncrease);
    viewMenu->addAction(m_actFontDecrease);
    viewMenu->addAction(m_actFontReset);
    viewMenu->addSeparator();
    viewMenu->addAction(m_actIconIncrease);
    viewMenu->addAction(m_actIconDecrease);
    viewMenu->addAction(m_actIconReset);
    viewMenu->addSeparator();
    QAction *appearance = viewMenu->addAction(I18n::t("Apariencia…"));
    connect(appearance, &QAction::triggered, this, &MainWindow::onSettings);

    QMenu *helpMenu = menuBar()->addMenu(I18n::t("A&yuda"));
    QAction *about = helpMenu->addAction(I18n::t("Acerca de MetaMusic Editor"));
    about->setObjectName(QStringLiteral("actionAbout"));
    about->setMenuRole(QAction::AboutRole);
    connect(about, &QAction::triggered, this, &MainWindow::showAbout);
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
    out.setValue(QStringLiteral("splitter"), m_layout->splitterState());
    out.endGroup();
}

void MainWindow::saveSettings()
{
    m_settings.omitReview = m_omitReview && m_omitReview->isChecked();
    m_settings.save();
}

bool MainWindow::initRomanizer(QString *error)
{
    const QString dir = AppPaths::resolveDictionary(m_settings.dictDir);
    QString problem;
    m_romanizerReady = m_chain.configure({ m_settings.engines, m_settings.style, m_settings.googleWebUrl,
                                           m_settings.googleUserAgent, m_settings.googleCloudProject, dir },
                                         &problem);
    const bool wantsDictionary = std::any_of(m_settings.engines.cbegin(), m_settings.engines.cend(),
                                             [](const EngineSetting &e) {
                                                 return e.enabled && e.engine == RomanizationEngine::Local;
                                             });
    if (!wantsDictionary || !m_chain.dictionaryDir().isEmpty())
        return m_romanizerReady;
    if (error) {
        *error = !dir.isEmpty() ? problem
                 : m_settings.dictDir.isEmpty()
                     ? I18n::t("No se encontró la carpeta ipadic en ninguna ubicación conocida.")
                     : I18n::t("La carpeta configurada «%1» no es un diccionario válido.").arg(m_settings.dictDir);
    }
    return false;
}

QString MainWindow::fileFilter() const
{
    return I18n::t("Archivos de audio (*.mp3 *.flac *.wav *.ogg *.opus *.m4a *.mp4);;Todos los archivos (*)");
}

QString MainWindow::defaultOutputFolder() const
{
    if (!m_settings.exportFolder.isEmpty())
        return m_settings.exportFolder;
    if (!m_tracks.isEmpty())
        return QDir(QFileInfo(m_tracks.first().filePath).absolutePath()).filePath(I18n::t("Convertidos"));
    return {};
}

// ---------------------------------------------------------------------------
// Carga de archivos
// ---------------------------------------------------------------------------

void MainWindow::onAddFiles()
{
    const QStringList files = QFileDialog::getOpenFileNames(
        this, I18n::t("Añadir archivos de audio"), m_settings.lastOpenDir, fileFilter());
    if (files.isEmpty())
        return;
    m_settings.lastOpenDir = QFileInfo(files.first()).absolutePath();
    appendPaths(files);
}

void MainWindow::onAddFolder()
{
    const QString dir = QFileDialog::getExistingDirectory(
        this, I18n::t("Añadir carpeta"), m_settings.lastOpenDir);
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
            problems << I18n::t("No existe: %1").arg(raw);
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
            problems << I18n::t("Formato no soportado: %1").arg(fi.fileName());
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
            QMessageBox::warning(this, I18n::t("Añadir archivos"),
                                 I18n::t("No se pudo añadir nada:\n\n%1")
                                     .arg(problems.mid(0, 10).join(QLatin1Char('\n'))));
        return;
    }

    // Lotes grandes: lectura en segundo plano con progreso y Cancelar.
    if (candidates.size() > kSyncImportThreshold) {
        if (!problems.isEmpty()) {
            QStringList shown = problems.mid(0, 12);
            if (problems.size() > shown.size())
                shown << I18n::t("… y %1 más").arg(problems.size() - shown.size());
            QMessageBox::warning(this, I18n::t("Añadir archivos"),
                                 I18n::t("Incidencias:\n%1").arg(shown.join(QLatin1Char('\n'))));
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
        applySortOrder();
        markProjectDirty();
        m_table->resizeColumnToContents(TrackTableModel::ColState);

        showStatus(I18n::t("Se añadieron %1 pista(s).").arg(added.size()));
    }

    if (!problems.isEmpty()) {
        QStringList shown = problems.mid(0, 12);
        if (problems.size() > shown.size())
            shown << I18n::t("… y %1 más").arg(problems.size() - shown.size());
        QMessageBox::warning(this, I18n::t("Algunos archivos no se pudieron añadir"),
                             I18n::t("Se añadieron %1 pista(s).\n\nIncidencias:\n%2")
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

    auto *progress = new TaskProgressDialog(I18n::t("Leyendo etiquetas"), candidates.size(), this);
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
        applySortOrder();
        markProjectDirty();
        m_table->resizeColumnToContents(TrackTableModel::ColState);
        showStatus(result.cancelled
                       ? I18n::t("Lectura cancelada: se añadieron %1 pista(s).").arg(result.tracks.size())
                       : I18n::t("Se añadieron %1 pista(s).").arg(result.tracks.size()));
    } else if (result.cancelled) {
        showStatus(I18n::t("Lectura cancelada."));
    }

    if (!result.problems.isEmpty()) {
        QStringList shown = result.problems.mid(0, 12);
        if (result.problems.size() > shown.size())
            shown << I18n::t("… y %1 más").arg(result.problems.size() - shown.size());
        QMessageBox::warning(this, I18n::t("Algunos archivos no se pudieron añadir"),
                             I18n::t("Se añadieron %1 pista(s).\n\nIncidencias:\n%2")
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
    for (const QModelIndex &i : idx) {
        if (!m_table->isRowHidden(i.row())) // Ctrl+A tambien marca las ocultas
            rows << i.row();
    }
    std::sort(rows.begin(), rows.end());
    rows.erase(std::unique(rows.begin(), rows.end()), rows.end());
    return rows;
}

void MainWindow::updateChips()
{
    if (!m_filters)
        return;
    m_filters->button(0)->setText(I18n::t("Todas %1").arg(m_tracks.size()));
    m_filters->button(1)->setText(I18n::t("Japonés %1").arg(m_counts.withJp));
    // Cada pista cuenta en un solo grupo: los tres suman «Todas».
    m_filters->button(2)->setText(I18n::t("Modificadas %1").arg(m_counts.modifiedNoJp));
    m_filters->button(3)->setText(I18n::t("Sin cambios %1")
                                      .arg(m_tracks.size() - m_counts.withJp - m_counts.modifiedNoJp));
    m_filters->button(1)->setToolTip(I18n::t("Aún tienen kana o kanji"));
    m_filters->button(2)->setToolTip(I18n::t("Con cambios sin guardar y sin japonés pendiente"));
    m_filters->button(3)->setToolTip(I18n::t("Sin japonés y sin cambios pendientes"));
}

void MainWindow::setTableView(bool table)
{
    QHeaderView *header = m_table->horizontalHeader();
    for (int column = 0; column < TrackTableModel::ColCount; ++column)
        m_table->setColumnHidden(column, !table && column != TrackTableModel::ColFile);
    header->setVisible(table);
    header->setSectionResizeMode(TrackTableModel::ColFile,
                                 table ? QHeaderView::Interactive : QHeaderView::Stretch);
    if (table)
        m_table->setColumnWidth(TrackTableModel::ColFile, 190);
    m_table->setItemDelegate(table ? m_cells : static_cast<QAbstractItemDelegate *>(m_cards));
    m_table->setAlternatingRowColors(table);
    // En dos lineas la fila seleccionada la pinta el delegado, con un tinte suave.
    m_table->setStyleSheet(table ? QString()
                                 : QStringLiteral("QTableView { selection-background-color: transparent; }"));
    m_sortButton->setVisible(!table);
    onAppearanceChanged();
    m_layout->updateMode();
}

void MainWindow::refreshLetterIndex()
{
    const QHeaderView *header = m_table->horizontalHeader();
    const int column = header->sortIndicatorSection();
    // Con el orden de carga o por estado no hay letras que seguir.
    const bool alphabetical = column >= TrackTableModel::ColFile && column < TrackTableModel::ColCount;
    m_letterRows.clear();
    for (int row = 0; alphabetical && row < m_model->rowCount(); ++row) {
        if (m_table->isRowHidden(row))
            continue;
        const QChar letter = LetterIndex::letterOf(m_model->index(row, column).data().toString());
        if (!letter.isNull() && !m_letterRows.contains(letter))
            m_letterRows.insert(letter, row);
    }
    m_letterIndex->setDescending(header->sortIndicatorOrder() == Qt::DescendingOrder);
    m_letterIndex->setVisible(!m_letterRows.isEmpty());
    m_letterIndex->update();
}

void MainWindow::filterTracks()
{
    const QString query = m_trackSearch->text();
    QItemSelectionModel *selection = m_table->selectionModel();
    bool currentHidden = false;
    for (int row = 0; row < m_model->rowCount(); ++row) {
        QStringList cells;
        for (int column = 0; column < m_model->columnCount(); ++column)
            cells << m_model->index(row, column).data().toString();
        const int chip = m_filters ? m_filters->checkedId() : 0;
        const Track &t = m_tracks.at(row);
        const bool hidden = !ListTools::matches(cells.join(QLatin1Char('\n')), query)
                            || (chip == 1 && !t.hasJapaneseInConvertible())
                            || (chip == 2 && (!t.isModified() || t.hasJapaneseInConvertible()))
                            || (chip == 3 && (t.isModified() || t.hasJapaneseInConvertible()));
        m_table->setRowHidden(row, hidden);
        // Una pista que no se ve no queda seleccionada (ni se borra ni convierte).
        if (hidden && selection->isRowSelected(row)) {
            currentHidden = currentHidden || selection->currentIndex().row() == row;
            selection->select(m_model->index(row, 0),
                              QItemSelectionModel::Deselect | QItemSelectionModel::Rows);
        }
    }
    if (currentHidden) {
        selection->clearCurrentIndex();
        refreshEditor();
    }
    m_letterTimer->start();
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
    if ((flags & (FlagModified | FlagWithJp)) == FlagModified) m_counts.modifiedNoJp += delta;
    if (flags & FlagConverted) m_counts.converted += delta;
    if (flags & FlagMbUndo) m_counts.mbUndo += delta;
}

void MainWindow::applySortOrder()
{
    const QHeaderView *header = m_table->horizontalHeader();
    m_model->sort(header->sortIndicatorSection(), header->sortIndicatorOrder());
}

void MainWindow::resetSortIndicator()
{
    m_table->horizontalHeader()->setSortIndicator(-1, Qt::AscendingOrder);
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
    return m_export->isRunning() || m_importThread != nullptr;
}

void MainWindow::onAppearanceChanged()
{
    if (m_table && m_table->verticalHeader()) {
        const bool table = !m_table->horizontalHeader()->isHidden();
        const int rowHeight = table ? qMax(24, qRound(26.0 * UiTheme::fontScale() / 100.0))
                                    : qMax(48, qRound(56.0 * UiTheme::fontScale() / 100.0));
        m_table->verticalHeader()->setDefaultSectionSize(rowHeight);
        m_table->resizeColumnToContents(TrackTableModel::ColState);
    }
    if (m_editor)
        m_editor->applyAppearance();
    // Este icono lleva el color de acento fijo, que cambia con el tema.
    if (m_actConvert)
        m_actConvert->setIcon(UiIcons::icon(UiIcons::Glyph::Romaji, UiTheme::accentTextColor()));
    if (auto *toolbar = findChild<QToolBar *>(QStringLiteral("mainToolBar"))) {
        const int side = qRound(18.0 * UiTheme::iconScale() / 100.0);
        toolbar->setIconSize(QSize(side, side));
    }
}

void MainWindow::applyScaleChange()
{
    UiTheme::applyAppearance(m_settings.fontScale, m_settings.iconScale);
    m_settings.save();
    showStatus(I18n::t("Fuente: %1 % · iconos: %2 %")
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
    updateChips();
    const bool busy = isBusy();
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
        m_actConvert->setText(I18n::t("Convertir a romaji (selección, %1)").arg(eligibleScope));
        m_actConvert->setIconText(I18n::t("Romaji (selección, %1)").arg(eligibleScope));
        m_actConvert->setEnabled(eligibleScope > 0 && m_romanizerReady && !busy);
    } else {
        m_actConvert->setText(I18n::t("Convertir a romaji (todas, %1)").arg(eligibleAll));
        m_actConvert->setIconText(QStringLiteral("Romaji (%1)").arg(eligibleAll));
        m_actConvert->setEnabled(eligibleAll > 0 && m_romanizerReady && !busy);
    }

    const bool hasContent = !m_tracks.isEmpty() || !m_project->path().isEmpty();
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
    if (m_tracks.isEmpty())
        m_conversionDone = false;
    m_actNormalize->setEnabled((m_conversionDone || converted > 0) && !m_tracks.isEmpty() && !busy);
    if (m_actConvertFormat)
        m_actConvertFormat->setEnabled(!m_tracks.isEmpty() && !busy);
    // Guardar siempre disponible mientras haya pistas: tambien se puede
    // volver a guardar justo despues de guardar.
    m_actSave->setEnabled(!m_tracks.isEmpty() && !busy);
    m_actSave->setText(modified > 0
                           ? I18n::t("Guardar como nuevos archivos (%1)…").arg(modified)
                           : I18n::t("Guardar como nuevos archivos…"));
    m_omitReview->setEnabled(eligibleAll > 0 && !busy);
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
    if (row < 0)
        m_layout->closePanel(); // no queda ninguna pista que editar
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
    m_editor->updateButtons(t);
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

void MainWindow::addPreferredName(const QString &name)
{
    const int found = Duplicates::findName(m_settings.preferredNames, name);
    if (found >= 0) {
        QMessageBox::information(this, I18n::t("Nombres"),
                                 I18n::t("Ese autor ya está en Nombres como «%1».")
                                     .arg(m_settings.preferredNames.at(found)));
        return;
    }
    m_settings.preferredNames << name;
    m_settings.save();
    showStatus(I18n::t("«%1» añadido a Nombres.").arg(name), 10000);
}

void MainWindow::addCorrectionFor(const QString &japanese, const QString &romaji)
{
    QDialog dialog(this);
    dialog.setObjectName(QStringLiteral("addCorrectionDialog"));
    dialog.setWindowTitle(I18n::t("Añadir corrección"));
    auto *form = new QFormLayout(&dialog);
    auto *from = new QLineEdit(japanese);
    from->setObjectName(QStringLiteral("correctionFromEdit"));
    auto *to = new QLineEdit(romaji);
    to->setObjectName(QStringLiteral("correctionToEdit"));
    form->addRow(I18n::t("Japonés:"), from);
    form->addRow(QStringLiteral("Romaji:"), to);
    auto *buttons = new QDialogButtonBox(QDialogButtonBox::Ok | QDialogButtonBox::Cancel);
    buttons->button(QDialogButtonBox::Ok)->setText(I18n::t("Añadir"));
    buttons->button(QDialogButtonBox::Cancel)->setText(I18n::t("Cancelar"));
    form->addRow(buttons);
    connect(buttons, &QDialogButtonBox::rejected, &dialog, &QDialog::reject);
    // Si no se puede guardar, la ventana sigue abierta para corregirlo.
    connect(buttons, &QDialogButtonBox::accepted, &dialog, [&]() {
        const QString source = from->text().trimmed();
        const QString target = to->text().trimmed();
        if (source.isEmpty() || target.isEmpty()) {
            QMessageBox::warning(&dialog, dialog.windowTitle(), I18n::t("Escribe el texto japonés y su romaji."));
            return;
        }
        QList<QPair<QString, QString>> list = Settings::loadCorrections();
        const int found = Duplicates::findCorrection(list, source);
        if (found >= 0) {
            QMessageBox::warning(&dialog, dialog.windowTitle(),
                                 I18n::t("Ya hay una corrección para «%1» → «%2». Se cambia en Ajustes → Correcciones.")
                                     .arg(list.at(found).first, list.at(found).second));
            return;
        }
        list.append({ source, target });
        if (!Settings::saveCorrections(list)) {
            QMessageBox::warning(&dialog, dialog.windowTitle(), I18n::t("No se pudieron guardar las correcciones."));
            return;
        }
        m_romanOptions = m_settings.romanizerOptions();
        showStatus(I18n::t("Corrección añadida: «%1» → «%2».").arg(source, target), 10000);
        dialog.accept();
    });
    (romaji.isEmpty() ? to : from)->setFocus();
    dialog.resize(420, dialog.sizeHint().height());
    dialog.exec();
}

// Los motores que fallaron se omiten y se avisa al terminar.
void MainWindow::showEngineErrors()
{
    const QStringList errors = m_chain.errors();
    if (!errors.isEmpty() && !m_chain.canceled())
        QMessageBox::warning(this, I18n::t("Convertir a romaji"), errors.join(QStringLiteral("\n\n")));
}

QStringList MainWindow::convertFields(TrackFields &fields, const QList<Field> &candidates,
                                      QStringList *notes, QStringList *warnings)
{
    QStringList changed;
    if (!m_romanizerReady)
        return changed;
    // La busqueda de la cancion usa los valores de antes de convertir.
    const TrackFields source = fields;
    for (Field f : candidates) {
        const QString before = Fields::text(fields, f);
        if (before.isEmpty() || !hasJapanese(before))
            continue;
        QStringList w;
        QString after;
        const bool converted = m_chain.convert(source, f, m_romanOptions, &after, &w);
        if (m_chain.canceled() || m_chain.exhausted())
            break; // nada de campos convertidos a medias
        if (warnings) {
            for (const QString &tok : w) {
                const QString note = QStringLiteral("%1: «%2»").arg(Fields::label(f), tok);
                if (!warnings->contains(note))
                    warnings->append(note);
            }
        }
        if (!converted)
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
        QMessageBox::information(this, I18n::t("Convertir a romaji"),
                                 I18n::t("No hay ningún motor disponible. Revisa los motores y el diccionario en Ajustes."));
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
    m_chain.beginOperation();
    QString after;
    QApplication::setOverrideCursor(Qt::WaitCursor);
    const bool converted = m_chain.convert(t.current, field, m_romanOptions, &after, &w);
    QApplication::restoreOverrideCursor();
    showEngineErrors();
    if (!converted) {
        showStatus(I18n::t("No se pudo convertir «%1» a romaji.").arg(before));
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
        showStatus(I18n::t("%1 convertido con avisos: sin lectura fiable para %2").arg(Fields::label(field), w.join(QStringLiteral(", "))), 12000);
}

void MainWindow::onFieldRevertRequested(Field field)
{
    const int row = currentRow();
    if (row < 0)
        return;
    Track &t = m_tracks[row];
    TrackUtil::revertField(t, field);
    // Los botones de pista y disco restauran tambien su total.
    if (field == Field::Track)
        TrackUtil::revertField(t, Field::TrackTotal);
    else if (field == Field::Disc)
        TrackUtil::revertField(t, Field::DiscTotal);
    refreshRowState(row);
    refreshEditor();
    markProjectDirty();
    updateActions();
    showStatus(I18n::t("%1: restaurado el valor original.").arg(Fields::label(field)));
}

void MainWindow::onCoverRevertRequested()
{
    const int row = currentRow();
    if (row < 0 || !m_tracks.at(row).coverStored)
        return;
    TrackUtil::revertCover(m_tracks[row]);
    refreshRowState(row);
    refreshEditor();
    markProjectDirty();
    updateActions();
    showStatus(I18n::t("Restaurada la portada del archivo original."));
}

void MainWindow::showAbout()
{
    const QString text = I18n::t(
        "<h3>%1</h3>"
        "<p>Versión %2</p>"
        "<p>Editor de etiquetas de audio, con conversión de japonés a romaji "
        "y conversión de formatos.</p>"
        "<p>Licencia GPL-3.0-or-later. Usa Qt %3, TagLib, MeCab y FFmpeg.</p>"
        "<p><a href=\"https://github.com/Fullops/MetaMusic_Editor\">"
        "github.com/Fullops/MetaMusic_Editor</a></p>")
        .arg(QApplication::applicationDisplayName().toHtmlEscaped(),
             QApplication::applicationVersion().toHtmlEscaped(),
             QString::fromLatin1(qVersion()));
    QMessageBox::about(this, I18n::t("Acerca de"), text);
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
        showStatus(I18n::t("No hay pistas cargadas."));
        return;
    }
    showStatus(I18n::t("Detección: %1 de %2 pista(s) contienen japonés (kanji en %3); %4 son convertibles con los campos habilitados.")
                   .arg(withJp).arg(m_tracks.size()).arg(tracksWithKanji).arg(eligible), 12000);
}

void MainWindow::onConvertClicked()
{
    if (!m_romanizerReady) {
        QMessageBox::information(this, I18n::t("Convertir a romaji"),
                                 I18n::t("No hay ningún motor disponible. Revisa los motores y el diccionario en Ajustes."));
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

    // Se convierte todo antes de aplicar nada. Con Google puede tardar.
    m_chain.beginOperation();
    std::unique_ptr<QProgressDialog> progress;
    if (m_chain.usesOnline()) {
        progress = std::make_unique<QProgressDialog>(
            I18n::t("Consultando servicios en línea, con pausas de 1 a 5 s entre canciones…"),
            I18n::t("Cancelar"), 0, scope.size(), this);
        showCountInProgress(*progress);
        progress->setWindowModality(Qt::WindowModal);
        progress->setMinimumDuration(500);
        m_chain.setCancelCheck([dialog = QPointer<QProgressDialog>(progress.get())]() {
            return dialog && dialog->wasCanceled();
        });
    }
    // false = el usuario cancelo
    const auto advance = [&progress](int done) {
        if (!progress)
            return true;
        progress->setValue(done);
        return !progress->wasCanceled();
    };

    if (m_omitReview->isChecked()) {
        // ---------------- Modo directo: convertir y guardar sin revisar ----------------
        QList<int> pendingRows;
        QList<int> unchangedRows;
        QList<TrackFields> pendingFields;
        QList<QStringList> pendingNotes;
        QList<QStringList> pendingWarnings;
        for (int i = 0; i < scope.size(); ++i) {
            if (!advance(i))
                return;
            const int row = scope.at(i);
            TrackFields out = m_tracks.at(row).current;
            QStringList notes, warns;
            m_chain.beginTrack();
            const QStringList changed = convertFields(out, fields, &notes, &warns);
            if (m_chain.canceled())
                return;
            if (m_chain.exhausted()) {
                progress.reset();
                QMessageBox::warning(this, I18n::t("Convertir a romaji"),
                                     I18n::t("No se ha guardado nada.\n\n%1")
                                         .arg(m_chain.errors().join(QLatin1Char('\n'))));
                return;
            }
            if (changed.isEmpty()) {
                unchangedRows << row;
                continue;
            }
            pendingRows << row;
            pendingFields << out;
            pendingNotes << notes;
            pendingWarnings << warns;
        }
        progress.reset();
        showEngineErrors();
        // Las que no tenian nada que convertir se guardan solo si se pide.
        if (!unchangedRows.isEmpty()) {
            const auto answer = m_export->askUnchanged(static_cast<int>(pendingRows.size()),
                                                       static_cast<int>(scope.size()));
            if (answer == ExportController::Unchanged::Cancel)
                return;
            if (answer == ExportController::Unchanged::Include) {
                for (int row : std::as_const(unchangedRows)) {
                    // Se respeta el orden de la lista.
                    const auto at = std::lower_bound(pendingRows.begin(), pendingRows.end(), row);
                    const qsizetype pos = at - pendingRows.begin();
                    pendingRows.insert(pos, row);
                    pendingFields.insert(pos, m_tracks.at(row).current);
                    pendingNotes.insert(pos, QStringList());
                    pendingWarnings.insert(pos, QStringList());
                }
            }
        }
        if (pendingRows.isEmpty())
            return;

        ExportNaming init = m_export->namingFromSettings();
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
        m_export->rememberNaming(naming);
        saveSettings();

        QList<ExportItem> items;
        m_export->buildDestinationItems(pendingRows, pendingFields, pendingNotes, pendingWarnings, naming, &items);
        m_export->startExport(items, true);
        return;
    }

    // ---------------- Modo revisión: convertir en memoria ----------------
    int convertedTracks = 0;
    int convertedFields = 0;
    int firstRow = -1;
    QStringList allWarnings;
    for (int i = 0; i < scope.size(); ++i) {
        if (!advance(i))
            break;
        const int row = scope.at(i);
        Track &t = m_tracks[row];
        TrackFields out = t.current;
        QStringList notes, warns;
        m_chain.beginTrack();
        const QStringList changedLabels = convertFields(out, fields, &notes, &warns);
        for (const QString &w : std::as_const(warns)) {
            if (!allWarnings.contains(w))
                allWarnings.append(w);
        }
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
            }
        }
        ++convertedTracks;
        if (firstRow < 0)
            firstRow = row;
        refreshRowState(row);
    }
    progress.reset();
    // Lo ya convertido antes de un fallo se conserva y se puede deshacer.
    showEngineErrors();

    if (convertedTracks == 0 && !m_chain.canceled() && m_chain.errors().isEmpty()) {
        QMessageBox::information(this, I18n::t("Convertir a romaji"),
                                 allWarnings.isEmpty()
                                     ? I18n::t("No se encontró japonés en los campos habilitados de las pistas seleccionadas.")
                                     : I18n::t("No se pudo convertir ningún campo. Sin romanización: %1.")
                                           .arg(allWarnings.join(QStringLiteral("; "))));
        return;
    }

    if (convertedTracks == 0)
        return;
    m_conversionDone = true;
    markProjectDirty();
    if (firstRow >= 0 && currentRow() != firstRow)
        selectRow(firstRow);
    refreshEditor();
    updateActions();
    QString msg = I18n::t("Conversión aplicada a %1 pista(s) (%2 campo(s)). Revisa los valores y pulsa «Guardar como nuevos archivos».")
                      .arg(convertedTracks).arg(convertedFields);
    if (!allWarnings.isEmpty())
        msg += I18n::t(" Avisos: %1.").arg(allWarnings.join(QStringLiteral("; ")));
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
        showStatus(I18n::t("No hay conversiones que deshacer."));
        return;
    }
    markProjectDirty();
    refreshEditor();
    updateActions();
    showStatus(I18n::t("Conversión deshecha en %1 pista(s).").arg(restored), 10000);
}

void MainWindow::onNormalizeArtists()
{
    if (isBusy() || m_tracks.isEmpty())
        return;
    static const Field fields[] = { Field::Artist, Field::AlbumArtist, Field::Composer };
    QStringList values;
    for (const Track &t : std::as_const(m_tracks)) {
        for (Field f : fields)
            values << Fields::text(t.current, f);
    }
    const QList<ArtistNormalizer::Group> groups = ArtistNormalizer::analyze(values, m_settings.preferredNames);
    if (groups.isEmpty()) {
        QMessageBox::information(this, I18n::t("Normalizar artistas"),
                                 I18n::t("No se encontraron autores escritos de formas distintas."));
        return;
    }
    NormalizeDialog dlg(groups, this);
    if (dlg.exec() != QDialog::Accepted)
        return;
    if (dlg.rememberChoices()) {
        for (const QString &name : dlg.chosenNames())
            ArtistNormalizer::remember(m_settings.preferredNames, name);
        m_settings.save();
    }

    const QHash<QString, QString> replacements = dlg.replacements();
    int tracks = 0;
    for (int row = 0; row < m_tracks.size(); ++row) {
        Track &t = m_tracks[row];
        bool changed = false;
        for (Field f : fields) {
            const QString before = Fields::text(t.current, f);
            const QString after = ArtistNormalizer::apply(before, replacements);
            if (after == before)
                continue;
            // Como en la conversion, para poder deshacerlo.
            if (!t.preConvert.contains(static_cast<int>(f)))
                t.preConvert.insert(static_cast<int>(f), before);
            Fields::setText(t.current, f, after);
            changed = true;
        }
        if (!changed)
            continue;
        t.converted = true;
        ++tracks;
        refreshRowState(row);
    }
    if (tracks > 0) {
        markProjectDirty();
        refreshEditor();
        updateActions();
    }
    showStatus(I18n::t("Artistas normalizados en %1 pista(s). «Deshacer conversión» también lo revierte.")
                   .arg(tracks), 10000);
}

void MainWindow::onOmitReviewToggled(bool checked)
{
    m_settings.omitReview = checked;
    m_settings.save();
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
    m_cards->setShowCovers(m_settings.listCovers);
    m_project->updateAutoSaveTimer();
    rebuildCounts();
    m_romanOptions = m_settings.romanizerOptions();
    QString err;
    if (!initRomanizer(&err)) {
        updateActions();
        QMessageBox::warning(this, I18n::t("Diccionario"),
                             I18n::t("No se pudo cargar el diccionario de MeCab:\n%1").arg(err));
        return;
    }
    updateActions();
    if (!m_chain.dictionaryDir().isEmpty())
        showStatus(I18n::t("Diccionario cargado: %1").arg(m_chain.dictionaryDir()));
}

void MainWindow::onClearList()
{
    if (isBusy() || m_tracks.isEmpty())
        return;
    const bool modified = std::any_of(m_tracks.cbegin(), m_tracks.cend(),
                                      [](const Track &t) { return t.isModified(); });
    if (modified || m_project->isDirty()) {
        QMessageBox box(QMessageBox::Question, I18n::t("Vaciar lista"),
                        I18n::t("Se quitarán todas las pistas de la lista (los archivos del disco no se modifican).\n"
                                       "Si hay cambios sin guardar en el proyecto, se perderán.\n¿Vaciar la lista de todos modos?"),
                        QMessageBox::Yes | QMessageBox::No, this);
        box.setDefaultButton(QMessageBox::No);
        if (box.exec() != QMessageBox::Yes)
            return;
    }
    m_lastEditorRow = -2;
    m_tracks.clear();
    m_rowFlags.clear();
    resetSortIndicator();
    m_counts = Counts();
    m_model->refreshAll();
    refreshEditor();
    markProjectDirty();
    if (m_tracks.isEmpty())
        m_project->removeRecoveryFile();
    updateActions();
    showStatus(I18n::t("Lista vaciada."));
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
        // Respaldo por si el atajo de ventana no se resuelve (p. ej. Shift+Tab
        // llega como Key_Backtab).
        if (ke->key() == Qt::Key_Tab && ke->modifiers() == Qt::ControlModifier) {
            selectRelativeTrack(1);
            return true;
        }
        if ((ke->key() == Qt::Key_Backtab || ke->key() == Qt::Key_Tab)
            && ke->modifiers() == Qt::ShiftModifier) {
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
    int next = cur < 0 ? (delta > 0 ? 0 : n - 1) : ((cur + delta) % n + n) % n;
    // Con el buscador activo se salta las pistas ocultas.
    for (int tries = 0; tries < n && m_table->isRowHidden(next); ++tries)
        next = ((next + (delta > 0 ? 1 : -1)) % n + n) % n;
    if (m_table->isRowHidden(next))
        return;
    selectRow(next);
    const Track &t = m_tracks.at(next);
    const QString name = t.current.title.trimmed().isEmpty() ? t.fileName() : t.current.title.trimmed();
    showStatus(I18n::t("Pista %1 de %2: %3").arg(next + 1).arg(n).arg(name), 4000);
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
            showStatus(I18n::t("No se volverá a preguntar al quitar elementos. Puedes reactivarlo en Ajustes → General."), 10000);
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
        m_project->removeRecoveryFile();
        refreshEditor();
    } else {
        const int next = qMin(firstRemoved, static_cast<int>(m_tracks.size()) - 1);
        selectRow(next); // recarga el editor y las acciones
    }
    updateActions();
    showStatus(removedCount == 1
                   ? I18n::t("Pista quitada de la lista. El archivo no se ha modificado.")
                   : I18n::t("%1 pistas quitadas de la lista. Los archivos no se han modificado.").arg(removedCount),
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
    QAction *remove = menu.addAction(I18n::t("Quitar de la lista"));
    remove->setShortcut(QKeySequence::Delete);
    remove->setEnabled(!m_tracks.isEmpty());
    connect(remove, &QAction::triggered, this, &MainWindow::removeSelectedFromList);
    menu.addSeparator();
    QAction *next = menu.addAction(I18n::t("Siguiente pista"));
    next->setEnabled(!m_tracks.isEmpty());
    connect(next, &QAction::triggered, this, [this]() { selectRelativeTrack(1); });
    QAction *prev = menu.addAction(I18n::t("Pista anterior"));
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
    if (m_project->isDirty()) {
        const bool proceed = m_project->promptUnsavedChanges(
            I18n::t("Salir"), QStringLiteral("salir"));
        if (!proceed) {
            event->ignore();
            return;
        }
    }
    saveUiState();
    saveSettings();
    m_project->removeRecoveryFile();
    event->accept();
}

// ---------------------------------------------------------------------------
// Proyectos: la ventana aplica el estado y ProjectController lo gestiona
// ---------------------------------------------------------------------------
void MainWindow::updateWindowTitle()
{
    QString title = QStringLiteral("MetaMusic Editor");
    if (!m_project->path().isEmpty())
        title = QFileInfo(m_project->path()).fileName() + QStringLiteral(" — ") + title;
    else if (m_project->isDirty())
        title = I18n::t("Proyecto sin guardar — ") + title;
    if (m_project->isDirty())
        title += QStringLiteral(" *");
    setWindowTitle(title);
}

void MainWindow::markProjectDirty()
{
    m_project->markDirty();
}

void MainWindow::replaceTracks(QList<Track> tracks, int selectedRow, const QString &projectPath, bool dirty)
{
    if (m_coverTimer)
        m_coverTimer->stop();
    m_pendingCoverRow = -1;
    m_lastEditorRow = -2;
    m_tracks = std::move(tracks);
    resetSortIndicator(); // un proyecto conserva su propio orden
    m_project->setState(projectPath, dirty);
    if (m_editor)
        m_editor->clearCoverCache();
    m_cards->clearThumbnails();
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

QString MainWindow::projectPath() const
{
    return m_project->path();
}

bool MainWindow::isProjectDirty() const
{
    return m_project->isDirty();
}

bool MainWindow::saveProjectFile(const QString &path, QString *error)
{
    return m_project->save(path, error);
}

bool MainWindow::loadProjectFile(const QString &path, QString *error)
{
    return m_project->load(path, error);
}

bool MainWindow::saveRecoveryNow()
{
    return m_project->saveRecoveryNow();
}

void MainWindow::checkRecovery()
{
    m_project->checkRecovery();
}
