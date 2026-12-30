#include "ui/MusicBrainzDialog.h"

#include "ui/BackgroundCall.h"

#include <QApplication>
#include <QComboBox>
#include <QFormLayout>
#include <QGroupBox>
#include <QHBoxLayout>
#include <QHeaderView>
#include <QLabel>
#include <QLineEdit>
#include <QPlainTextEdit>
#include <QProgressDialog>
#include <QPushButton>
#include <QSignalBlocker>
#include <QTableWidget>
#include <QTabWidget>
#include <QVBoxLayout>

#include <atomic>

namespace {

constexpr int kCols = 6;

QTableWidget *makeResultTable()
{
    auto *t = new QTableWidget(0, kCols);
    t->setHorizontalHeaderLabels({ QStringLiteral("Confianza"), QStringLiteral("Artista"),
                                   QStringLiteral("Título / Álbum"), QStringLiteral("Año"),
                                   QStringLiteral("País"), QStringLiteral("Pistas") });
    t->horizontalHeader()->setSectionResizeMode(0, QHeaderView::Interactive);
    t->horizontalHeader()->setSectionResizeMode(1, QHeaderView::Interactive);
    t->horizontalHeader()->setSectionResizeMode(2, QHeaderView::Stretch);
    t->horizontalHeader()->setSectionResizeMode(3, QHeaderView::Interactive);
    t->horizontalHeader()->setSectionResizeMode(4, QHeaderView::Interactive);
    t->horizontalHeader()->setSectionResizeMode(5, QHeaderView::Interactive);
    t->setColumnWidth(0, 90);
    t->setColumnWidth(1, 170);
    t->setColumnWidth(3, 58);
    t->setColumnWidth(4, 58);
    t->setColumnWidth(5, 64);
    t->verticalHeader()->setVisible(false);
    t->verticalHeader()->setDefaultSectionSize(24);
    t->setSelectionBehavior(QAbstractItemView::SelectRows);
    t->setSelectionMode(QAbstractItemView::SingleSelection);
    t->setEditTriggers(QAbstractItemView::NoEditTriggers);
    t->setAlternatingRowColors(true);
    t->setShowGrid(false);
    return t;
}

void setCandidateRow(QTableWidget *t, int row, const MbCandidate &c)
{
    const auto put = [t, row](int col, const QString &text) {
        auto *item = new QTableWidgetItem(text);
        item->setFlags(item->flags() & ~Qt::ItemIsEditable);
        item->setToolTip(text);
        t->setItem(row, col, item);
    };
    put(0, c.isManual() ? QStringLiteral("—") : QStringLiteral("%1 %").arg(qRound(c.score * 100)));
    put(1, c.displayArtist());
    put(2, c.displayTitle());
    const int y = c.release.year();
    put(3, y > 0 ? QString::number(y) : QString());
    put(4, c.release.country);
    const int tc = c.release.trackCount();
    put(5, tc > 0 ? QString::number(tc) : QString());
}

QPlainTextEdit *makePreview()
{
    auto *p = new QPlainTextEdit;
    p->setReadOnly(true);
    p->setMinimumHeight(150);
    p->setLineWrapMode(QPlainTextEdit::WidgetWidth);
    return p;
}

} // namespace

MusicBrainzDialog::MusicBrainzDialog(const QList<MbGroupResult> &pending, MusicBrainzClient *client,
                                     MusicBrainzService *service, const MbOptions &options,
                                     ApplyFn applyFn, QWidget *parent)
    : QDialog(parent)
    , m_groups(pending)
    , m_client(client)
    , m_service(service)
    , m_options(options)
    , m_applyFn(std::move(applyFn))
{
    setWindowTitle(QStringLiteral("MusicBrainz"));
    resize(1060, 760);

    auto *layout = new QVBoxLayout(this);

    // Selector de grupo.
    auto *top = new QHBoxLayout;
    top->addWidget(new QLabel(QStringLiteral("<b>Grupo:</b>")));
    m_groupCombo = new QComboBox;
    m_groupCombo->setSizePolicy(QSizePolicy::Expanding, QSizePolicy::Fixed);
    top->addWidget(m_groupCombo, 1);
    layout->addLayout(top);

    m_groupInfo = new QLabel;
    m_groupInfo->setWordWrap(true);
    m_groupInfo->setStyleSheet(QStringLiteral("color: #4b5563;"));
    layout->addWidget(m_groupInfo);

    m_tabs = new QTabWidget;
    layout->addWidget(m_tabs, 1);

    // ------------------------------------------------------------------
    // Pestana: resultados automaticos
    // ------------------------------------------------------------------
    auto *autoTab = new QWidget;
    auto *autoLayout = new QVBoxLayout(autoTab);
    m_autoInfo = new QLabel;
    m_autoInfo->setWordWrap(true);
    autoLayout->addWidget(m_autoInfo);
    m_autoTable = makeResultTable();
    autoLayout->addWidget(m_autoTable, 2);
    autoLayout->addWidget(new QLabel(QStringLiteral("Vista previa de los cambios:")));
    m_autoPreview = makePreview();
    autoLayout->addWidget(m_autoPreview, 2);
    auto *autoButtons = new QHBoxLayout;
    autoButtons->addStretch(1);
    m_autoApply = new QPushButton(QStringLiteral("Aplicar este resultado"));
    m_autoApply->setDefault(false);
    autoButtons->addWidget(m_autoApply);
    autoLayout->addLayout(autoButtons);
    m_tabs->addTab(autoTab, QStringLiteral("Resultados automáticos"));

    // ------------------------------------------------------------------
    // Pestana: busqueda manual
    // ------------------------------------------------------------------
    auto *manualTab = new QWidget;
    auto *manualLayout = new QVBoxLayout(manualTab);

    auto *form = new QFormLayout;
    m_manualKind = new QComboBox;
    m_manualKind->addItem(QStringLiteral("Álbum / edición"));
    m_manualKind->addItem(QStringLiteral("Pista / grabación"));
    form->addRow(QStringLiteral("Buscar por:"), m_manualKind);
    m_manualArtist = new QLineEdit;
    m_manualAlbum = new QLineEdit;
    m_manualTitle = new QLineEdit;
    m_manualBarcode = new QLineEdit;
    m_manualArtist->setClearButtonEnabled(true);
    m_manualAlbum->setClearButtonEnabled(true);
    m_manualTitle->setClearButtonEnabled(true);
    m_manualBarcode->setClearButtonEnabled(true);
    form->addRow(QStringLiteral("Artista:"), m_manualArtist);
    form->addRow(QStringLiteral("Álbum:"), m_manualAlbum);
    form->addRow(QStringLiteral("Título de la pista:"), m_manualTitle);
    form->addRow(QStringLiteral("Código de barras:"), m_manualBarcode);
    manualLayout->addLayout(form);

    m_manualHint = new QLabel;
    m_manualHint->setWordWrap(true);
    m_manualHint->setStyleSheet(QStringLiteral("color: #6b7280;"));
    manualLayout->addWidget(m_manualHint);

    auto *searchRow = new QHBoxLayout;
    m_manualSearch = new QPushButton(QStringLiteral("Buscar en MusicBrainz"));
    searchRow->addWidget(m_manualSearch);
    searchRow->addStretch(1);
    manualLayout->addLayout(searchRow);

    m_manualInfo = new QLabel;
    m_manualInfo->setWordWrap(true);
    manualLayout->addWidget(m_manualInfo);

    m_manualTable = makeResultTable();
    manualLayout->addWidget(m_manualTable, 2);
    manualLayout->addWidget(new QLabel(QStringLiteral("Vista previa de los cambios:")));
    m_manualPreview = makePreview();
    manualLayout->addWidget(m_manualPreview, 2);
    auto *manualButtons = new QHBoxLayout;
    manualButtons->addStretch(1);
    m_manualApply = new QPushButton(QStringLiteral("Aplicar este resultado"));
    manualButtons->addWidget(m_manualApply);
    manualLayout->addLayout(manualButtons);
    m_tabs->addTab(manualTab, QStringLiteral("Búsqueda manual"));

    // Botones inferiores.
    auto *bottom = new QHBoxLayout;
    m_skipBtn = new QPushButton(QStringLiteral("Omitir este grupo"));
    m_closeBtn = new QPushButton(QStringLiteral("Cerrar"));
    bottom->addWidget(m_skipBtn);
    bottom->addStretch(1);
    bottom->addWidget(m_closeBtn);
    layout->addLayout(bottom);

    connect(m_groupCombo, QOverload<int>::of(&QComboBox::currentIndexChanged), this, &MusicBrainzDialog::onGroupChanged);
    connect(m_autoTable, &QTableWidget::itemSelectionChanged, this, &MusicBrainzDialog::onAutoSelectionChanged);
    connect(m_autoTable, &QTableWidget::currentCellChanged, this, [this](int, int, int, int) { onAutoSelectionChanged(); });
    connect(m_autoApply, &QPushButton::clicked, this, &MusicBrainzDialog::onAutoApply);
    connect(m_manualKind, QOverload<int>::of(&QComboBox::currentIndexChanged), this, [this](int) {
        updateManualKindUi();
        if (m_busy)
            return;
        m_manualCandidates.clear();
        fillManualTable();
        m_manualInfo->clear();
    });
    connect(m_manualSearch, &QPushButton::clicked, this, &MusicBrainzDialog::onManualSearch);
    connect(m_manualTable, &QTableWidget::itemSelectionChanged, this, &MusicBrainzDialog::onManualSelectionChanged);
    connect(m_manualTable, &QTableWidget::currentCellChanged, this, [this](int, int, int, int) { onManualSelectionChanged(); });
    connect(m_manualApply, &QPushButton::clicked, this, &MusicBrainzDialog::onManualApply);
    connect(m_skipBtn, &QPushButton::clicked, this, &MusicBrainzDialog::onSkipGroup);
    connect(m_closeBtn, &QPushButton::clicked, this, &MusicBrainzDialog::reject);

    m_autoApply->setEnabled(false);
    m_manualApply->setEnabled(false);

    rebuildGroupCombo();
    if (!m_groups.isEmpty())
        loadCurrentGroup();
}

void MusicBrainzDialog::reject()
{
    if (m_busy)
        return;
    QDialog::reject();
}

MbGroupResult &MusicBrainzDialog::currentGroup()
{
    return m_groups[m_current];
}

void MusicBrainzDialog::rebuildGroupCombo()
{
    QSignalBlocker blocker(m_groupCombo);
    m_groupCombo->clear();
    for (const MbGroupResult &r : m_groups) {
        QString text = r.group.label();
        if (r.candidates.isEmpty()) {
            if (!r.error.isEmpty())
                text += QStringLiteral(" — ⚠ error de conexión");
            else
                text += QStringLiteral(" — sin coincidencias");
        }
        m_groupCombo->addItem(text);
    }
    if (m_current >= 0 && m_current < m_groupCombo->count())
        m_groupCombo->setCurrentIndex(m_current);
    m_groupCombo->setEnabled(m_groups.size() > 1);
}

void MusicBrainzDialog::onGroupChanged(int index)
{
    if (index < 0 || index >= m_groups.size())
        return;
    m_current = index;
    loadCurrentGroup();
}

void MusicBrainzDialog::loadCurrentGroup()
{
    if (m_groups.isEmpty() || m_current < 0 || m_current >= m_groups.size())
        return;
    const MbGroupResult &res = currentGroup();
    const MbGroup &grp = res.group;

    QString info = QStringLiteral("%1 pista(s) locales en este grupo. ").arg(grp.rows.size());
    info += grp.isAlbum ? QStringLiteral("Se buscará la edición del álbum.")
                        : QStringLiteral("Se buscará la grabación de la pista.");
    if (!res.error.isEmpty())
        info += QStringLiteral("\n⚠ %1").arg(res.error);
    m_groupInfo->setText(info);

    // Resultados automaticos.
    {
        QSignalBlocker blocker(m_autoTable);
        m_autoTable->clearContents();
        m_autoTable->setRowCount(res.candidates.size());
        for (int i = 0; i < res.candidates.size(); ++i)
            setCandidateRow(m_autoTable, i, res.candidates.at(i));
    }
    if (res.candidates.isEmpty()) {
        m_autoInfo->setText(res.error.isEmpty()
                                ? QStringLiteral("Sin coincidencias automáticas en MusicBrainz. Usa la búsqueda manual.")
                                : QStringLiteral("No se pudo completar la búsqueda automática. Puedes reintentar en la búsqueda manual."));
        m_autoPreview->clear();
        m_autoApply->setEnabled(false);
    } else {
        m_autoInfo->setText(QStringLiteral("%1 coincidencia(s) encontrada(s)%2. Revisa la vista previa y pulsa «Aplicar este resultado».")
                                .arg(res.candidates.size())
                                .arg(res.autoConfident ? QStringLiteral(" (la primera es fiable)") : QString()));
        {
            QSignalBlocker blocker(m_autoTable);
            m_autoTable->selectRow(0);
        }
    }

    // Formulario manual precargado con los datos locales.
    m_manualArtist->setText(grp.artist);
    m_manualAlbum->setText(grp.album);
    m_manualTitle->setText(grp.title);
    m_manualBarcode->clear();
    m_manualCandidates.clear();
    {
        QSignalBlocker blocker(m_manualKind);
        m_manualKind->setCurrentIndex(grp.isAlbum ? 0 : 1);
    }
    updateManualKindUi();
    {
        QSignalBlocker blocker(m_manualTable);
        m_manualTable->clearContents();
        m_manualTable->setRowCount(0);
    }
    m_manualPreview->clear();
    m_manualApply->setEnabled(false);
    m_manualInfo->setText(grp.isAlbum
                              ? QStringLiteral("Ajusta los campos y pulsa «Buscar». La búsqueda por álbum usa artista, álbum y código de barras.")
                              : QStringLiteral("Ajusta los campos y pulsa «Buscar». La búsqueda por pista usa título y artista; el álbum solo sirve de preferencia."));

    m_tabs->setCurrentIndex(res.candidates.isEmpty() ? 1 : 0);
    updateAutoPreview();
}

void MusicBrainzDialog::onAutoSelectionChanged()
{
    updateAutoPreview();
}

void MusicBrainzDialog::updateAutoPreview()
{
    if (m_groups.isEmpty())
        return;
    const MbGroupResult &res = currentGroup();
    const int r = m_autoTable->currentRow();
    if (r < 0 || r >= res.candidates.size()) {
        m_autoPreview->clear();
        m_autoApply->setEnabled(false);
        return;
    }
    const MbCandidate &c = res.candidates.at(r);
    m_autoPreview->setPlainText(MusicBrainzService::previewText(res.group, c, m_options));
    const MbMappingResult map = MusicBrainzService::mapCandidate(res.group, c, m_options.writeIds);
    m_autoApply->setEnabled(c.detailsLoaded && map.anyMapped());
}

void MusicBrainzDialog::onAutoApply()
{
    if (m_busy || m_groups.isEmpty())
        return;
    const int r = m_autoTable->currentRow();
    const MbGroupResult &res = currentGroup();
    if (r < 0 || r >= res.candidates.size())
        return;
    const MbGroup group = res.group;
    const MbCandidate cand = res.candidates.at(r);
    m_busy = true;
    const bool ok = m_applyFn(group, cand);
    m_busy = false;
    if (!ok) {
        m_autoInfo->setText(QStringLiteral("⚠ No se pudo aplicar el resultado seleccionado."));
        return;
    }
    finishGroupAndAdvance();
}

void MusicBrainzDialog::updateManualKindUi()
{
    const bool byAlbum = m_manualKind->currentIndex() == 0;
    m_manualTitle->setEnabled(!byAlbum);
    m_manualBarcode->setEnabled(byAlbum);
    m_manualHint->setText(byAlbum
                              ? QStringLiteral("Se buscan ediciones (álbumes) por artista, álbum y código de barras. El título de la pista se ignora.")
                              : QStringLiteral("Se buscan grabaciones (pistas) por título y artista; el álbum se usa solo para preferir una edición. El código de barras se ignora."));
}

void MusicBrainzDialog::fillManualTable()
{
    QSignalBlocker blocker(m_manualTable);
    m_manualTable->clearContents();
    m_manualTable->setRowCount(m_manualCandidates.size());
    for (int i = 0; i < m_manualCandidates.size(); ++i)
        setCandidateRow(m_manualTable, i, m_manualCandidates.at(i));
    m_manualPreview->clear();
    m_manualApply->setEnabled(false);
}

void MusicBrainzDialog::updateManualRow(int row)
{
    if (row < 0 || row >= m_manualCandidates.size() || row >= m_manualTable->rowCount())
        return;
    setCandidateRow(m_manualTable, row, m_manualCandidates.at(row));
}

void MusicBrainzDialog::onManualSearch()
{
    if (m_busy || m_groups.isEmpty())
        return;
    const bool byAlbum = m_manualKind->currentIndex() == 0;
    const MbGroup group = currentGroup().group;
    const QString artist = m_manualArtist->text();
    const QString album = m_manualAlbum->text();
    const QString title = m_manualTitle->text();
    const QString barcode = m_manualBarcode->text();

    m_busy = true;
    QProgressDialog progress(QStringLiteral("Buscando en MusicBrainz…"), QStringLiteral("Cancelar"), 0, 0, this);
    progress.setWindowTitle(QStringLiteral("MusicBrainz"));
    progress.setWindowModality(Qt::ApplicationModal);
    progress.setMinimumDuration(0);
    progress.setAutoClose(false);
    progress.setAutoReset(false);
    std::atomic_bool cancelled = false;
    connect(&progress, &QProgressDialog::canceled, &progress, [&cancelled]() { cancelled = true; });
    progress.show();

    QString err;
    QList<MbCandidate> res;
    bool ok = false;
    const auto isCancelled = [&cancelled]() { return cancelled.load(); };
    runInBackground([&]() {
        if (byAlbum)
            ok = m_service->manualSearchReleases(artist, album, barcode, 10, &res, &err, isCancelled);
        else
            ok = m_service->manualSearchRecordings(group, artist, title, album, 10, &res, &err, isCancelled);
    });

    progress.close();
    m_busy = false;

    if (cancelled) {
        m_manualInfo->setText(QStringLiteral("Búsqueda cancelada."));
        return;
    }
    if (!ok) {
        m_manualInfo->setText(QStringLiteral("⚠ %1").arg(err));
        return;
    }
    m_manualCandidates = res;
    fillManualTable();
    if (res.isEmpty()) {
        m_manualInfo->setText(QStringLiteral("Sin resultados. Prueba con menos datos o revisa la ortografía."));
        return;
    }
    m_manualInfo->setText(QStringLiteral("%1 resultado(s). Selecciona uno para cargar su edición y ver la vista previa.").arg(res.size()));
    {
        QSignalBlocker blocker(m_manualTable);
        m_manualTable->selectRow(0);
    }
    onManualSelectionChanged();
}

void MusicBrainzDialog::onManualSelectionChanged()
{
    if (m_busy || m_groups.isEmpty())
        return;
    const int r = m_manualTable->currentRow();
    if (r < 0 || r >= m_manualCandidates.size()) {
        m_manualPreview->clear();
        m_manualApply->setEnabled(false);
        return;
    }
    MbCandidate &cand = m_manualCandidates[r];
    if (!cand.detailsLoaded) {
        m_busy = true;
        QProgressDialog progress(QStringLiteral("Cargando la edición y emparejando pistas…"), QStringLiteral("Cancelar"), 0, 0, this);
        progress.setWindowTitle(QStringLiteral("MusicBrainz"));
        progress.setWindowModality(Qt::ApplicationModal);
        progress.setMinimumDuration(0);
        progress.setAutoClose(false);
        progress.setAutoReset(false);
        std::atomic_bool cancelled = false;
        connect(&progress, &QProgressDialog::canceled, &progress, [&cancelled]() { cancelled = true; });
        progress.show();
        QApplication::processEvents();

        QString err;
        const MbGroup group = currentGroup().group;
        bool ok = false;
        runInBackground([&]() {
            ok = m_service->loadCandidateDetails(&cand, group, &err,
                                                 [&cancelled]() { return cancelled.load(); });
        });
        progress.close();
        m_busy = false;

        if (cancelled) {
            m_manualInfo->setText(QStringLiteral("Carga cancelada. Vuelve a seleccionar el resultado para reintentar."));
            m_manualPreview->clear();
            m_manualApply->setEnabled(false);
            return;
        }
        if (!ok) {
            m_manualInfo->setText(QStringLiteral("⚠ %1").arg(err));
            m_manualPreview->clear();
            m_manualApply->setEnabled(false);
            return;
        }
        updateManualRow(r);
    }
    const MbGroupResult &res = currentGroup();
    m_manualPreview->setPlainText(MusicBrainzService::previewText(res.group, cand, m_options));
    const MbMappingResult map = MusicBrainzService::mapCandidate(res.group, cand, m_options.writeIds);
    m_manualApply->setEnabled(cand.detailsLoaded && map.anyMapped());
}

void MusicBrainzDialog::onManualApply()
{
    if (m_busy || m_groups.isEmpty())
        return;
    const int r = m_manualTable->currentRow();
    if (r < 0 || r >= m_manualCandidates.size())
        return;
    if (!m_manualCandidates.at(r).detailsLoaded)
        return;
    const MbGroup group = currentGroup().group;
    const MbCandidate cand = m_manualCandidates.at(r);
    m_busy = true;
    const bool ok = m_applyFn(group, cand);
    m_busy = false;
    if (!ok) {
        m_manualInfo->setText(QStringLiteral("⚠ No se pudo aplicar el resultado seleccionado."));
        return;
    }
    finishGroupAndAdvance();
}

void MusicBrainzDialog::onSkipGroup()
{
    if (m_busy)
        return;
    finishGroupAndAdvance();
}

void MusicBrainzDialog::finishGroupAndAdvance()
{
    if (m_groups.isEmpty()) {
        accept();
        return;
    }
    m_groups.removeAt(m_current);
    if (m_groups.isEmpty()) {
        accept();
        return;
    }
    if (m_current >= m_groups.size())
        m_current = m_groups.size() - 1;
    rebuildGroupCombo();
    loadCurrentGroup();
}
