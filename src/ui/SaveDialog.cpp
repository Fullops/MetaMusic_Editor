#include "ui/SaveDialog.h"

#include <QComboBox>
#include <QDialogButtonBox>
#include <QDir>
#include <QFileDialog>
#include <QFormLayout>
#include <QGroupBox>
#include <QHBoxLayout>
#include <QLabel>
#include <QLineEdit>
#include <QMessageBox>
#include <QPlainTextEdit>
#include <QPushButton>
#include <QRadioButton>
#include <QScrollArea>
#include <QVBoxLayout>

#include "ui/ListTools.h"
#include "ui/UiTheme.h"

SaveDialog::SaveDialog(const ExportNaming &initial, const QList<ExportPreviewEntry> &tracks,
                       const QString &lastFileDir, QWidget *parent)
    : QDialog(parent), m_tracks(tracks), m_result(initial)
{
    const bool conversion = !initial.outputSuffix.trimmed().isEmpty();
    if (conversion)
        setWindowTitle(QStringLiteral("Destino de la conversión (%1)").arg(initial.outputSuffix.toUpper()));
    else
        setWindowTitle(QStringLiteral("Guardar como nuevos archivos"));
    setMinimumWidth(700);

    // El contenido se desplaza si no cabe (pantallas con escala alta); los
    // botones quedan siempre a la vista.
    auto *outer = new QVBoxLayout(this);
    auto *scroll = new QScrollArea;
    scroll->setObjectName(QStringLiteral("saveScroll"));
    scroll->setWidgetResizable(true);
    scroll->setFrameShape(QFrame::NoFrame);
    auto *content = new QWidget;
    auto *layout = new QVBoxLayout(content);
    layout->setContentsMargins(0, 0, 0, 0);

    auto *info = new QLabel(conversion
                                ? QStringLiteral("Se crearán %1 archivo(s) nuevo(s) en formato %2. Los originales no se modifican.")
                                      .arg(m_tracks.size()).arg(initial.outputSuffix.toUpper())
                                : QStringLiteral("Se crearán %1 archivo(s) nuevo(s). Los originales no se modifican.")
                                      .arg(m_tracks.size()));
    info->setWordWrap(true);
    layout->addWidget(info);

    // ------------------------------------------------------------------
    // Destino
    // ------------------------------------------------------------------
    auto *destGroup = new QGroupBox(QStringLiteral("Destino"));
    auto *destLayout = new QVBoxLayout(destGroup);

    auto *folderRow = new QHBoxLayout;
    m_folderRadio = new QRadioButton(QStringLiteral("En esta carpeta:"));
    m_folderEdit = new QLineEdit(initial.outputFolder);
    m_folderEdit->setPlaceholderText(QStringLiteral("Elige la carpeta donde guardar los archivos nuevos"));
    m_browseBtn = new QPushButton(QStringLiteral("Examinar…"));
    folderRow->addWidget(m_folderRadio);
    folderRow->addWidget(m_folderEdit, 1);
    folderRow->addWidget(m_browseBtn);
    destLayout->addLayout(folderRow);

    m_lastDirLabel = new QLabel;
    m_lastDirLabel->setWordWrap(true);
    m_lastDirLabel->setTextInteractionFlags(Qt::TextSelectableByMouse);
    m_lastDirLabel->setStyleSheet(QStringLiteral("color: #6b7280;"));
    if (!lastFileDir.trimmed().isEmpty()) {
        m_lastDirLabel->setText(QStringLiteral("Último archivo guardado en: %1")
                                    .arg(QDir::toNativeSeparators(lastFileDir.trimmed())));
        m_lastDirLabel->setToolTip(QDir::toNativeSeparators(lastFileDir.trimmed()));
    } else {
        m_lastDirLabel->hide();
    }
    destLayout->addWidget(m_lastDirLabel);

    m_nextRadio = new QRadioButton(QStringLiteral("Junto al archivo original (en la misma carpeta que cada archivo de origen)"));
    destLayout->addWidget(m_nextRadio);
    layout->addWidget(destGroup);

    // ------------------------------------------------------------------
    // Estructura de carpetas
    // ------------------------------------------------------------------
    auto *folderGroup = new QGroupBox(QStringLiteral("Estructura de carpetas"));
    auto *folderLayout = new QFormLayout(folderGroup);
    m_folderCombo = new QComboBox;
    m_folderCombo->addItem(QStringLiteral("Sin subcarpetas"));
    m_folderCombo->addItem(QStringLiteral("Artista / Álbum    (p. ej. 米津玄師/STRAY SHEEP)"));
    m_folderCombo->addItem(QStringLiteral("Artista / Álbum / Disco    (solo si hay varios discos)"));
    m_folderCombo->addItem(QStringLiteral("Como en el origen    (replica las subcarpetas de la carpeta cargada)"));
    m_folderCombo->addItem(QStringLiteral("Personalizada…"));
    m_folderCombo->setCurrentIndex(qBound(0, initial.folderMode, 4));
    folderLayout->addRow(QStringLiteral("Crear carpetas:"), m_folderCombo);

    m_folderTemplateEdit = new QLineEdit(initial.folderTemplate);
    m_folderTemplateEdit->setPlaceholderText(QStringLiteral("{artist}/{album}"));
    m_folderTemplateEdit->setToolTip(QStringLiteral("Separa los niveles con «/». Ejemplo: {artist}/{year} - {album}"));
    folderLayout->addRow(QStringLiteral("Plantilla:"), m_folderTemplateEdit);

    auto *folderHint = new QLabel(QStringLiteral(
        "Los campos vacíos no crean carpeta (si no hay artista, solo se usa el álbum); si no hay ningún dato, el archivo va en la carpeta de destino."));
    folderHint->setWordWrap(true);
    folderHint->setMinimumHeight(38);
    folderHint->setStyleSheet(QStringLiteral("color: #6b7280;"));
    folderLayout->addRow(folderHint);
    layout->addWidget(folderGroup);

    // ------------------------------------------------------------------
    // Nombre del archivo
    // ------------------------------------------------------------------
    auto *nameGroup = new QGroupBox(QStringLiteral("Nombre del archivo"));
    auto *nameLayout = new QFormLayout(nameGroup);
    m_nameCombo = new QComboBox;
    m_nameCombo->addItem(QStringLiteral("Nombre original del archivo    (yoru ni kakeru.mp3)"));
    m_nameCombo->addItem(QStringLiteral("Nombre original + sufijo    (yoru ni kakeru [romaji].mp3)"));
    m_nameCombo->addItem(QStringLiteral("#. Título (metadatos)    (01. Yoru ni Kakeru.mp3)"));
    m_nameCombo->addItem(QStringLiteral("Título (metadatos)    (Yoru ni Kakeru.mp3)"));
    m_nameCombo->addItem(QStringLiteral("Artista - Título    (Kenshi Yonezu - Lemon.mp3)"));
    m_nameCombo->addItem(QStringLiteral("#. Nombre original    (01. yoru ni kakeru.mp3)"));
    m_nameCombo->addItem(QStringLiteral("Personalizado…"));
    m_nameCombo->setCurrentIndex(qBound(0, initial.nameMode, 6));
    nameLayout->addRow(QStringLiteral("Nombrar como:"), m_nameCombo);

    m_suffixEdit = new QLineEdit(initial.suffix);
    m_suffixEdit->setPlaceholderText(QStringLiteral(" [romaji]"));
    m_suffixEdit->setToolTip(QStringLiteral("Texto que se añade al nombre original antes de la extensión."));
    nameLayout->addRow(QStringLiteral("Sufijo:"), m_suffixEdit);

    m_nameTemplateEdit = new QLineEdit(initial.nameTemplate);
    m_nameTemplateEdit->setPlaceholderText(QStringLiteral("{track:02}. {title}"));
    nameLayout->addRow(QStringLiteral("Plantilla:"), m_nameTemplateEdit);

    auto *nameHint = new QLabel(QStringLiteral(
        "Marcadores: {title} {artist} {album} {albumartist} {year} {genre} {track} {disc} {orig} {suffix}. "
        "Relleno con ceros: {track:02}, {disc:02}. Ejemplo: {track:02}. {artist} - {title}. "
        "Los caracteres no válidos para el sistema de archivos se sustituyen por «_»."));
    nameHint->setWordWrap(true);
    nameHint->setMinimumHeight(60);
    nameHint->setStyleSheet(QStringLiteral("color: #6b7280;"));
    nameLayout->addRow(nameHint);
    layout->addWidget(nameGroup);

    // ------------------------------------------------------------------
    // Colisiones
    // ------------------------------------------------------------------
    auto *collisionGroup = new QGroupBox(QStringLiteral("Si el archivo de destino ya existe"));
    auto *colLayout = new QFormLayout(collisionGroup);
    m_collision = new QComboBox;
    m_collision->addItem(QStringLiteral("Añadir un número: nombre (2), nombre (3)…"));
    m_collision->addItem(QStringLiteral("Omitir ese archivo"));
    m_collision->addItem(QStringLiteral("Sobrescribir el archivo de destino"));
    m_collision->setCurrentIndex(qBound(0, initial.collision, 2));
    colLayout->addRow(QStringLiteral("Acción:"), m_collision);
    auto *note = new QLabel(QStringLiteral("El archivo original nunca se sobrescribe, elijas lo que elijas."));
    note->setStyleSheet(QStringLiteral("color: #6b7280;"));
    note->setWordWrap(true);
    colLayout->addRow(note);
    layout->addWidget(collisionGroup);

    // ------------------------------------------------------------------
    // Vista previa
    // ------------------------------------------------------------------
    auto *previewGroup = new QGroupBox(QStringLiteral("Vista previa (rutas resultantes)"));
    auto *previewLayout = new QVBoxLayout(previewGroup);
    m_preview = new QPlainTextEdit;
    m_preview->setReadOnly(true);
    m_preview->setFixedHeight(92);
    m_preview->setLineWrapMode(QPlainTextEdit::WidgetWidth);
    previewLayout->addWidget(m_preview);
    layout->addWidget(previewGroup);

    auto *buttons = new QDialogButtonBox(QDialogButtonBox::Ok | QDialogButtonBox::Cancel);
    buttons->button(QDialogButtonBox::Ok)->setText(QStringLiteral("Continuar"));
    buttons->button(QDialogButtonBox::Cancel)->setText(QStringLiteral("Cancelar"));
    UiTheme::markPrimary(buttons->button(QDialogButtonBox::Ok));
    scroll->setWidget(content);
    outer->addWidget(scroll, 1);
    outer->addWidget(buttons);

    if (initial.mode == Export::OutputFolder)
        m_folderRadio->setChecked(true);
    else
        m_nextRadio->setChecked(true);

    connect(m_browseBtn, &QPushButton::clicked, this, &SaveDialog::browse);
    connect(m_folderRadio, &QRadioButton::toggled, this, &SaveDialog::updateState);
    connect(m_nextRadio, &QRadioButton::toggled, this, &SaveDialog::updateState);
    connect(m_folderCombo, QOverload<int>::of(&QComboBox::currentIndexChanged), this, &SaveDialog::updateState);
    connect(m_nameCombo, QOverload<int>::of(&QComboBox::currentIndexChanged), this, &SaveDialog::updateState);
    connect(m_collision, QOverload<int>::of(&QComboBox::currentIndexChanged), this, &SaveDialog::updateState);
    connect(m_folderEdit, &QLineEdit::textChanged, this, &SaveDialog::refreshPreview);
    connect(m_folderTemplateEdit, &QLineEdit::textChanged, this, &SaveDialog::refreshPreview);
    connect(m_suffixEdit, &QLineEdit::textChanged, this, &SaveDialog::refreshPreview);
    connect(m_nameTemplateEdit, &QLineEdit::textChanged, this, &SaveDialog::refreshPreview);
    connect(buttons, &QDialogButtonBox::accepted, this, &SaveDialog::accept);
    connect(buttons, &QDialogButtonBox::rejected, this, &SaveDialog::reject);

    updateState();

    const QSize wanted = content->sizeHint();
    const QMargins margins = outer->contentsMargins();
    ListTools::fitToScreen(this, qMax(700, wanted.width() + margins.left() + margins.right() + 24),
                           wanted.height() + buttons->sizeHint().height() + margins.top()
                               + margins.bottom() + outer->spacing() + 4);
}

ExportNaming SaveDialog::currentNaming() const
{
    ExportNaming n = m_result;
    n.mode = m_folderRadio->isChecked() ? Export::OutputFolder : Export::NextToOriginal;
    n.outputFolder = m_folderEdit->text().trimmed();
    n.folderMode = m_folderCombo->currentIndex();
    n.folderTemplate = m_folderTemplateEdit->text();
    n.nameMode = m_nameCombo->currentIndex();
    n.suffix = m_suffixEdit->text();
    n.nameTemplate = m_nameTemplateEdit->text();
    n.collision = m_collision->currentIndex();
    return n;
}

void SaveDialog::updateState()
{
    const bool folderMode = m_folderRadio->isChecked();
    m_folderEdit->setEnabled(folderMode);
    m_browseBtn->setEnabled(folderMode);
    m_folderTemplateEdit->setEnabled(m_folderCombo->currentIndex() == Export::CustomFolders);
    m_suffixEdit->setEnabled(m_nameCombo->currentIndex() == Export::OriginalNameWithSuffix);
    m_nameTemplateEdit->setEnabled(m_nameCombo->currentIndex() == Export::CustomName);
    refreshPreview();
}

void SaveDialog::refreshPreview()
{
    const ExportNaming n = currentNaming();
    QStringList lines;
    const int maxShown = 3;
    for (int i = 0; i < m_tracks.size() && i < maxShown; ++i) {
        const ExportPreviewEntry &e = m_tracks.at(i);
        lines << QDir::toNativeSeparators(Export::destinationFor(e.sourcePath, e.rootDir, e.fields, n));
    }
    if (m_tracks.size() > maxShown)
        lines << QStringLiteral("… y %1 archivo(s) más").arg(m_tracks.size() - maxShown);
    if (lines.isEmpty())
        lines << QStringLiteral("(sin pistas)");
    m_preview->setPlainText(lines.join(QLatin1Char('\n')));
}

void SaveDialog::browse()
{
    const QString start = m_folderEdit->text().trimmed();
    const QString dir = QFileDialog::getExistingDirectory(this, QStringLiteral("Elegir carpeta de destino"), start);
    if (!dir.isEmpty())
        m_folderEdit->setText(dir);
}

ExportNaming SaveDialog::naming() const
{
    return m_result;
}

void SaveDialog::accept()
{
    const ExportNaming n = currentNaming();
    if (n.mode == Export::OutputFolder && n.outputFolder.isEmpty()) {
        QMessageBox::warning(this, windowTitle(), QStringLiteral("Elige una carpeta de destino."));
        m_folderEdit->setFocus();
        return;
    }
    if (n.nameMode == Export::OriginalNameWithSuffix && n.suffix.trimmed().isEmpty()) {
        QMessageBox::warning(this, windowTitle(),
                             QStringLiteral("El sufijo no puede estar vacío: el archivo nuevo necesita un nombre distinto al original."));
        m_suffixEdit->setFocus();
        return;
    }
    if (n.nameMode == Export::CustomName && n.nameTemplate.trimmed().isEmpty()) {
        QMessageBox::warning(this, windowTitle(),
                             QStringLiteral("La plantilla de nombre no puede estar vacía. Ejemplo: {track:02}. {title}"));
        m_nameTemplateEdit->setFocus();
        return;
    }
    if (n.folderMode == Export::CustomFolders && n.folderTemplate.trimmed().isEmpty()) {
        QMessageBox::warning(this, windowTitle(),
                             QStringLiteral("La plantilla de carpetas no puede estar vacía (o elige «Sin subcarpetas»)."));
        m_folderTemplateEdit->setFocus();
        return;
    }
    m_result = n;
    QDialog::accept();
}
