#include "ui/TrackEditorWidget.h"

#include <QApplication>
#include <QFile>
#include <QFileDialog>
#include <QFileInfo>
#include <QFrame>
#include <QFontMetrics>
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
#include <QScrollArea>
#include <QSignalBlocker>
#include <QSpinBox>
#include <QDate>
#include <QTabWidget>
#include <QToolButton>
#include <QVBoxLayout>

#include <memory>

#include "translit/ArtistCredits.h"
#include "translit/JapaneseDetector.h"
#include "ui/UiIcons.h"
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

void releaseSpaceWhenHidden(QWidget *widget)
{
    QSizePolicy policy = widget->sizePolicy();
    policy.setRetainSizeWhenHidden(false);
    widget->setSizePolicy(policy);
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
    m_positionLabel->setProperty("muted", true);
    m_positionLabel->setToolTip(QStringLiteral("Ctrl+Tab / Ctrl+Shift+Tab para cambiar de pista"));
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
    m_hint->setProperty("muted", true);
    m_hint->setStyleSheet(QStringLiteral("padding: 24px;"));
    outer->addWidget(m_hint);

    m_content = new QWidget(this);
    outer->addWidget(m_content);

    auto *contentLayout = new QVBoxLayout(m_content);
    contentLayout->setContentsMargins(0, 0, 0, 0);

    // ---------------- Portada y datos principales ----------------
    // Portada grande y centrada, con el titulo, el artista y los datos debajo.
    m_coverPreview = new QLabel;
    m_coverPreview->setObjectName(QStringLiteral("coverPreview"));
    m_coverPreview->setAlignment(Qt::AlignCenter);
    m_coverPreview->setWordWrap(true);
    m_coverPreview->setProperty("muted", true);
    m_coverPreview->setAccessibleName(QStringLiteral("Portada"));
    m_coverPreview->setCursor(Qt::PointingHandCursor);
    m_coverPreview->setToolTip(QStringLiteral("Pulsa para elegir otra portada (JPG o PNG, hasta 20 MB)"));
    m_coverPreview->installEventFilter(this);
    contentLayout->addWidget(m_coverPreview, 0, Qt::AlignHCenter);
    contentLayout->addSpacing(8);

    // Lapiz en la esquina superior derecha de la portada, con sus acciones.
    m_coverEdit = new QToolButton(m_coverPreview);
    m_coverEdit->setObjectName(QStringLiteral("coverEdit"));
    m_coverEdit->setIcon(UiIcons::icon(UiIcons::Glyph::Edit, QColor(Qt::white)));
    m_coverEdit->setToolTip(QStringLiteral("Editar la portada"));
    m_coverEdit->setAccessibleName(QStringLiteral("Editar la portada"));
    m_coverEdit->setCursor(Qt::PointingHandCursor);
    m_coverEdit->setPopupMode(QToolButton::InstantPopup);
    auto *coverMenu = new QMenu(m_coverEdit);
    QAction *coverLoad = coverMenu->addAction(QStringLiteral("Cargar portada…"));
    coverLoad->setObjectName(QStringLiteral("coverLoad"));
    connect(coverLoad, &QAction::triggered, this, &TrackEditorWidget::chooseCover);
    m_coverClear = coverMenu->addAction(QStringLiteral("Quitar portada"));
    m_coverClear->setObjectName(QStringLiteral("coverClear"));
    m_coverRevert = coverMenu->addAction(QStringLiteral("Restaurar portada original"));
    m_coverRevert->setObjectName(QStringLiteral("coverRevert"));
    m_coverEdit->setMenu(coverMenu);

    // Titulo y artista se editan aqui mismo.
    addLineRow(contentLayout, Field::Title, true);
    addLineRow(contentLayout, Field::Artist, true);
    // El nombre del archivo viene de terceros: siempre como texto plano.
    m_headerFile = new QLabel;
    m_headerFile->setObjectName(QStringLiteral("headerFile"));
    m_headerFile->setProperty("muted", true);
    m_headerFile->setTextFormat(Qt::PlainText);
    m_headerFile->setWordWrap(true);
    m_headerFile->setAlignment(Qt::AlignHCenter);
    m_headerFile->setSizePolicy(QSizePolicy::Ignored, QSizePolicy::Preferred);
    contentLayout->addWidget(m_headerFile);
    contentLayout->addSpacing(6);

    m_tabs = new QTabWidget(m_content);
    m_tabs->setObjectName(QStringLiteral("editorTabs"));
    m_tabs->setDocumentMode(true);
    contentLayout->addWidget(m_tabs, 1);

    // ---------------- Etiquetas ----------------
    auto *tagsPage = new QWidget;
    auto *tagsLayout = new QVBoxLayout(tagsPage);
    tagsLayout->setContentsMargins(0, 8, 0, 0);
    tagsPage->setToolTip(QStringLiteral(
        "Todos los campos de texto admiten Unicode (kanji, kana, romaji u otros idiomas). "
        "Año: 4 dígitos, p. ej. 2020. Pista y disco: número; el total va en su propio campo."));
    auto *fields = new QVBoxLayout;
    fields->setSpacing(2);
    tagsLayout->addLayout(fields);
    m_tabs->addTab(tagsPage, QStringLiteral("Etiquetas"));

    for (Field f : kLineFields) {
        if (f != Field::Title && f != Field::Artist) // estan en la cabecera
            addLineRow(fields, f);
    }

    // Año, pista y disco en una fila, cada uno con su boton de deshacer.
    auto *numbers = new QHBoxLayout;
    numbers->setSpacing(10);
    const auto makeSpin = [](int maximum, const QString &tip) {
        auto *spin = new QSpinBox;
        spin->setButtonSymbols(QAbstractSpinBox::NoButtons);
        spin->setRange(0, maximum);
        spin->setSpecialValueText(QStringLiteral("—"));
        spin->setToolTip(tip);
        return spin;
    };
    const auto addGroup = [numbers](Field field, QToolButton *revert, QSpinBox *value, QSpinBox *total) {
        auto *column = new QVBoxLayout;
        column->setSpacing(2);
        auto *head = new QHBoxLayout;
        auto *label = new QLabel(Fields::label(field));
        label->setBuddy(value);
        head->addWidget(label);
        head->addStretch(1);
        column->addLayout(head);
        auto *box = new QFrame;
        box->setObjectName(QStringLiteral("numberBox"));
        auto *spins = new QHBoxLayout(box);
        spins->setContentsMargins(8, 0, 4, 0);
        box->setMinimumHeight(34);
        spins->setSpacing(4);
        // Cada numero lleva sus flechas al lado, una encima de otra.
        const auto addSpin = [spins](QSpinBox *spin) {
            spins->addWidget(spin, 1);
            auto *arrows = new QVBoxLayout;
            arrows->setSpacing(0);
            arrows->addStretch(1);
            for (const bool up : { true, false }) {
                auto *step = new QToolButton;
                step->setObjectName(up ? QStringLiteral("stepUp") : QStringLiteral("stepDown"));
                step->setProperty("stepper", true);
                step->setIcon(UiIcons::icon(up ? UiIcons::Glyph::ChevronUp : UiIcons::Glyph::ChevronDown));
                step->setToolTip(up ? QStringLiteral("Aumentar") : QStringLiteral("Disminuir"));
                step->setAccessibleName(step->toolTip());
                step->setFocusPolicy(Qt::NoFocus); // con teclado ya valen las flechas
                step->setAutoRepeat(true);         // mantener pulsado avanza seguido
                QObject::connect(step, &QToolButton::clicked, spin, [spin, up] {
                    // Un año vacio empieza por el actual, no por el 1.
                    if (up && spin->value() == 0 && spin->maximum() == 9999)
                        spin->setValue(QDate::currentDate().year());
                    else
                        spin->stepBy(up ? 1 : -1);
                });
                arrows->addWidget(step);
            }
            arrows->addStretch(1);
            spins->addLayout(arrows);
        };
        addSpin(value);
        if (total) {
            // Una linea de arriba abajo: son dos campos, numero y total.
            auto *divider = new QFrame;
            divider->setObjectName(QStringLiteral("numberDivider"));
            divider->setFixedWidth(1);
            spins->addSpacing(2);
            spins->addWidget(divider);
            spins->addSpacing(4);
            addSpin(total);
        }
        releaseSpaceWhenHidden(revert);
        revert->setProperty("inField", true);
        spins->addWidget(revert);
        column->addWidget(box);
        numbers->addLayout(column, total ? 3 : 2);
    };

    m_year = makeSpin(9999, QStringLiteral("Año de 4 dígitos, p. ej. 2020. Deja 0 («—») si no se conoce."));
    m_year->setAccessibleName(QStringLiteral("Año (4 dígitos)"));
    m_track = makeSpin(999, QStringLiteral("Número de pista (1–999). El total va en el segundo campo."));
    m_trackTotal = makeSpin(999, QStringLiteral("Total de pistas del álbum (1–999)."));
    m_trackTotal->setAccessibleName(QStringLiteral("Total de pistas"));
    m_disc = makeSpin(99, QStringLiteral("Número de disco (1–99). El total va en el segundo campo."));
    m_discTotal = makeSpin(99, QStringLiteral("Total de discos del álbum."));
    m_discTotal->setAccessibleName(QStringLiteral("Total de discos"));
    m_yearRevert = makeRevertButton(Field::Year);
    m_trackRevert = makeRevertButton(Field::Track);
    m_discRevert = makeRevertButton(Field::Disc);
    addGroup(Field::Year, m_yearRevert, m_year, nullptr);
    addGroup(Field::Track, m_trackRevert, m_track, m_trackTotal);
    addGroup(Field::Disc, m_discRevert, m_disc, m_discTotal);
    tagsLayout->addSpacing(4);
    tagsLayout->addLayout(numbers);
    tagsLayout->addStretch(1);

    const std::pair<QSpinBox *, Field> spins[] = {
        { m_year, Field::Year }, { m_track, Field::Track }, { m_trackTotal, Field::TrackTotal },
        { m_disc, Field::Disc }, { m_discTotal, Field::DiscTotal }
    };
    for (const auto &[spin, field] : spins) {
        connect(spin, &QSpinBox::valueChanged, this, [this, field = field](int v) {
            if (!m_loading && m_hasTrack)
                emit numberEdited(field, v);
        });
    }

    // ---------------- Comentario y letra ----------------
    auto *textPage = new QWidget;
    auto *textLayout = new QVBoxLayout(textPage);
    textLayout->setContentsMargins(0, 8, 0, 0);
    m_tabs->addTab(textPage, QStringLiteral("Letra y comentario"));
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
        lbl->setBuddy(m_commentEdit);
        // Los botones van al final de la fila de la etiqueta.
        auto *head = new QHBoxLayout;
        head->setSpacing(2);
        head->addWidget(lbl);
        head->addStretch(1);
        head->addWidget(m_commentConvert);
        head->addWidget(m_commentRevert);
        textLayout->addLayout(head);
        textLayout->addWidget(m_commentEdit);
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
        m_lyricsRevert = makeRevertButton(Field::Lyrics);
        auto *head = new QHBoxLayout;
        head->addWidget(lbl);
        head->addStretch(1);
        head->addWidget(m_lyricsRevert);
        textLayout->addLayout(head);
        textLayout->addWidget(m_lyricsEdit, 1);
        connect(m_lyricsEdit, &QPlainTextEdit::textChanged, this, [this]() {
            if (m_loading || !m_hasTrack)
                return;
            emit fieldEdited(Field::Lyrics, m_lyricsEdit->toPlainText());
        });
    }
    connect(m_coverRevert, &QAction::triggered, this, [this]() {
        if (m_hasTrack)
            emit revertCoverRequested();
    });
    connect(m_coverClear, &QAction::triggered, this, [this]() {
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

QLineEdit *TrackEditorWidget::addLineRow(QVBoxLayout *layout, Field field, bool header)
{
    auto *lbl = new QLabel(Fields::label(field));
    auto *edit = new QLineEdit;
    edit->setObjectName(QStringLiteral("edit_") + Fields::key(field));
    edit->setClearButtonEnabled(!header);
    edit->setPlaceholderText(header ? Fields::label(field) : fieldPlaceholder(field));
    if (header) {
        edit->setProperty("header", true);
        edit->setAlignment(Qt::AlignHCenter);
        edit->setAccessibleName(Fields::label(field));
    }
    edit->setToolTip(QStringLiteral("%1 — texto libre Unicode (kanji, kana, romaji u otros idiomas).")
                         .arg(Fields::label(field)));
    auto *convert = makeSmallButton(QStringLiteral("あ→A"), QStringLiteral("convertButton"),
                                    QStringLiteral("Convertir este campo a romaji"));
    auto *revert = makeRevertButton(field);
    lbl->setBuddy(edit);

    if (header) {
        lbl->setParent(edit); // sin etiqueta visible: la posicion ya dice que es
        lbl->hide();
    } else {
        layout->addWidget(lbl);
    }

    // «あ→A» y deshacer van dentro del campo, a la izquierda del boton de borrar.
    // Ocultos no reservan sitio, para que el otro quede junto a la «x».
    for (QToolButton *button : { convert, revert })
        releaseSpaceWhenHidden(button);
    auto *inside = new QHBoxLayout(edit);
    inside->setContentsMargins(0, 0, header ? 6 : 30, 0);
    inside->setSpacing(2);
    inside->addStretch(1);
    inside->addWidget(convert);
    inside->addWidget(revert);
    revert->setProperty("inField", true);
    layout->addWidget(edit);

    auto *previous = new QLabel;
    previous->setObjectName(QStringLiteral("previous_") + Fields::key(field));
    previous->setProperty("muted", true);
    previous->setTextFormat(Qt::PlainText);
    previous->setWordWrap(true);
    previous->setSizePolicy(QSizePolicy::Ignored, QSizePolicy::Preferred);
    previous->setVisible(false);
    if (header)
        previous->setAlignment(Qt::AlignHCenter);
    layout->addWidget(previous);
    layout->addSpacing(header ? 0 : 6);

    m_lines.insert(static_cast<int>(field), LineControls{ edit, convert, revert, previous });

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
    // Portada: 180 px al 100 % de la escala de iconos (150..260).
    const QSize coverSize = UiTheme::scaledCoverSize();
    if (m_coverPreview->size() != coverSize)
        m_coverPreview->setFixedSize(coverSize);
    const int pencil = qRound(30.0 * UiTheme::iconScale() / 100.0);
    m_coverEdit->setFixedSize(pencil, pencil);
    m_coverEdit->setIconSize(QSize(pencil * 6 / 10, pencil * 6 / 10));
    m_coverEdit->move(coverSize.width() - pencil - 8, 8);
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
            // Dentro de un campo el boton va a la altura de la «x» de borrar.
            const bool inside = b->property("inField").toBool();
            const int size = inside ? qMax(12, qRound(13.0 * factor)) : iconPx;
            const int side = inside ? size + 8 : buttonHeight;
            b->setIcon(makeUndoIcon(size, iconColor));
            b->setIconSize(QSize(size, size));
            b->setFixedHeight(side);
            b->setMinimumWidth(side);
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
    const int stepSide = qRound(14.0 * factor);
    for (QToolButton *step : findChildren<QToolButton *>()) {
        if (step->property("stepper").toBool()) {
            step->setFixedSize(stepSide + 6, stepSide);
            step->setIconSize(QSize(stepSide - 2, stepSide - 2));
        }
    }
    for (auto it = m_lines.constBegin(); it != m_lines.constEnd(); ++it) {
        styleIconButton(it.value().convert);
        styleIconButton(it.value().revert);
    }
    if (m_helpButton) {
        m_helpButton->setFont(iconFont);
        m_helpButton->setFixedSize(buttonHeight, buttonHeight);
    }

    QFont titleFont = QApplication::font();
    titleFont.setBold(true);
    if (titleFont.pointSizeF() > 0.0)
        titleFont.setPointSizeF(titleFont.pointSizeF() * 1.5);
    if (QLineEdit *title = m_lines.value(static_cast<int>(Field::Title)).edit)
        title->setFont(titleFont);
    // El artista, algo menor que el titulo pero mayor que el resto.
    QFont artistFont = QApplication::font();
    if (artistFont.pointSizeF() > 0.0)
        artistFont.setPointSizeF(artistFont.pointSizeF() * 1.22);
    if (QLineEdit *artist = m_lines.value(static_cast<int>(Field::Artist)).edit)
        artist->setFont(artistFont);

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
        const bool japanese = m_hasTrack && hasJapanese(it.value().edit->text());
        it.value().convert->setVisible(japanese);
        const Field field = static_cast<Field>(it.key());
        const bool fieldChanged = changed(field);
        it.value().revert->setVisible(fieldChanged);
        // El texto no pasa por debajo de los botones visibles.
        int buttons = japanese ? it.value().convert->sizeHint().width() : 0;
        if (fieldChanged)
            buttons += qMax(it.value().revert->minimumWidth(), it.value().revert->sizeHint().width()) + 2;
        // En la cabecera el margen es igual a ambos lados para no descentrar.
        const bool centered = it.value().edit->property("header").toBool();
        it.value().edit->setTextMargins(centered ? buttons : 0, 0, buttons, 0);
        const QString before = fieldChanged ? Fields::text(track.original, field) : QString();
        it.value().previous->setText(before.isEmpty() ? QStringLiteral("Antes: (vacío)")
                                                      : QStringLiteral("Antes: %1").arg(before));
        it.value().previous->setVisible(fieldChanged);
    }
    QStringList details;
    if (m_hasTrack) {
        if (track.durationMs > 0) {
            const int seconds = (track.durationMs + 500) / 1000;
            details << QStringLiteral("%1:%2").arg(seconds / 60).arg(seconds % 60, 2, 10, QLatin1Char('0'));
        }
        details << QFileInfo(track.filePath).fileName();
    }
    m_headerFile->setText(details.join(QStringLiteral(" · ")));
    // Un punto avisa de cambios en la pestaña que no se esta viendo.
    const bool textChanged = changed(Field::Comment) || changed(Field::Lyrics);
    m_tabs->setTabText(1, textChanged ? QStringLiteral("Letra y comentario •")
                                      : QStringLiteral("Letra y comentario"));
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
        m_positionLabel->setText(QStringLiteral("Pista %1 de %2")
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
    // El borde discontinuo invita a elegir imagen; con portada sobra.
    const bool picture = !m_coverLoading && m_coverHasCover && !m_coverImage.isNull();
    m_coverPreview->setStyleSheet(picture ? QString()
                                          : QStringLiteral("border: 1px dashed #808080; border-radius: 12px;"));
    if (m_coverLoading) {
        m_coverPreview->setPixmap(QPixmap());
        m_coverPreview->setText(QStringLiteral("Cargando…"));
        m_coverClear->setEnabled(false);
        return;
    }
    if (!m_coverHasCover) {
        m_coverPreview->setText(QString());
        const QColor color = QApplication::palette().color(QPalette::Disabled, QPalette::WindowText);
        m_coverPreview->setPixmap(UiIcons::icon(UiIcons::Glyph::PhotoAdd, color).pixmap(44, 44));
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
    QPixmap rounded(pm.size());
    rounded.fill(Qt::transparent);
    {
        QPainter painter(&rounded);
        painter.setRenderHint(QPainter::Antialiasing);
        QPainterPath clip;
        clip.addRoundedRect(QRectF(rounded.rect()), 12, 12);
        painter.setClipPath(clip);
        painter.drawPixmap(0, 0, pm);
    }
    m_coverPreview->setPixmap(rounded);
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
