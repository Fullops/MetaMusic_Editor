#include "ui/TrackEditorWidget.h"

#include <QApplication>
#include <QFile>
#include <QFileDialog>
#include <QFileInfo>
#include <QFontMetrics>
#include <QGridLayout>
#include <QGroupBox>
#include <QHBoxLayout>
#include <QIcon>
#include <QImage>
#include <QLabel>
#include <QLineEdit>
#include <QMenu>
#include <QMouseEvent>
#include <QMessageBox>
#include <QPainter>
#include <QPainterPath>
#include <QPen>
#include <QPixmap>
#include <QPlainTextEdit>
#include <QPushButton>
#include <QScrollArea>
#include <QSignalBlocker>
#include <QSpinBox>
#include <QToolButton>
#include <QVBoxLayout>

#include <memory>

#include "translit/ArtistCredits.h"
#include "translit/JapaneseDetector.h"
#include "ui/UiTheme.h"

namespace {
constexpr Field kLineFields[] = {
    Field::Title, Field::Artist, Field::Album, Field::AlbumArtist, Field::Composer, Field::Genre
};
constexpr int kMaxCoverBytes = 20 * 1024 * 1024;

// Icono de deshacer dibujado a medida: nitido a cualquier tamano y escalable
// sin depender del glifo de la fuente del sistema (que se veia muy pequeno).
QIcon makeUndoIcon(int px, const QColor &color)
{
    px = qMax(8, px);
    constexpr qreal dpr = 2.0;
    QPixmap pm(QSize(qRound(px * dpr), qRound(px * dpr)));
    pm.setDevicePixelRatio(dpr);
    pm.fill(Qt::transparent);

    QPainter painter(&pm);
    painter.setRenderHint(QPainter::Antialiasing, true);
    painter.scale(px / 100.0, px / 100.0);
    QPen pen(color, 10.0, Qt::SolidLine, Qt::RoundCap, Qt::RoundJoin);
    painter.setPen(pen);
    painter.setBrush(Qt::NoBrush);

    QPainterPath path;
    // Punta de flecha hacia la izquierda.
    path.moveTo(40.0, 15.0);
    path.lineTo(19.0, 35.0);
    path.lineTo(40.0, 55.0);
    // Trazo superior y curva de retorno.
    path.moveTo(23.0, 35.0);
    path.lineTo(60.0, 35.0);
    path.cubicTo(88.0, 35.0, 88.0, 81.0, 58.0, 81.0);
    path.lineTo(36.0, 81.0);
    painter.drawPath(path);
    return QIcon(pm);
}

QString fieldPlaceholder(Field field)
{
    switch (field) {
    case Field::Title:       return QStringLiteral("Título de la pista (texto libre Unicode)");
    case Field::Artist:      return QStringLiteral("Artista (texto libre Unicode)");
    case Field::Album:       return QStringLiteral("Álbum (texto libre Unicode)");
    case Field::AlbumArtist: return QStringLiteral("Artista del álbum (texto libre Unicode)");
    case Field::Composer:    return QStringLiteral("Compositor (texto libre Unicode)");
    case Field::Genre:       return QStringLiteral("Género (texto libre Unicode)");
    default:                 return QString();
    }
}
} // namespace

TrackEditorWidget::TrackEditorWidget(QWidget *parent)
    : QWidget(parent)
{
    auto *outer = new QVBoxLayout(this);
    outer->setContentsMargins(8, 8, 8, 8);

    // Fila superior: posicion de la pista y boton de ayuda.
    auto *topRow = new QHBoxLayout;
    m_positionLabel = new QLabel(this);
    m_positionLabel->setStyleSheet(QStringLiteral("color: #4b5563; padding: 0 2px 2px 2px;"));
    m_positionLabel->setVisible(false);
    m_helpButton = new QToolButton(this);
    m_helpButton->setObjectName(QStringLiteral("editorHelpButton"));
    m_helpButton->setText(QStringLiteral("?"));
    m_helpButton->setToolTip(QStringLiteral("Formatos compatibles y ayuda sobre los campos"));
    m_helpButton->setAutoRaise(true);
    m_helpButton->setCursor(Qt::PointingHandCursor);
    m_helpButton->setAccessibleName(QStringLiteral("Ayuda de formatos y campos"));
    connect(m_helpButton, &QToolButton::clicked, this, &TrackEditorWidget::showHelp);
    topRow->addWidget(m_positionLabel, 1);
    topRow->addWidget(m_helpButton, 0, Qt::AlignRight | Qt::AlignTop);
    outer->addLayout(topRow);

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
        m_year->setToolTip(QStringLiteral("Año de 4 dígitos, p. ej. 2020. Deja 0 («—») si no se conoce."));
        m_year->setAccessibleName(QStringLiteral("Año (4 dígitos)"));
        lbl->setBuddy(m_year);
        grid->addWidget(lbl, row, 0);
        grid->addWidget(m_year, row, 1);
        m_yearRevert = makeRevertButton(Field::Year);
        grid->addWidget(m_yearRevert, row, 2, Qt::AlignRight);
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
        m_track->setToolTip(QStringLiteral("Número de pista (1–999). El total va en el campo «total»."));
        m_trackTotal = new QSpinBox;
        m_trackTotal->setRange(0, 999);
        m_trackTotal->setSpecialValueText(QStringLiteral("—"));
        m_trackTotal->setToolTip(QStringLiteral("Total de pistas del álbum (1–999)."));
        m_track->setMaximumWidth(80);
        m_trackTotal->setMaximumWidth(80);
        h->addWidget(m_track);
        h->addWidget(new QLabel(QStringLiteral("de")));
        h->addWidget(m_trackTotal);
        h->addWidget(new QLabel(QStringLiteral("total")));
        h->addStretch(1);
        lbl->setBuddy(m_track);
        grid->addWidget(lbl, row, 0);
        grid->addWidget(box, row, 1);
        m_trackRevert = makeRevertButton(Field::Track);
        grid->addWidget(m_trackRevert, row, 2, Qt::AlignRight);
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
        m_disc->setToolTip(QStringLiteral("Número de disco (1–99). El total va en el campo «total»."));
        m_discTotal = new QSpinBox;
        m_discTotal->setRange(0, 99);
        m_discTotal->setSpecialValueText(QStringLiteral("—"));
        m_discTotal->setToolTip(QStringLiteral("Total de discos del álbum."));
        m_disc->setMaximumWidth(80);
        m_discTotal->setMaximumWidth(80);
        h->addWidget(m_disc);
        h->addWidget(new QLabel(QStringLiteral("de")));
        h->addWidget(m_discTotal);
        h->addWidget(new QLabel(QStringLiteral("total")));
        h->addStretch(1);
        lbl->setBuddy(m_disc);
        grid->addWidget(lbl, row, 0);
        grid->addWidget(box, row, 1);
        m_discRevert = makeRevertButton(Field::Disc);
        grid->addWidget(m_discRevert, row, 2, Qt::AlignRight);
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

    {
        auto *tagsHint = new QLabel(QStringLiteral(
            "Todos los campos de texto admiten Unicode (kanji, kana, romaji u otros idiomas). "
            "Año: 4 dígitos, p. ej. 2020. Pista y disco: número; el total va en su propio campo."), tagsGroup);
        tagsHint->setObjectName(QStringLiteral("tagsHint"));
        tagsHint->setWordWrap(true);
        tagsHint->setStyleSheet(QStringLiteral("color: #6b7280;"));
        grid->addWidget(tagsHint, row, 0, 1, 3);
        ++row;
    }

    contentLayout->addWidget(tagsGroup);

    // ---------------- Comentario y letra ----------------
    auto *textGroup = new QGroupBox(QStringLiteral("Comentario y letra"), m_content);
    auto *textLayout = new QVBoxLayout(textGroup);
    {
        auto *lbl = new QLabel(Fields::label(Field::Comment));
        m_commentEdit = new QPlainTextEdit;
        m_commentEdit->setObjectName(QStringLiteral("commentEdit"));
        m_commentEdit->setFixedHeight(54);
        m_commentEdit->setTabChangesFocus(true);
        m_commentEdit->setPlaceholderText(
            QStringLiteral("Texto libre Unicode: kanji, kana, romaji u otros idiomas"));
        m_commentEdit->setToolTip(QStringLiteral(
            "Comentario en texto libre Unicode. Se guarda como COMM (MP3/WAV), COMMENT (FLAC/OGG/Opus) o ©cmt (M4A/MP4)."));
        m_commentConvert = makeSmallButton(QStringLiteral("あ→A"), QStringLiteral("convertButton"),
                                           QStringLiteral("Convertir este campo a romaji"));
        m_commentRevert = makeRevertButton(Field::Comment);
        auto *btns = makeButtonBox(m_commentConvert, m_commentRevert);
        lbl->setBuddy(m_commentEdit);
        textLayout->addWidget(lbl);
        textLayout->addWidget(m_commentEdit);
        auto *btnRow = new QHBoxLayout;
        btnRow->addStretch(1);
        btnRow->addWidget(btns);
        textLayout->addLayout(btnRow);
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
    }
    textLayout->addSpacing(4);
    {
        auto *lbl = new QLabel(Fields::label(Field::Lyrics));
        m_lyricsEdit = new QPlainTextEdit;
        m_lyricsEdit->setObjectName(QStringLiteral("lyricsEdit"));
        // Ocupa el alto que sobre junto a la columna de la portada.
        m_lyricsEdit->setSizePolicy(QSizePolicy::Expanding, QSizePolicy::Ignored);
        m_lyricsEdit->setMinimumHeight(76);
        m_lyricsEdit->setTabChangesFocus(true);
        m_lyricsEdit->setPlaceholderText(
            QStringLiteral("Letra en texto plano UTF-8, una línea por verso (cualquier idioma)"));
        m_lyricsEdit->setToolTip(QStringLiteral(
            "Letra en texto plano UTF-8, una línea por verso, sin etiquetas de tiempo LRC. "
            "Se guarda como USLT (MP3/WAV), LYRICS (FLAC/OGG/Opus) o ©lyr (M4A/MP4)."));
        lbl->setBuddy(m_lyricsEdit);
        textLayout->addWidget(lbl);
        textLayout->addWidget(m_lyricsEdit, 1);
        m_lyricsRevert = makeRevertButton(Field::Lyrics);
        textLayout->addWidget(m_lyricsRevert, 0, Qt::AlignRight);
        auto *lyricsHint = new QLabel(QStringLiteral(
            "Letra: texto plano UTF-8, una línea por verso (sin etiquetas LRC). Compatible con todos los formatos: "
            "USLT en MP3/WAV, LYRICS en FLAC/OGG/Opus y ©lyr en M4A/MP4."), textGroup);
        lyricsHint->setObjectName(QStringLiteral("lyricsHint"));
        lyricsHint->setWordWrap(true);
        lyricsHint->setStyleSheet(QStringLiteral("color: #6b7280;"));
        textLayout->addWidget(lyricsHint);
        connect(m_lyricsEdit, &QPlainTextEdit::textChanged, this, [this]() {
            if (m_loading || !m_hasTrack)
                return;
            emit fieldEdited(Field::Lyrics, m_lyricsEdit->toPlainText());
        });
    }
    // Comentario y letra a la izquierda y portada a la derecha, para ver la
    // portada sin desplazar el panel.
    auto *bottomRow = new QHBoxLayout;
    bottomRow->addWidget(textGroup, 1);
    contentLayout->addLayout(bottomRow);

    // ---------------- Portada ----------------
    auto *coverGroup = new QGroupBox(QStringLiteral("Portada"), m_content);
    auto *coverLayout = new QVBoxLayout(coverGroup);
    m_coverPreview = new QLabel;
    m_coverPreview->setObjectName(QStringLiteral("coverPreview"));
    m_coverPreview->setFixedSize(220, 220);
    m_coverPreview->setAlignment(Qt::AlignCenter);
    m_coverPreview->setStyleSheet(QStringLiteral("border: 1px dashed #9ca3af; color: #6b7280;"));
    m_coverPreview->setText(QStringLiteral("Sin portada"));
    m_coverPreview->setCursor(Qt::PointingHandCursor);
    m_coverPreview->setToolTip(QStringLiteral("Pulsa para elegir otra portada"));
    m_coverPreview->installEventFilter(this);
    m_coverLoad = new QPushButton(QStringLiteral("Cargar portada…"));
    m_coverClear = new QPushButton(QStringLiteral("Quitar portada"));
    m_coverRevert = new QPushButton(QStringLiteral("Restaurar portada original"));
    m_coverRevert->setObjectName(QStringLiteral("coverRevert"));
    m_coverRevert->setToolTip(QStringLiteral("Recuperar la portada del archivo original"));
    m_coverHint = new QLabel(QStringLiteral("Formatos de imagen: JPG o PNG, hasta 20 MB."), coverGroup);
    m_coverHint->setObjectName(QStringLiteral("coverHint"));
    m_coverHint->setWordWrap(true);
    m_coverHint->setStyleSheet(QStringLiteral("color: #6b7280;"));
    coverLayout->addWidget(m_coverPreview, 0, Qt::AlignHCenter);
    coverLayout->addWidget(m_coverLoad);
    coverLayout->addWidget(m_coverClear);
    coverLayout->addWidget(m_coverRevert);
    coverLayout->addWidget(m_coverHint);
    coverLayout->addStretch(1);
    bottomRow->addWidget(coverGroup);
    contentLayout->addStretch(1);

    connect(m_coverLoad, &QPushButton::clicked, this, &TrackEditorWidget::chooseCover);
    connect(m_coverRevert, &QPushButton::clicked, this, [this]() {
        if (m_hasTrack)
            emit revertCoverRequested();
    });
    connect(m_coverClear, &QPushButton::clicked, this, [this]() {
        if (m_hasTrack)
            emit coverCleared();
    });

    setTrack(nullptr);
    applyAppearance();
}

QToolButton *TrackEditorWidget::makeSmallButton(const QString &text, const QString &objectName, const QString &tip)
{
    auto *b = new QToolButton;
    b->setObjectName(objectName);
    if (objectName == QLatin1String("revertButton")) {
        b->setToolButtonStyle(Qt::ToolButtonIconOnly);
        b->setIconSize(QSize(18, 18));
    } else {
        b->setText(text);
    }
    b->setToolTip(tip);
    b->setAccessibleName(tip);
    b->setCursor(Qt::PointingHandCursor);
    b->setAutoRaise(true);
    b->setVisible(false);
    // Mantener el hueco aunque el boton este oculto para que los campos no
    // cambien de ancho al aparecer/desaparecer.
    QSizePolicy sp = b->sizePolicy();
    sp.setRetainSizeWhenHidden(true);
    b->setSizePolicy(sp);
    return b;
}

QToolButton *TrackEditorWidget::makeRevertButton(Field field)
{
    QString tip;
    QString name = Fields::label(field);
    if (field == Field::Track) {
        tip = QStringLiteral("Restaurar el número de pista y el total originales");
    } else if (field == Field::Disc) {
        tip = QStringLiteral("Restaurar el número de disco y el total originales");
    } else {
        tip = QStringLiteral("Restaurar el valor original de «%1»").arg(name);
    }
    QToolButton *button = makeSmallButton(QString(), QStringLiteral("revertButton"), tip);
    connect(button, &QToolButton::clicked, this, [this, field]() {
        emit revertFieldRequested(field);
    });
    return button;
}

QWidget *TrackEditorWidget::makeButtonBox(QToolButton *convert, QToolButton *revert)
{
    auto *box = new QWidget;
    auto *h = new QHBoxLayout(box);
    h->setContentsMargins(0, 0, 0, 0);
    h->setSpacing(2);
    h->addWidget(convert);
    h->addWidget(revert);
    return box;
}

QLineEdit *TrackEditorWidget::addLineRow(QGridLayout *grid, int row, Field field)
{
    auto *lbl = new QLabel(Fields::label(field));
    auto *edit = new QLineEdit;
    edit->setObjectName(QStringLiteral("edit_") + Fields::key(field));
    edit->setClearButtonEnabled(true);
    edit->setPlaceholderText(fieldPlaceholder(field));
    edit->setToolTip(QStringLiteral("%1 — texto libre Unicode (kanji, kana, romaji u otros idiomas).")
                         .arg(Fields::label(field)));
    auto *convert = makeSmallButton(QStringLiteral("あ→A"), QStringLiteral("convertButton"),
                                    QStringLiteral("Convertir este campo a romaji"));
    auto *revert = makeRevertButton(field);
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
    // Campos con autores.
    if (field == Field::Artist || field == Field::AlbumArtist || field == Field::Composer) {
        edit->setContextMenuPolicy(Qt::CustomContextMenu);
        connect(edit, &QWidget::customContextMenuRequested, this, [this, edit, field](const QPoint &pos) {
            std::unique_ptr<QMenu> menu(artistMenu(field, edit->cursorPositionAt(pos)));
            menu->exec(edit->mapToGlobal(pos));
        });
    }
    return edit;
}

QMenu *TrackEditorWidget::artistMenu(Field field, int position)
{
    QLineEdit *edit = m_lines.value(static_cast<int>(field)).edit;
    QMenu *menu = edit->createStandardContextMenu();
    if (!m_hasTrack)
        return menu;

    // Con texto seleccionado manda la seleccion.
    const QString text = edit->text();
    const QString selected = edit->selectedText().trimmed();
    if (!selected.isEmpty())
        position = edit->selectionStart();
    const QString name = selected.isEmpty() ? ArtistCredits::nameAt(text, position) : selected;
    if (name.isEmpty())
        return menu;

    menu->addSeparator();
    QAction *addName = menu->addAction(QStringLiteral("Añadir «%1» a Nombres").arg(name));
    addName->setObjectName(QStringLiteral("addNameAction"));
    connect(addName, &QAction::triggered, this, [this, name]() { emit addNameRequested(name); });

    // La correccion necesita el japones: el de la seleccion o el que habia
    // antes de convertir. El romaji es el que se ve ahora.
    const int key = static_cast<int>(field);
    const QString source = m_trackCopy.preConvert.contains(key) ? m_trackCopy.preConvert.value(key)
                                                                : Fields::text(m_trackCopy.original, field);
    const bool selectedJapanese = hasJapanese(selected);
    const QString japanese = selectedJapanese ? selected
                                              : ArtistCredits::japaneseName(source, text, position);
    const QString whole = ArtistCredits::nameAt(text, position);
    const QString romaji = hasJapanese(whole) ? QString() : whole;

    QAction *addCorrection = menu->addAction(
        japanese.isEmpty() ? QStringLiteral("Añadir corrección (no hay texto japonés de este artista)")
                           : QStringLiteral("Añadir corrección de «%1»…").arg(japanese));
    addCorrection->setObjectName(QStringLiteral("addCorrectionAction"));
    addCorrection->setEnabled(!japanese.isEmpty());
    connect(addCorrection, &QAction::triggered, this,
            [this, japanese, romaji]() { emit addCorrectionRequested(japanese, romaji); });
    return menu;
}

bool TrackEditorWidget::isConvertibleField(Field field) const
{
    for (Field f : Fields::kConvertible) {
        if (f == field)
            return true;
    }
    return false;
}

void TrackEditorWidget::applyAppearance()
{
    // Portada: 220 px al 100 % de la escala de iconos (160..320).
    const QSize coverSize = UiTheme::scaledCoverSize();
    if (m_coverPreview->size() != coverSize)
        m_coverPreview->setFixedSize(coverSize);
    renderCover();

    // Botones de icono (あ→A, deshacer, ?): escalan con fuente e iconos.
    const double fs = UiTheme::fontScale() / 100.0;
    const double icons = UiTheme::iconScale() / 100.0;
    const double factor = fs * icons;
    QFont iconFont = UiTheme::baseFont();
    if (iconFont.pointSizeF() > 0.0)
        iconFont.setPointSizeF(qMax(1.0, iconFont.pointSizeF() * factor));
    else if (iconFont.pixelSize() > 0)
        iconFont.setPixelSize(qMax(1, qRound(iconFont.pixelSize() * factor)));
    // El icono de deshacer es un dibujo propio: 18 px al 100 % y crece con
    // ambas escalas (fuente e iconos), siempre dentro del boton.
    const int iconPx = qMax(16, qRound(18.0 * factor));
    const int buttonHeight = qMax(28, iconPx + 10);
    const QColor iconColor = QApplication::palette().color(QPalette::WindowText);

    const auto styleIconButton = [&](QToolButton *b) {
        if (!b)
            return;
        b->setFont(iconFont);
        b->setFixedHeight(buttonHeight);
        if (b->objectName() == QLatin1String("revertButton")) {
            b->setIcon(makeUndoIcon(iconPx, iconColor));
            b->setIconSize(QSize(iconPx, iconPx));
            b->setMinimumWidth(buttonHeight);
        } else {
            b->setMinimumWidth(buttonHeight + 2);
        }
    };
    styleIconButton(m_commentConvert);
    styleIconButton(m_commentRevert);
    styleIconButton(m_lyricsRevert);
    styleIconButton(m_yearRevert);
    styleIconButton(m_trackRevert);
    styleIconButton(m_discRevert);
    for (auto it = m_lines.constBegin(); it != m_lines.constEnd(); ++it) {
        styleIconButton(it.value().convert);
        styleIconButton(it.value().revert);
    }
    if (m_helpButton) {
        m_helpButton->setFont(iconFont);
        m_helpButton->setFixedSize(buttonHeight, buttonHeight);
    }

    // Alturas de los textos multilinea proporcionales a la escala de fuente.
    const int lineH = QFontMetrics(QApplication::font()).lineSpacing();
    m_commentEdit->setFixedHeight(qMax(qRound(54 * fs), lineH * 2 + 12));
    m_lyricsEdit->setMinimumHeight(qMax(qRound(76 * fs), lineH * 3 + 16));
}

void TrackEditorWidget::updateButtons(const Track &track)
{
    m_trackCopy = track;
    const auto changed = [this, &track](Field field) {
        return m_hasTrack && TrackUtil::fieldChanged(track, field);
    };

    for (auto it = m_lines.constBegin(); it != m_lines.constEnd(); ++it) {
        it.value().convert->setVisible(m_hasTrack && hasJapanese(it.value().edit->text()));
        it.value().revert->setVisible(changed(static_cast<Field>(it.key())));
    }
    m_commentConvert->setVisible(m_hasTrack && hasJapanese(m_commentEdit->toPlainText()));
    m_commentRevert->setVisible(changed(Field::Comment));
    m_lyricsRevert->setVisible(changed(Field::Lyrics));
    m_yearRevert->setVisible(changed(Field::Year));
    m_trackRevert->setVisible(changed(Field::Track) || changed(Field::TrackTotal));
    m_discRevert->setVisible(changed(Field::Disc) || changed(Field::DiscTotal));
    // Portada guardada en memoria: distinta de la del archivo original.
    m_coverRevert->setVisible(m_hasTrack && track.coverStored);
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
        m_coverLoading = false;
        m_coverHasCover = false;
        m_coverImage = QImage();
        renderCover();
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
    updateButtons(*track);
    m_loading = false;
}

bool TrackEditorWidget::hasCachedCover(const QString &cacheKey) const
{
    return !cacheKey.isEmpty() && m_coverCache.contains(cacheKey);
}

void TrackEditorWidget::clearCoverCache()
{
    m_coverCache.clear();
    m_coverCacheOrder.clear();
}

void TrackEditorWidget::touchCoverKey(const QString &key)
{
    m_coverCacheOrder.removeAll(key);
    m_coverCacheOrder.append(key);
}

void TrackEditorWidget::cacheCover(const QString &key, const CoverCacheEntry &entry)
{
    m_coverCache.insert(key, entry);
    touchCoverKey(key);
    while (m_coverCacheOrder.size() > kCoverCacheMax) {
        const QString oldest = m_coverCacheOrder.takeFirst();
        m_coverCache.remove(oldest);
    }
}

void TrackEditorWidget::setCover(const QByteArray &data, const QString &mime, const QString &cacheKey)
{
    m_coverLoading = false;
    CoverCacheEntry entry;
    bool fromCache = false;
    if (!cacheKey.isEmpty() && m_coverCache.contains(cacheKey)) {
        entry = m_coverCache.value(cacheKey);
        touchCoverKey(cacheKey);
        fromCache = true;
    }
    if (!fromCache) {
        if (!data.isEmpty()) {
            entry.hasCover = true;
            // Las portadas vienen de archivos de terceros: solo se decodifican
            // JPEG y PNG, reconocidos por su firma.
            const char *format = data.startsWith("\xFF\xD8\xFF") ? "JPG"
                                 : data.startsWith("\x89PNG") ? "PNG" : nullptr;
            QImage img;
            if (format && img.loadFromData(data, format)) {
                constexpr int kMaxThumb = 320;
                if (img.width() > kMaxThumb || img.height() > kMaxThumb)
                    img = img.scaled(kMaxThumb, kMaxThumb, Qt::KeepAspectRatio, Qt::SmoothTransformation);
                entry.image = img;
            }
            Q_UNUSED(mime);
        } else {
            entry.hasCover = false;
        }
        if (!cacheKey.isEmpty())
            cacheCover(cacheKey, entry);
    }
    m_coverHasCover = entry.hasCover;
    m_coverImage = entry.image;
    renderCover();
}

void TrackEditorWidget::setCoverLoading()
{
    m_coverLoading = true;
    renderCover();
}

void TrackEditorWidget::renderCover()
{
    if (m_coverLoading) {
        m_coverPreview->setPixmap(QPixmap());
        m_coverPreview->setText(QStringLiteral("Cargando portada…"));
        m_coverClear->setEnabled(false);
        return;
    }
    if (!m_coverHasCover) {
        m_coverPreview->setPixmap(QPixmap());
        m_coverPreview->setText(QStringLiteral("Sin portada"));
        m_coverClear->setEnabled(false);
        return;
    }
    if (m_coverImage.isNull()) {
        m_coverPreview->setPixmap(QPixmap());
        m_coverPreview->setText(QStringLiteral("Portada\n(no previsualizable)"));
        m_coverClear->setEnabled(m_hasTrack);
        return;
    }
    const QPixmap pm = QPixmap::fromImage(m_coverImage.scaled(
        m_coverPreview->size(), Qt::KeepAspectRatio, Qt::SmoothTransformation));
    m_coverPreview->setText(QString());
    m_coverPreview->setPixmap(pm);
    m_coverClear->setEnabled(m_hasTrack);
}

void TrackEditorWidget::showHelp()
{
    QMessageBox::information(
        this, QStringLiteral("Formatos y ayuda de campos"),
        QStringLiteral(
            "Formatos de audio compatibles:\n"
            "• MP3 (.mp3): etiquetas ID3v2.3 (UTF-16; se respeta 2.4 si el archivo ya lo usa)\n"
            "• FLAC (.flac): Vorbis comments\n"
            "• WAV (.wav): chunk ID3v2\n"
            "• OGG Vorbis (.ogg) y Opus (.opus): Vorbis comments\n"
            "• M4A/MP4 (.m4a, .mp4): átomos iTunes\n\n"
            "Campos de texto (título, artista, álbum, álbum artist, compositor, género, comentario y letra): "
            "admiten texto libre Unicode (kanji, kana, romaji u otros idiomas).\n"
            "Año: número de 4 dígitos, p. ej. 2020.\n"
            "Pista y disco: número (1–999 / 1–99); el total va en su propio campo.\n\n"
            "Letra: texto plano UTF-8, una línea por verso, sin etiquetas de tiempo LRC. "
            "Se guarda como USLT (MP3/WAV), LYRICS (FLAC/OGG/Opus) o ©lyr (M4A/MP4).\n"
            "Comentario: texto libre Unicode; COMM (MP3/WAV), COMMENT (FLAC/OGG/Opus) o ©cmt (M4A/MP4).\n"
            "Portada: JPG o PNG, hasta 20 MB.\n\n"
            "Al guardar o convertir siempre se crean archivos nuevos: los originales no se modifican."));
}

bool TrackEditorWidget::eventFilter(QObject *watched, QEvent *event)
{
    if (watched == m_coverPreview && event->type() == QEvent::MouseButtonRelease) {
        const auto *mouse = static_cast<QMouseEvent *>(event);
        if (m_hasTrack && mouse->button() == Qt::LeftButton
            && m_coverPreview->rect().contains(mouse->position().toPoint())) {
            chooseCover();
            return true;
        }
    }
    return QWidget::eventFilter(watched, event);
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
