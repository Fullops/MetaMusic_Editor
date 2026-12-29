#include "ui/TrackEditorWidget.h"

#include <QFile>
#include <QFileDialog>
#include <QFileInfo>
#include <QGridLayout>
#include <QGroupBox>
#include <QHBoxLayout>
#include <QImage>
#include <QLabel>
#include <QLineEdit>
#include <QMessageBox>
#include <QPixmap>
#include <QPlainTextEdit>
#include <QPushButton>
#include <QScrollArea>
#include <QSignalBlocker>
#include <QSpinBox>
#include <QToolButton>
#include <QVBoxLayout>

#include "translit/JapaneseDetector.h"

namespace {
constexpr Field kLineFields[] = {
    Field::Title, Field::Artist, Field::Album, Field::AlbumArtist, Field::Composer, Field::Genre
};
constexpr int kMaxCoverBytes = 20 * 1024 * 1024;
}

TrackEditorWidget::TrackEditorWidget(QWidget *parent)
    : QWidget(parent)
{
    auto *outer = new QVBoxLayout(this);
    outer->setContentsMargins(8, 8, 8, 8);

    m_positionLabel = new QLabel(this);
    m_positionLabel->setStyleSheet(QStringLiteral("color: #4b5563; padding: 0 2px 2px 2px;"));
    m_positionLabel->setVisible(false);
    outer->addWidget(m_positionLabel);

    m_hint = new QLabel(QStringLiteral("Selecciona una pista de la lista para editar sus etiquetas."));
    m_hint->setAlignment(Qt::AlignCenter);
    m_hint->setWordWrap(true);
    m_hint->setStyleSheet(QStringLiteral("color: #6b7280; padding: 24px;"));
    outer->addWidget(m_hint);

    m_content = new QWidget(this);
    outer->addWidget(m_content);

    auto *contentLayout = new QVBoxLayout(m_content);
    contentLayout->setContentsMargins(0, 0, 0, 0);

    // ---------------- Etiquetas ----------------
    auto *tagsGroup = new QGroupBox(QStringLiteral("Etiquetas"), m_content);
    auto *grid = new QGridLayout(tagsGroup);
    grid->setColumnStretch(1, 1);
    grid->setHorizontalSpacing(8);
    grid->setVerticalSpacing(6);

    int row = 0;
    for (Field f : kLineFields) {
        addLineRow(grid, row, f);
        ++row;
    }

    // Año
    {
        auto *lbl = new QLabel(Fields::label(Field::Year));
        m_year = new QSpinBox;
        m_year->setRange(0, 9999);
        m_year->setSpecialValueText(QStringLiteral("—"));
        m_year->setMaximumWidth(110);
        lbl->setBuddy(m_year);
        grid->addWidget(lbl, row, 0);
        grid->addWidget(m_year, row, 1);
        connect(m_year, &QSpinBox::valueChanged, this, [this](int v) {
            if (!m_loading && m_hasTrack)
                emit numberEdited(Field::Year, v);
        });
        ++row;
    }

    // Pista / total
    {
        auto *lbl = new QLabel(Fields::label(Field::Track));
        auto *box = new QWidget;
        auto *h = new QHBoxLayout(box);
        h->setContentsMargins(0, 0, 0, 0);
        h->setSpacing(6);
        m_track = new QSpinBox;
        m_track->setRange(0, 999);
        m_track->setSpecialValueText(QStringLiteral("—"));
        m_trackTotal = new QSpinBox;
        m_trackTotal->setRange(0, 999);
        m_trackTotal->setSpecialValueText(QStringLiteral("—"));
        m_track->setMaximumWidth(80);
        m_trackTotal->setMaximumWidth(80);
        h->addWidget(m_track);
        h->addWidget(new QLabel(QStringLiteral("de")));
        h->addWidget(m_trackTotal);
        h->addWidget(new QLabel(QStringLiteral("total")));
        h->addStretch(1);
        lbl->setBuddy(m_track);
        grid->addWidget(lbl, row, 0);
        grid->addWidget(box, row, 1, 1, 2);
        connect(m_track, &QSpinBox::valueChanged, this, [this](int v) {
            if (!m_loading && m_hasTrack)
                emit numberEdited(Field::Track, v);
        });
        connect(m_trackTotal, &QSpinBox::valueChanged, this, [this](int v) {
            if (!m_loading && m_hasTrack)
                emit numberEdited(Field::TrackTotal, v);
        });
        ++row;
    }

    // Disco / total
    {
        auto *lbl = new QLabel(Fields::label(Field::Disc));
        auto *box = new QWidget;
        auto *h = new QHBoxLayout(box);
        h->setContentsMargins(0, 0, 0, 0);
        h->setSpacing(6);
        m_disc = new QSpinBox;
        m_disc->setRange(0, 99);
        m_disc->setSpecialValueText(QStringLiteral("—"));
        m_discTotal = new QSpinBox;
        m_discTotal->setRange(0, 99);
        m_discTotal->setSpecialValueText(QStringLiteral("—"));
        m_disc->setMaximumWidth(80);
        m_discTotal->setMaximumWidth(80);
        h->addWidget(m_disc);
        h->addWidget(new QLabel(QStringLiteral("de")));
        h->addWidget(m_discTotal);
        h->addWidget(new QLabel(QStringLiteral("total")));
        h->addStretch(1);
        lbl->setBuddy(m_disc);
        grid->addWidget(lbl, row, 0);
        grid->addWidget(box, row, 1, 1, 2);
        connect(m_disc, &QSpinBox::valueChanged, this, [this](int v) {
            if (!m_loading && m_hasTrack)
                emit numberEdited(Field::Disc, v);
        });
        connect(m_discTotal, &QSpinBox::valueChanged, this, [this](int v) {
            if (!m_loading && m_hasTrack)
                emit numberEdited(Field::DiscTotal, v);
        });
        ++row;
    }

    contentLayout->addWidget(tagsGroup);

    // ---------------- Comentario y letra ----------------
    auto *textGroup = new QGroupBox(QStringLiteral("Comentario y letra"), m_content);
    auto *textGrid = new QGridLayout(textGroup);
    textGrid->setColumnStretch(1, 1);
    {
        auto *lbl = new QLabel(Fields::label(Field::Comment));
        m_commentEdit = new QPlainTextEdit;
        m_commentEdit->setFixedHeight(54);
        m_commentEdit->setTabChangesFocus(true);
        m_commentConvert = makeSmallButton(QStringLiteral("あ→A"), QStringLiteral("convertButton"),
                                           QStringLiteral("Convertir este campo a romaji"));
        m_commentRevert = makeSmallButton(QStringLiteral("↶"), QStringLiteral("revertButton"),
                                          QStringLiteral("Restaurar el valor anterior a la conversión"));
        auto *btns = makeButtonBox(m_commentConvert, m_commentRevert);
        lbl->setBuddy(m_commentEdit);
        textGrid->addWidget(lbl, 0, 0, Qt::AlignTop);
        textGrid->addWidget(m_commentEdit, 0, 1);
        textGrid->addWidget(btns, 0, 2, Qt::AlignTop);
        connect(m_commentEdit, &QPlainTextEdit::textChanged, this, [this]() {
            if (m_loading || !m_hasTrack)
                return;
            const QString text = m_commentEdit->toPlainText();
            updateButtons(m_trackCopy);
            emit fieldEdited(Field::Comment, text);
        });
        connect(m_commentConvert, &QToolButton::clicked, this, [this]() {
            emit convertFieldRequested(Field::Comment);
        });
        connect(m_commentRevert, &QToolButton::clicked, this, [this]() {
            emit revertFieldRequested(Field::Comment);
        });
    }
    {
        auto *lbl = new QLabel(Fields::label(Field::Lyrics));
        m_lyricsEdit = new QPlainTextEdit;
        m_lyricsEdit->setFixedHeight(76);
        m_lyricsEdit->setTabChangesFocus(true);
        lbl->setBuddy(m_lyricsEdit);
        textGrid->addWidget(lbl, 1, 0, Qt::AlignTop);
        textGrid->addWidget(m_lyricsEdit, 1, 1, 1, 2);
        connect(m_lyricsEdit, &QPlainTextEdit::textChanged, this, [this]() {
            if (m_loading || !m_hasTrack)
                return;
            emit fieldEdited(Field::Lyrics, m_lyricsEdit->toPlainText());
        });
    }
    contentLayout->addWidget(textGroup);

    // ---------------- Portada ----------------
    auto *coverGroup = new QGroupBox(QStringLiteral("Portada"), m_content);
    auto *coverLayout = new QHBoxLayout(coverGroup);
    m_coverPreview = new QLabel;
    m_coverPreview->setFixedSize(120, 120);
    m_coverPreview->setAlignment(Qt::AlignCenter);
    m_coverPreview->setStyleSheet(QStringLiteral("border: 1px dashed #9ca3af; color: #6b7280;"));
    m_coverPreview->setText(QStringLiteral("Sin portada"));
    m_coverLoad = new QPushButton(QStringLiteral("Cargar portada…"));
    m_coverClear = new QPushButton(QStringLiteral("Quitar portada"));
    auto *coverButtons = new QVBoxLayout;
    coverButtons->addWidget(m_coverLoad);
    coverButtons->addWidget(m_coverClear);
    coverButtons->addStretch(1);
    coverLayout->addWidget(m_coverPreview);
    coverLayout->addLayout(coverButtons);
    coverLayout->addStretch(1);
    contentLayout->addWidget(coverGroup);
    contentLayout->addStretch(1);

    connect(m_coverLoad, &QPushButton::clicked, this, &TrackEditorWidget::chooseCover);
    connect(m_coverClear, &QPushButton::clicked, this, [this]() {
        if (m_hasTrack)
            emit coverCleared();
    });

    setTrack(nullptr);
}

QToolButton *TrackEditorWidget::makeSmallButton(const QString &text, const QString &objectName, const QString &tip)
{
    auto *b = new QToolButton;
    b->setText(text);
    b->setObjectName(objectName);
    b->setToolTip(tip);
    b->setCursor(Qt::PointingHandCursor);
    b->setAutoRaise(true);
    b->setFixedHeight(24);
    b->setVisible(false);
    return b;
}

QWidget *TrackEditorWidget::makeButtonBox(QToolButton *convert, QToolButton *revert)
{
    auto *box = new QWidget;
    auto *h = new QHBoxLayout(box);
    h->setContentsMargins(0, 0, 0, 0);
    h->setSpacing(2);
    h->addWidget(convert);
    h->addWidget(revert);
    box->setFixedWidth(72);
    return box;
}

QLineEdit *TrackEditorWidget::addLineRow(QGridLayout *grid, int row, Field field)
{
    auto *lbl = new QLabel(Fields::label(field));
    auto *edit = new QLineEdit;
    edit->setClearButtonEnabled(true);
    auto *convert = makeSmallButton(QStringLiteral("あ→A"), QStringLiteral("convertButton"),
                                    QStringLiteral("Convertir este campo a romaji"));
    auto *revert = makeSmallButton(QStringLiteral("↶"), QStringLiteral("revertButton"),
                                   QStringLiteral("Restaurar el valor anterior a la conversión"));
    auto *btns = makeButtonBox(convert, revert);
    lbl->setBuddy(edit);
    grid->addWidget(lbl, row, 0);
    grid->addWidget(edit, row, 1);
    grid->addWidget(btns, row, 2);

    m_lines.insert(static_cast<int>(field), LineControls{ edit, convert, revert });

    connect(edit, &QLineEdit::textEdited, this, [this, field](const QString &text) {
        if (m_loading || !m_hasTrack)
            return;
        // Actualiza la visibilidad del boton de conversion con el texto nuevo.
        updateButtons(m_trackCopy);
        emit fieldEdited(field, text);
    });
    connect(convert, &QToolButton::clicked, this, [this, field]() {
        emit convertFieldRequested(field);
    });
    connect(revert, &QToolButton::clicked, this, [this, field]() {
        emit revertFieldRequested(field);
    });
    return edit;
}

bool TrackEditorWidget::isConvertibleField(Field field) const
{
    for (Field f : Fields::kConvertible) {
        if (f == field)
            return true;
    }
    return false;
}

void TrackEditorWidget::updateButtons(const Track &track)
{
    m_trackCopy = track;

    for (auto it = m_lines.constBegin(); it != m_lines.constEnd(); ++it) {
        const Field field = static_cast<Field>(it.key());
        if (!m_hasTrack) {
            it.value().convert->setVisible(false);
            it.value().revert->setVisible(false);
            continue;
        }
        const bool jp = hasJapanese(it.value().edit->text());
        it.value().convert->setVisible(jp);
        it.value().revert->setVisible(track.preConvert.contains(it.key()));
        Q_UNUSED(field);
    }
    if (m_hasTrack) {
        m_commentConvert->setVisible(hasJapanese(m_commentEdit->toPlainText()));
        m_commentRevert->setVisible(track.preConvert.contains(static_cast<int>(Field::Comment)));
    } else {
        m_commentConvert->setVisible(false);
        m_commentRevert->setVisible(false);
    }
}

void TrackEditorWidget::setTrack(const Track *track, int index, int total)
{
    m_loading = true;
    m_hasTrack = (track != nullptr);
    m_content->setEnabled(m_hasTrack);
    m_hint->setVisible(!m_hasTrack);
    if (m_hasTrack && index >= 0 && total > 0) {
        m_positionLabel->setText(QStringLiteral("Pista %1 de %2 · Ctrl+Tab / Ctrl+Shift+Tab para cambiar de pista")
                                     .arg(index + 1).arg(total));
        m_positionLabel->setVisible(true);
    } else {
        m_positionLabel->setVisible(false);
    }

    if (!track) {
        m_trackCopy = Track();
        for (auto it = m_lines.begin(); it != m_lines.end(); ++it)
            it.value().edit->clear();
        m_commentEdit->clear();
        m_lyricsEdit->clear();
        m_year->setValue(0);
        m_track->setValue(0);
        m_trackTotal->setValue(0);
        m_disc->setValue(0);
        m_discTotal->setValue(0);
        showCover(QByteArray());
        updateButtons(m_trackCopy);
        m_loading = false;
        return;
    }

    m_trackCopy = *track;
    for (auto it = m_lines.constBegin(); it != m_lines.constEnd(); ++it) {
        const Field field = static_cast<Field>(it.key());
        it.value().edit->setText(Fields::text(track->current, field));
        it.value().edit->setCursorPosition(0);
    }
    m_commentEdit->setPlainText(track->current.comment);
    m_lyricsEdit->setPlainText(track->current.lyrics);
    m_year->setValue(track->current.year);
    m_track->setValue(track->current.track);
    m_trackTotal->setValue(track->current.trackTotal);
    m_disc->setValue(track->current.disc);
    m_discTotal->setValue(track->current.discTotal);
    showCover(track->current.cover);
    updateButtons(*track);
    m_loading = false;
}

void TrackEditorWidget::showCover(const QByteArray &data)
{
    if (data.isEmpty()) {
        m_coverPreview->setPixmap(QPixmap());
        m_coverPreview->setText(QStringLiteral("Sin portada"));
        m_coverClear->setEnabled(false);
        return;
    }
    QPixmap pm;
    if (pm.loadFromData(data)) {
        m_coverPreview->setText(QString());
        m_coverPreview->setPixmap(pm.scaled(m_coverPreview->size(), Qt::KeepAspectRatio,
                                            Qt::SmoothTransformation));
    } else {
        m_coverPreview->setPixmap(QPixmap());
        m_coverPreview->setText(QStringLiteral("Portada\n(no previsualizable)"));
    }
    m_coverClear->setEnabled(m_hasTrack);
}

void TrackEditorWidget::chooseCover()
{
    const QString path = QFileDialog::getOpenFileName(
        this, QStringLiteral("Elegir imagen de portada"), QString(),
        QStringLiteral("Imágenes (*.jpg *.jpeg *.png)"));
    if (path.isEmpty())
        return;
    QFile f(path);
    const QFileInfo fi(path);
    if (fi.size() > kMaxCoverBytes) {
        QMessageBox::warning(this, QStringLiteral("Portada"),
                             QStringLiteral("La imagen es demasiado grande (máximo 20 MB)."));
        return;
    }
    if (!f.open(QIODevice::ReadOnly)) {
        QMessageBox::warning(this, QStringLiteral("Portada"),
                             QStringLiteral("No se pudo leer la imagen."));
        return;
    }
    const QByteArray data = f.readAll();
    if (data.isEmpty()) {
        QMessageBox::warning(this, QStringLiteral("Portada"), QStringLiteral("La imagen está vacía."));
        return;
    }
    const QString suffix = fi.suffix().toLower();
    const QString mime = (suffix == QLatin1String("png")) ? QStringLiteral("image/png")
                                                          : QStringLiteral("image/jpeg");
    emit coverChanged(data, mime);
}
