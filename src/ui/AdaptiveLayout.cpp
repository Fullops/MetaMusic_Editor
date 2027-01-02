#include "ui/AdaptiveLayout.h"

#include <QFrame>
#include <QHBoxLayout>
#include <QHeaderView>
#include <QLabel>
#include <QScrollArea>
#include <QShortcut>
#include <QSplitter>
#include <QTableView>
#include <QToolButton>
#include <QVBoxLayout>

#include "app/I18n.h"

namespace {
constexpr int kEditorWidth = 480;  // caben año, pista y disco en una fila
constexpr int kPanelMaxWidth = 620;
constexpr int kMinTitleWidth = 100;
constexpr int kListMinWidth = 500;  // lista en dos lineas
} // namespace

AdaptiveLayout::AdaptiveLayout(QWidget *listPane, QTableView *table, QWidget *editor, QWidget *parent)
    : QWidget(parent), m_table(table), m_editor(editor)
{
    auto *layout = new QHBoxLayout(this);
    layout->setContentsMargins(0, 0, 0, 0);
    m_splitter = new QSplitter(this);
    m_splitter->setObjectName(QStringLiteral("mainSplitter"));
    m_splitter->setChildrenCollapsible(false);
    // Sin esto, los minimos de los dos lados impedirian estrechar la ventana
    // hasta el punto en que el editor pasa a ser un panel.
    m_splitter->setMinimumWidth(320);
    layout->addWidget(m_splitter);

    auto *panel = new QFrame;
    panel->setObjectName(QStringLiteral("editorPanel"));
    panel->setAutoFillBackground(true);
    m_panel = panel;
    auto *panelLayout = new QVBoxLayout(panel);
    panelLayout->setContentsMargins(0, 0, 0, 0);
    panelLayout->setSpacing(0);

    m_header = new QWidget(panel);
    auto *headerLayout = new QHBoxLayout(m_header);
    headerLayout->setContentsMargins(8, 6, 8, 0);
    headerLayout->addWidget(new QLabel(I18n::t("<b>Editar pista</b>"), m_header), 1);
    auto *close = new QToolButton(m_header);
    close->setObjectName(QStringLiteral("closeEditorPanel"));
    close->setText(I18n::t("✕ Cerrar"));
    close->setToolTip(I18n::t("Cerrar el panel y volver a la lista (Esc)"));
    close->setCursor(Qt::PointingHandCursor);
    close->setAutoRaise(true);
    connect(close, &QToolButton::clicked, this, &AdaptiveLayout::closePanel);
    headerLayout->addWidget(close);
    m_header->hide();
    panelLayout->addWidget(m_header);

    auto *scroll = new QScrollArea(panel);
    scroll->setWidgetResizable(true);
    scroll->setFrameShape(QFrame::NoFrame);
    scroll->setWidget(editor);
    scroll->setMinimumWidth(kEditorWidth);
    m_scroll = scroll;
    panelLayout->addWidget(scroll);

    m_splitter->addWidget(listPane);
    m_splitter->addWidget(panel);
    m_splitter->setStretchFactor(0, 3);
    m_splitter->setStretchFactor(1, 2);
    m_splitter->setSizes({ 740, 600 });

    m_escape = new QShortcut(QKeySequence(Qt::Key_Escape), this);
    m_escape->setContext(Qt::WidgetWithChildrenShortcut);
    m_escape->setEnabled(false);
    connect(m_escape, &QShortcut::activated, this, &AdaptiveLayout::closePanel);
}

bool AdaptiveLayout::isPanelOpen() const
{
    return m_compact && !m_panel->isHidden();
}

void AdaptiveLayout::openPanel()
{
    if (!m_compact)
        return;
    placePanel();
    m_panel->show();
    m_panel->raise();
    m_escape->setEnabled(true);
}

void AdaptiveLayout::closePanel()
{
    if (!isPanelOpen())
        return;
    m_panel->hide();
    m_escape->setEnabled(false);
    m_table->setFocus();
}

QByteArray AdaptiveLayout::splitterState() const
{
    return m_compact ? m_wideState : m_splitter->saveState();
}

void AdaptiveLayout::resizeEvent(QResizeEvent *event)
{
    QWidget::resizeEvent(event);
    setCompact(width() < sideBySideWidth());
    if (m_compact)
        placePanel();
}

void AdaptiveLayout::updateMode()
{
    setCompact(width() < sideBySideWidth());
    if (m_compact)
        placePanel();
}

// Ancho necesario para ver todas las columnas con el editor al lado. El titulo
// se estira, asi que cuenta solo su minimo.
int AdaptiveLayout::sideBySideWidth() const
{
    int columns = 0;
    const QHeaderView *header = m_table->horizontalHeader();
    if (header->isHidden())
        return kListMinWidth + kEditorWidth;
    for (int i = 0; i < header->count(); ++i) {
        columns += header->sectionResizeMode(i) == QHeaderView::Stretch ? kMinTitleWidth
                                                                       : header->sectionSize(i);
    }
    return columns + kEditorWidth;
}

void AdaptiveLayout::setCompact(bool compact)
{
    if (compact == m_compact)
        return;
    const bool editing = m_panel->isAncestorOf(focusWidget());
    if (compact) {
        m_wideState = m_splitter->saveState();
        m_compact = true;
        m_panel->setParent(this);
        m_header->show();
        m_scroll->setMinimumWidth(0);
        static_cast<QFrame *>(m_panel)->setFrameShape(QFrame::StyledPanel);
        // Si se estaba escribiendo en el editor, no se cierra de golpe.
        if (editing)
            openPanel();
        else
            m_panel->hide();
    } else {
        m_compact = false;
        m_escape->setEnabled(false);
        m_header->hide();
        m_scroll->setMinimumWidth(kEditorWidth);
        static_cast<QFrame *>(m_panel)->setFrameShape(QFrame::NoFrame);
        m_splitter->addWidget(m_panel);
        m_panel->show();
        m_splitter->restoreState(m_wideState);
    }
}

void AdaptiveLayout::placePanel()
{
    const int panelWidth = qMin(width(), kPanelMaxWidth);
    m_panel->setGeometry(width() - panelWidth, 0, panelWidth, height());
}
