#include "ui/MainWindow.h"

#include <QAction>
#include <QApplication>
#include <QCheckBox>
#include <QCloseEvent>
#include <QDir>
#include <QDirIterator>
#include <QDragEnterEvent>
#include <QDropEvent>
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
#include "core/TagIO.h"
#include "ui/ReportDialog.h"
#include "ui/MusicBrainzDialog.h"
#include "ui/SaveDialog.h"
#include "ui/SettingsDialog.h"
#include "ui/TrackEditorWidget.h"
#include "ui/TrackTableModel.h"

namespace {
constexpr int kCoverNoteMax = 3;

QString pathKey(const QString &path)
{
    const QString clean = QDir::cleanPath(QFileInfo(path).absoluteFilePath());
#ifdef Q_OS_WIN
    return clean.toLower();
#else
    return clean;
#endif
}

// Dialogo de progreso propio para la exportacion. QProgressDialog puede
// ejecutar un bucle de eventos interno al llegar al maximo, lo que permitia
// que la exportacion terminase de forma reentrante mientras aun se estaba
// actualizando el dialogo (y provocaba fallos al guardar). Este dialogo no
// procesa eventos en sus setters, asi que es seguro actualizarlo desde las
// senales del hilo de trabajo.
class ExportProgressDialog : public QDialog {
public:
    ExportProgressDialog(const QString &title, int total, QWidget *parent)
        : QDialog(parent)
    {
        setWindowTitle(title);
        setWindowModality(Qt::ApplicationModal);
        setMinimumWidth(480);

        auto *layout = new QVBoxLayout(this);
        m_label = new QLabel(QStringLiteral("Preparando…"), this);
        m_label->setWordWrap(true);
        m_label->setMinimumHeight(36);
        m_bar = new QProgressBar(this);
        m_bar->setRange(0, qMax(1, total));
        m_bar->setValue(0);
        m_bar->setFormat(QStringLiteral("%v de %m"));
        auto *row = new QHBoxLayout;
        row->addStretch(1);
        m_cancel = new QPushButton(QStringLiteral("Cancelar"), this);
        row->addWidget(m_cancel);
        layout->addWidget(m_label);
        layout->addWidget(m_bar);
        layout->addLayout(row);

        connect(m_cancel, &QPushButton::clicked, this, [this]() {
            m_cancel->setEnabled(false);
            m_label->setText(QStringLiteral("Cancelando… se terminará el archivo en curso."));
            if (onCancel)
                onCancel();
        });
    }

    void setProgress(int done, int total, const QString &name)
    {
        m_bar->setMaximum(qMax(1, total));
        m_bar->setValue(done);
        const int shown = qMin(done + 1, total);
        m_label->setText(QStringLiteral("Procesando: %1\n%2 de %3").arg(name).arg(shown).arg(total));
    }

    void reject() override
    {
        // Cerrar con Esc o con la X equivale a pulsar Cancelar.
        if (m_cancel->isEnabled())
            m_cancel->click();
    }

    void closeEvent(QCloseEvent *event) override
    {
        event->ignore();
        if (m_cancel->isEnabled())
            m_cancel->click();
    }

    std::function<void()> onCancel;

private:
    QLabel *m_label = nullptr;
    QProgressBar *m_bar = nullptr;
    QPushButton *m_cancel = nullptr;
};
} // namespace

MainWindow::MainWindow(QWidget *parent)
    : QMainWindow(parent)
{
    qRegisterMetaType<ExportReport>("ExportReport");

    setWindowTitle(QStringLiteral("Modificador de Metadatos"));
    setWindowIcon(QIcon(QStringLiteral(":/icons/app.png")));
    setAcceptDrops(true);
    resize(1340, 820);

    m_settings = Settings::load();
    m_romanOptions = m_settings.romanizerOptions();

    QString dictError;
    initRomanizer(&dictError);

    m_mbClient = new MusicBrainzClient(this);
    m_mbService = new MusicBrainzService(m_mbClient);
    configureMusicBrainz();

    buildUi();
    buildActions();
    restoreUiState();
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
    fileMenu->addAction(m_actAddFiles);
    fileMenu->addAction(m_actAddFolder);
    fileMenu->addAction(m_actClear);
    fileMenu->addSeparator();
    fileMenu->addAction(m_actDetect);
    fileMenu->addAction(m_actMusicBrainz);
    fileMenu->addAction(m_actConvert);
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
    QSet<QString> known;
    for (const Track &t : m_tracks)
        known.insert(pathKey(t.filePath));

    QList<QPair<QString, QString>> candidates; // (archivo, rootDir)
    QStringList problems;

    for (const QString &raw : paths) {
        const QFileInfo fi(raw);
        if (!fi.exists()) {
            problems << QStringLiteral("No existe: %1").arg(raw);
            continue;
        }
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
                candidates.append({ f, root });
        } else if (fi.isFile() && Export::isSupportedExtension(fi.suffix())) {
            candidates.append({ fi.absoluteFilePath(), QString() });
        } else {
            problems << QStringLiteral("Formato no soportado: %1").arg(fi.fileName());
        }
    }

    if (candidates.isEmpty()) {
        if (!problems.isEmpty())
            QMessageBox::warning(this, QStringLiteral("Añadir archivos"),
                                 QStringLiteral("No se pudo añadir nada:\n\n%1")
                                     .arg(problems.mid(0, 10).join(QLatin1Char('\n'))));
        return;
    }

    QApplication::setOverrideCursor(Qt::WaitCursor);
    QList<Track> added;
    for (const auto &c : candidates) {
        const QString key = pathKey(c.first);
        if (known.contains(key))
            continue;
        const QFileInfo fi(c.first);
        const QString suffix = fi.suffix().toLower();
        Track t;
        t.filePath = QDir::cleanPath(fi.absoluteFilePath());
        t.rootDir = c.second;
        t.suffix = suffix;
        QString err;
        if (!TagIO::read(t.filePath, suffix, &t.original, &err, &t.durationMs)) {
            problems << QStringLiteral("%1: %2").arg(fi.fileName(), err);
            continue;
        }
        t.current = t.original;
        known.insert(key);
        added.append(t);
    }
    QApplication::restoreOverrideCursor();

    if (!added.isEmpty()) {
        const int first = static_cast<int>(m_tracks.size());
        m_model->beginAppendRows(first, static_cast<int>(added.size()));
        for (const Track &t : added)
            m_tracks.append(t);
        m_model->endAppendRows();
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
        selectRow(static_cast<int>(m_tracks.size()) - added.size());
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
    m_editor->setTrack(row >= 0 ? &m_tracks[row] : nullptr, row, static_cast<int>(m_tracks.size()));
}

void MainWindow::refreshRow(int row)
{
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

void MainWindow::updateActions()
{
    int withJp = 0;
    int eligibleAll = 0;
    int modified = 0;
    int converted = 0;
    bool hasMbUndo = false;
    for (const Track &t : m_tracks) {
        if (TrackUtil::hasJapaneseInConvertible(t.current))
            ++withJp;
        if (hasJapaneseInEnabled(t.current))
            ++eligibleAll;
        if (t.isModified())
            ++modified;
        if (t.converted || !t.preConvert.isEmpty())
            ++converted;
        if (t.hasPreMb)
            hasMbUndo = true;
    }

    const QList<int> sel = selectedRows();
    const bool scopeSelection = sel.size() >= 2;
    int eligibleScope = 0;
    if (scopeSelection) {
        for (int row : sel) {
            if (row >= 0 && row < m_tracks.size() && hasJapaneseInEnabled(m_tracks.at(row).current))
                ++eligibleScope;
        }
    } else {
        eligibleScope = eligibleAll;
    }

    m_actConvert->setVisible(eligibleAll > 0 || (scopeSelection && eligibleScope > 0));
    if (scopeSelection) {
        m_actConvert->setText(QStringLiteral("Convertir a romaji (selección, %1)").arg(eligibleScope));
        m_actConvert->setEnabled(eligibleScope > 0 && m_romanizerReady);
    } else {
        m_actConvert->setText(QStringLiteral("Convertir a romaji (todas, %1)").arg(eligibleAll));
        m_actConvert->setEnabled(eligibleAll > 0 && m_romanizerReady);
    }

    m_actDetect->setEnabled(!m_tracks.isEmpty());
    m_actMusicBrainz->setEnabled(!m_tracks.isEmpty() && m_exportThread == nullptr);
    m_actUndoMb->setVisible(hasMbUndo);
    m_actUndoMb->setEnabled(hasMbUndo);
    m_actClear->setEnabled(!m_tracks.isEmpty());
    m_actUndo->setEnabled(converted > 0);
    // Guardar siempre disponible mientras haya pistas: tambien se puede
    // volver a guardar justo despues de guardar.
    m_actSave->setEnabled(!m_tracks.isEmpty() && m_exportThread == nullptr);
    m_actSave->setText(modified > 0
                           ? QStringLiteral("Guardar como nuevos archivos (%1)…").arg(modified)
                           : QStringLiteral("Guardar como nuevos archivos…"));
    m_omitReview->setEnabled(eligibleAll > 0);

    QString summary = QStringLiteral("%1 pista(s) · %2 con japonés").arg(m_tracks.size()).arg(withJp);
    if (!m_romanizerReady)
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
    refreshRow(row);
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
    refreshRow(row);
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
    refreshRow(row);
    m_editor->setTrack(&t);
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
    refreshRow(row);
    m_editor->setTrack(&t);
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
    refreshRow(row);
    m_editor->setTrack(&t);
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
    refreshRow(row);
    m_editor->setTrack(&t);
    updateActions();
    showStatus(QStringLiteral("%1 restaurado a «%2».").arg(Fields::label(field), old));
}

// ---------------------------------------------------------------------------
// Deteccion y conversion
// ---------------------------------------------------------------------------

void MainWindow::onDetectClicked()
{
    refreshEditor();
    updateActions();
    int withJp = 0;
    int eligible = 0;
    int tracksWithKanji = 0;
    for (const Track &t : m_tracks) {
        const JapaneseInfo info = [&t]() {
            JapaneseInfo merged;
            for (Field f : Fields::kConvertible) {
                const JapaneseInfo i = detectJapanese(Fields::text(t.current, f));
                merged.hasJapanese = merged.hasJapanese || i.hasJapanese;
                merged.hasKanji = merged.hasKanji || i.hasKanji;
                merged.hasKana = merged.hasKana || i.hasKana;
            }
            return merged;
        }();
        if (info.hasJapanese)
            ++withJp;
        if (info.hasKanji)
            ++tracksWithKanji;
        if (hasJapaneseInEnabled(t.current))
            ++eligible;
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
            t.hasPreMb = true;
        }
        t.current = map.fields.at(j);
        if (setCover) {
            t.current.cover = coverData;
            t.current.coverMime = coverMime;
        }
        // Los datos de MusicBrainz sustituyen a la conversion pendiente.
        t.preConvert.clear();
        t.converted = false;
        t.warnings.clear();
        m_model->refreshRow(row);
        ++applied;
    }
    if (applied == 0)
        return false;

    if (!coverErr.isEmpty() && m_mbOptions.downloadCover && candidate.release.coverFront)
        showStatus(QStringLiteral("MusicBrainz: no se pudo descargar la portada (%1). Se conserva la actual.").arg(coverErr), 12000);
    refreshEditor();
    updateActions();
    return true;
}

void MainWindow::onMusicBrainz()
{
    if (m_tracks.isEmpty() || m_exportThread)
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
        t.hasPreMb = false;
        t.preMbFields = TrackFields();
        m_model->refreshRow(row);
        ++restored;
    }
    if (restored == 0) {
        showStatus(QStringLiteral("No hay cambios de MusicBrainz que deshacer."));
        return;
    }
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
    if (m_tracks.isEmpty() || m_exportThread)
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
        refreshRow(row);
    }

    if (convertedTracks == 0) {
        QMessageBox::information(this, QStringLiteral("Convertir a romaji"),
                                 QStringLiteral("No se encontró japonés en los campos habilitados de las pistas seleccionadas."));
        return;
    }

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
        refreshRow(row);
    }
    if (restored == 0) {
        showStatus(QStringLiteral("No hay conversiones que deshacer."));
        return;
    }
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

bool MainWindow::buildDestinationItems(const QList<int> &rows, const QList<TrackFields> &fieldSets,
                                       const QList<QStringList> &notesList,
                                       const QList<QStringList> &warningsList,
                                       const ExportNaming &naming, QList<ExportItem> *items) const
{
    if (!items || rows.size() != fieldSets.size())
        return false;
    QSet<QString> reserved;
    for (int i = 0; i < rows.size(); ++i) {
        const Track &t = m_tracks.at(rows.at(i));
        const QString candidate = Export::destinationFor(t.filePath, t.rootDir, fieldSets.at(i), naming);
        const QString dest = Export::resolveDestination(candidate, t.filePath, naming.collision, reserved);
        ExportItem item;
        item.sourcePath = t.filePath;
        item.suffix = t.suffix;
        item.destPath = dest;
        item.original = t.original;
        item.fields = fieldSets.at(i);
        item.notes = notesList.value(i);
        item.warnings = warningsList.value(i);
        items->append(item);
    }
    return !items->isEmpty();
}

void MainWindow::onSaveAsNew()
{
    if (m_exportThread || m_tracks.isEmpty())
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

void MainWindow::startExport(const QList<ExportItem> &items, bool autoMode)
{
    if (items.isEmpty() || m_exportThread)
        return;

    auto *thread = new QThread(this);
    auto *worker = new ExportWorker(items);
    worker->moveToThread(thread);
    m_exportThread = thread;
    m_worker = worker;

    auto *progress = new ExportProgressDialog(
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
    QString lastOkDir;
    for (const ExportOutcome &o : report.outcomes) {
        if (o.status != ExportOutcome::Status::Ok)
            continue;
        lastOkDir = QFileInfo(o.destPath).absolutePath();
        for (Track &t : m_tracks) {
            if (!samePath(t.filePath, o.sourcePath))
                continue;
            if (!autoMode) {
                t.original = t.current;
                t.preConvert.clear();
                t.converted = false;
                t.warnings.clear();
                t.hasPreMb = false;
                t.preMbFields = TrackFields();
            }
            t.savedOnce = true;
        }
    }
    if (!lastOkDir.isEmpty()) {
        // Recordar la ruta donde se guardo el ultimo archivo generado.
        m_settings.exportLastFileDir = lastOkDir;
        saveSettings();
    }
    for (int row = 0; row < m_tracks.size(); ++row)
        m_model->refreshRow(row);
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
    if (m_tracks.isEmpty())
        return;
    const bool modified = std::any_of(m_tracks.cbegin(), m_tracks.cend(),
                                      [](const Track &t) { return t.isModified(); });
    if (modified) {
        const auto ans = QMessageBox::question(
            this, QStringLiteral("Vaciar lista"),
            QStringLiteral("Hay cambios en memoria que no se han guardado en archivos nuevos.\n¿Vaciar la lista de todos modos?"),
            QMessageBox::Yes | QMessageBox::No, QMessageBox::No);
        if (ans != QMessageBox::Yes)
            return;
    }
    m_tracks.clear();
    m_model->refreshAll();
    refreshEditor();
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
    if (m_tracks.isEmpty() || m_exportThread || delta == 0)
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
    if (m_exportThread || m_tracks.isEmpty())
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
    if (anyModified) {
        const auto ans = QMessageBox::question(
            this, QStringLiteral("Quitar de la lista"),
            QStringLiteral("Hay cambios sin guardar en las pistas seleccionadas.\n¿Quitarlas de la lista igualmente? Los archivos no se modifican."),
            QMessageBox::Yes | QMessageBox::No, QMessageBox::No);
        if (ans != QMessageBox::Yes)
            return;
    }

    std::sort(rows.begin(), rows.end());
    rows.erase(std::unique(rows.begin(), rows.end()), rows.end());
    const int firstRemoved = rows.first();
    const int removedCount = static_cast<int>(rows.size());
    {
        // Evitar recargas intermedias del editor mientras se quitan filas.
        const QSignalBlocker blocker(m_table->selectionModel());
        for (int k = removedCount - 1; k >= 0; --k)
            m_model->removeRowAt(rows.at(k));
    }
    if (m_tracks.isEmpty()) {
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
    if (m_exportThread) {
        event->ignore();
        return;
    }
    const bool modified = std::any_of(m_tracks.cbegin(), m_tracks.cend(),
                                      [](const Track &t) { return t.isModified(); });
    if (modified) {
        const auto ans = QMessageBox::question(
            this, QStringLiteral("Salir"),
            QStringLiteral("Hay cambios en memoria que no se han guardado en archivos nuevos.\nLos archivos originales no se han tocado.\n¿Salir de todos modos?"),
            QMessageBox::Yes | QMessageBox::No, QMessageBox::No);
        if (ans != QMessageBox::Yes) {
            event->ignore();
            return;
        }
    }
    saveUiState();
    saveSettings();
    event->accept();
}
