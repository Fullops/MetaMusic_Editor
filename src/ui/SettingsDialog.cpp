#include "ui/SettingsDialog.h"

#include <QCheckBox>
#include <QComboBox>
#include <QDialogButtonBox>
#include <QDir>
#include <QFileDialog>
#include <QFileInfo>
#include <QFormLayout>
#include <QGroupBox>
#include <QHash>
#include <QHBoxLayout>
#include <QHeaderView>
#include <QLabel>
#include <QLineEdit>
#include <QListWidget>
#include <QMessageBox>
#include <QPushButton>
#include <QShortcut>
#include <QSignalBlocker>
#include <QStandardPaths>
#include <QTableWidget>
#include <QTabBar>
#include <QTabWidget>
#include <QVBoxLayout>

#include <algorithm>
#include <functional>

#include "app/AppPaths.h"
#include "app/ConfigTransfer.h"
#include "core/Duplicates.h"
#include "core/Converter.h"
#include "translit/EngineList.h"
#include "translit/GoogleRomanizer.h"
#include "translit/RomanizationChain.h"
#include "ui/LetterIndex.h"
#include "ui/ListTools.h"
#include "ui/UiTheme.h"

SettingsDialog::SettingsDialog(const Settings &current, QWidget *parent)
    : QDialog(parent), m_settings(current)
{
    m_fontScale = UiTheme::clampFontScale(current.fontScale);
    m_iconScale = UiTheme::clampIconScale(current.iconScale);

    setWindowTitle(QStringLiteral("Ajustes"));
    ListTools::fitToScreen(this, 860, 680);

    auto *layout = new QVBoxLayout(this);
    // Menu lateral con una pagina por apartado.
    auto *body = new QHBoxLayout;
    body->setSpacing(12);
    auto *menu = new QListWidget;
    menu->setObjectName(QStringLiteral("settingsMenu"));
    menu->setAccessibleName(QStringLiteral("Apartados de ajustes"));
    auto *tabs = new QTabWidget;
    tabs->setDocumentMode(true);
    tabs->tabBar()->hide();
    body->addWidget(menu);
    body->addWidget(tabs, 1);
    layout->addLayout(body, 1);

    tabs->addTab(buildGeneralTab(), QStringLiteral("General"));
    tabs->addTab(buildAppearanceTab(), QStringLiteral("Apariencia"));
    tabs->addTab(buildConversionTab(), QStringLiteral("Conversión"));

    // ------------------------------------------------------------------
    // Tab: Romanizacion y campos
    // ------------------------------------------------------------------
    auto *romanTab = new QWidget;
    auto *romanLayout = new QVBoxLayout(romanTab);

    auto *romanGroup = new QGroupBox(QStringLiteral("Romanización (kanji/kana → romaji)"));
    auto *romanForm = new QFormLayout(romanGroup);
    m_style = new QComboBox;
    m_style->setObjectName(QStringLiteral("romanStyleCombo"));
    m_style->addItem(QStringLiteral("Hepburn ASCII (Tokyo, Yoru ni Kakeru)"));
    m_style->addItem(QStringLiteral("Hepburn con macrones (Tōkyō, Yōru)"));
    m_style->addItem(QStringLiteral("Kunrei-shiki (Tôkyô, Yoru ni Kakeru)"));
    m_style->setCurrentIndex(qBound(0, static_cast<int>(current.style), 2));
    m_cap = new QComboBox;
    m_cap->setObjectName(QStringLiteral("capitalizationCombo"));
    m_cap->addItem(QStringLiteral("Solo la primera letra del campo"));
    m_cap->addItem(QStringLiteral("Cada palabra (partículas en minúscula: Yoru ni Kakeru)"));
    m_cap->addItem(QStringLiteral("Sin cambios (minúsculas)"));
    m_cap->setCurrentIndex(qBound(0, static_cast<int>(current.capitalization), 2));
    romanForm->addRow(QStringLiteral("Estilo:"), m_style);
    romanForm->addRow(QStringLiteral("Mayúsculas:"), m_cap);
    auto *hint = new QLabel(QStringLiteral(
        "La conversión se aplica a los campos marcados abajo que contengan kana o kanji. "
        "El texto que no es japonés se conserva. Antes de escribir nada se muestra el resultado "
        "para revisarlo (salvo que marques «Omitir revisión»)."));
    hint->setWordWrap(true);
    hint->setProperty("muted", true);
    romanForm->addRow(hint);
    romanLayout->addWidget(romanGroup);

    auto *fieldsGroup = new QGroupBox(QStringLiteral("Campos que se convierten"));
    auto *fieldsLayout = new QVBoxLayout(fieldsGroup);
    const Field ids[6] = { Field::Title, Field::Artist, Field::Album,
                           Field::AlbumArtist, Field::Composer, Field::Comment };
    for (int i = 0; i < 6; ++i) {
        m_fieldIds[i] = ids[i];
        m_fieldChecks[i] = new QCheckBox(Fields::label(ids[i]));
        m_fieldChecks[i]->setObjectName(QStringLiteral("convertField_") + Fields::key(ids[i]));
        m_fieldChecks[i]->setChecked(current.convertField(ids[i]));
        fieldsLayout->addWidget(m_fieldChecks[i]);
    }
    auto *fieldsHint = new QLabel(QStringLiteral(
        "La letra y los campos numéricos no se convierten nunca automáticamente; "
        "siempre se pueden editar a mano. Los botones «あ→A» de cada campo funcionan "
        "aunque el campo esté desmarcado aquí."));
    fieldsHint->setWordWrap(true);
    fieldsHint->setProperty("muted", true);
    fieldsLayout->addWidget(fieldsHint);
    romanLayout->addWidget(fieldsGroup);
    romanLayout->addStretch(1);
    tabs->addTab(romanTab, QStringLiteral("Romanización"));
    tabs->addTab(buildEngineTab(), QStringLiteral("Motor"));

    // ------------------------------------------------------------------
    // Tab: Diccionario
    // ------------------------------------------------------------------
    auto *dictTab = new QWidget;
    auto *dictLayout = new QVBoxLayout(dictTab);
    auto *dictGroup = new QGroupBox(QStringLiteral("Diccionario de MeCab (ipadic)"));
    auto *dictForm = new QFormLayout(dictGroup);
    auto *dictRow = new QHBoxLayout;
    m_dictEdit = new QLineEdit(current.dictDir);
    m_dictEdit->setObjectName(QStringLiteral("dictDirEdit"));
    m_dictEdit->setPlaceholderText(QStringLiteral("Automático (carpeta data/ipadic junto a la aplicación)"));
    auto *browseBtn = new QPushButton(QStringLiteral("Examinar…"));
    auto *autoBtn = new QPushButton(QStringLiteral("Automático"));
    dictRow->addWidget(m_dictEdit, 1);
    dictRow->addWidget(browseBtn);
    dictRow->addWidget(autoBtn);
    dictForm->addRow(QStringLiteral("Carpeta:"), dictRow);
    m_dictStatus = new QLabel;
    m_dictStatus->setWordWrap(true);
    dictForm->addRow(m_dictStatus);
    auto *dictHint = new QLabel(QStringLiteral(
        "La carpeta debe contener sys.dic, unk.dic y dicrc (diccionario compilado para MeCab, codificación UTF-8). "
        "Los ajustes se guardan en:\n%1").arg(AppPaths::settingsFile()));
    dictHint->setWordWrap(true);
    dictHint->setProperty("muted", true);
    dictForm->addRow(dictHint);
    dictLayout->addWidget(dictGroup);
    dictLayout->addStretch(1);
    tabs->addTab(dictTab, QStringLiteral("Diccionario"));

    // ------------------------------------------------------------------
    // Tab: MusicBrainz
    // ------------------------------------------------------------------
    auto *mbTab = new QWidget;
    auto *mbLayout = new QVBoxLayout(mbTab);
    auto *mbGroup = new QGroupBox(QStringLiteral("MusicBrainz (consulta pública)"));
    auto *mbForm = new QFormLayout(mbGroup);
    auto *mbInfo = new QLabel(QStringLiteral(
        "Buscar en MusicBrainz no requiere cuenta ni contraseña: la base de datos es pública. "
        "La aplicación se identifica con un User-Agent y respeta el límite de 1 petición por segundo. "
        "Solo se envía la consulta (los títulos/artistas de las pistas); no se sube nada tuyo."));
    mbInfo->setWordWrap(true);
    mbInfo->setProperty("muted", true);
    mbForm->addRow(mbInfo);

    m_mbContact = new QLineEdit(current.mbContact);
    m_mbContact->setObjectName(QStringLiteral("mbContactEdit"));
    m_mbContact->setPlaceholderText(QStringLiteral("https://github.com/Fullops/MetaMusic_Editor"));
    m_mbContact->setToolTip(QStringLiteral("Dato de contacto que MusicBrainz pide incluir en el User-Agent (una URL o un correo). No es un usuario ni una contraseña."));
    mbForm->addRow(QStringLiteral("Contacto (User-Agent):"), m_mbContact);

    m_mbAutoApply = new QCheckBox(QStringLiteral("Aplicar automáticamente si hay una única coincidencia fiable"));
    m_mbAutoApply->setObjectName(QStringLiteral("mbAutoApplyCheck"));
    m_mbAutoApply->setChecked(current.mbAutoApply);
    m_mbAutoApply->setToolTip(QStringLiteral("Si se desmarca, el botón MusicBrainz siempre abre el diálogo para que elijas la coincidencia."));
    mbForm->addRow(m_mbAutoApply);

    m_mbDownloadCover = new QCheckBox(QStringLiteral("Descargar la portada del Cover Art Archive al aplicar"));
    m_mbDownloadCover->setObjectName(QStringLiteral("mbDownloadCoverCheck"));
    m_mbDownloadCover->setChecked(current.mbDownloadCover);
    mbForm->addRow(m_mbDownloadCover);

    m_mbWriteIds = new QCheckBox(QStringLiteral("Escribir los IDs de MusicBrainz en los archivos nuevos"));
    m_mbWriteIds->setObjectName(QStringLiteral("mbWriteIdsCheck"));
    m_mbWriteIds->setChecked(current.mbWriteIds);
    m_mbWriteIds->setToolTip(QStringLiteral("IDs compatibles con MusicBrainz Picard: permiten volver a consultar la misma edición y completar datos más adelante."));
    mbForm->addRow(m_mbWriteIds);

    mbLayout->addWidget(mbGroup);
    mbLayout->addStretch(1);
    tabs->addTab(mbTab, QStringLiteral("MusicBrainz"));

    // ------------------------------------------------------------------
    // Tab: Correcciones
    // ------------------------------------------------------------------
    auto *corrTab = new QWidget;
    auto *corrLayout = new QVBoxLayout(corrTab);
    auto *corrHint = new QLabel(QStringLiteral(
        "Correcciones manuales para palabras que el diccionario lee mal (sobre todo nombres de artistas). "
        "La columna izquierda es el texto tal cual aparece en la etiqueta (puede ser una palabra o una frase) "
        "y la derecha el romaji que debe ponerse en su lugar. Tienen prioridad con cualquier motor: se ponen tal como las escribas y ese texto no se consulta a Google."));
    corrHint->setWordWrap(true);
    corrHint->setProperty("muted", true);
    corrLayout->addWidget(corrHint);

    m_table = new QTableWidget(0, 2);
    m_table->setObjectName(QStringLiteral("correctionsTable"));
    m_table->setHorizontalHeaderLabels({ QStringLiteral("Japonés (texto original)"),
                                         QStringLiteral("Romaji") });
    m_table->horizontalHeader()->setSectionResizeMode(QHeaderView::Stretch);
    m_table->verticalHeader()->setVisible(false);
    m_table->setSelectionBehavior(QAbstractItemView::SelectRows);
    m_table->verticalHeader()->setDefaultSectionSize(
        qMax(m_table->verticalHeader()->defaultSectionSize(), ListTools::editorHeight()));
    corrLayout->addLayout(buildSearchRow(QStringLiteral("corrections"),
                                         QStringLiteral("Buscar en japonés o romaji… (Ctrl+F)"),
                                         &m_corrSearch, &m_corrOrder));
    connect(m_corrSearch, &QLineEdit::textChanged, this, &SettingsDialog::filterCorrections);
    connect(m_corrOrder, &QComboBox::currentIndexChanged, this, &SettingsDialog::sortCorrections);
    setCorrections(Settings::loadCorrections());
    m_corrIndex = new LetterIndex(
        [this]() {
            QHash<QChar, int> rows; // por el romaji, que es lo que ordena
            for (int r = 0; r < m_table->rowCount(); ++r) {
                const QChar letter = LetterIndex::letterOf(m_table->item(r, 1)->text());
                if (!m_table->isRowHidden(r) && !letter.isNull() && !rows.contains(letter))
                    rows.insert(letter, r);
            }
            return rows;
        },
        [this](int row) {
            m_table->selectRow(row);
            m_table->scrollToItem(m_table->item(row, 1), QAbstractItemView::PositionAtTop);
        });
    m_corrIndex->setObjectName(QStringLiteral("correctionsIndex"));
    m_corrIndex->setDescending(m_corrOrder->currentIndex() == 1);
    connect(m_table, &QTableWidget::itemChanged, m_corrIndex, qOverload<>(&QWidget::update));
    connect(m_table, &QTableWidget::itemChanged, this, &SettingsDialog::markDuplicateCorrections);
    // Solo avisa lo que se escribe a mano, al terminar el texto original.
    connect(m_table->itemDelegate(), &QAbstractItemDelegate::commitData, this, [this]() {
        if (m_table->currentColumn() == 0)
            warnIfDuplicateCorrection(m_table->currentRow());
    }, Qt::QueuedConnection);
    markDuplicateCorrections();
    auto *corrRow = new QHBoxLayout;
    corrRow->addWidget(m_table, 1);
    corrRow->addWidget(m_corrIndex);
    corrLayout->addLayout(corrRow, 1);

    auto *corrButtons = new QHBoxLayout;
    auto *addBtn = new QPushButton(QStringLiteral("Añadir"));
    addBtn->setObjectName(QStringLiteral("addCorrectionButton"));
    UiTheme::markPrimary(addBtn);
    auto *removeBtn = new QPushButton(QStringLiteral("Quitar seleccionadas"));
    corrButtons->addWidget(addBtn);
    corrButtons->addWidget(removeBtn);
    corrButtons->addStretch(1);
    corrLayout->addLayout(corrButtons);
    tabs->addTab(corrTab, QStringLiteral("Correcciones"));

    tabs->addTab(buildNamesTab(), QStringLiteral("Nombres"));

    tabs->addTab(buildBackupTab(), QStringLiteral("Copias"));

    for (int i = 0; i < tabs->count(); ++i)
        menu->addItem(tabs->tabText(i));
    menu->setFixedWidth(menu->sizeHintForColumn(0) + 40);
    menu->setCurrentRow(tabs->currentIndex());
    connect(menu, &QListWidget::currentRowChanged, tabs, &QTabWidget::setCurrentIndex);
    connect(tabs, &QTabWidget::currentChanged, menu, qOverload<int>(&QListWidget::setCurrentRow));

    auto *buttons = new QDialogButtonBox(QDialogButtonBox::Ok | QDialogButtonBox::Cancel);
    buttons->button(QDialogButtonBox::Ok)->setText(QStringLiteral("Guardar"));
    buttons->button(QDialogButtonBox::Cancel)->setText(QStringLiteral("Cancelar"));
    UiTheme::markPrimary(buttons->button(QDialogButtonBox::Ok));
    layout->addWidget(buttons);

    connect(browseBtn, &QPushButton::clicked, this, &SettingsDialog::browseDictionary);
    connect(autoBtn, &QPushButton::clicked, this, &SettingsDialog::resetDictionary);
    connect(m_dictEdit, &QLineEdit::textChanged, this, &SettingsDialog::updateDictionaryStatus);
    connect(addBtn, &QPushButton::clicked, this, &SettingsDialog::addCorrection);
    connect(removeBtn, &QPushButton::clicked, this, &SettingsDialog::removeCorrections);
    connect(buttons, &QDialogButtonBox::accepted, this, &SettingsDialog::accept);
    connect(buttons, &QDialogButtonBox::rejected, this, &SettingsDialog::reject);

    // Ctrl+F busca en la lista de la pestana que se esta viendo.
    auto *find = new QShortcut(QKeySequence::Find, this);
    connect(find, &QShortcut::activated, this, [this]() {
        for (QLineEdit *search : { m_corrSearch, m_namesSearch }) {
            if (search->isVisible())
                ListTools::focusSearch(search);
        }
    });

    updateDictionaryStatus();
}

QWidget *SettingsDialog::buildGeneralTab()
{
    auto *tab = new QWidget;
    auto *layout = new QVBoxLayout(tab);
    auto *group = new QGroupBox(QStringLiteral("Lista de pistas"));
    auto *gl = new QVBoxLayout(group);

    m_confirmRemove = new QCheckBox(QStringLiteral("Preguntar antes de quitar pistas de la lista (Supr)"));
    m_confirmRemove->setObjectName(QStringLiteral("confirmRemoveCheck"));
    m_confirmRemove->setChecked(m_settings.confirmRemoveFromList);
    m_confirmRemove->setToolTip(QStringLiteral("Si lo desmarcas, «Supr» y «Quitar de la lista» quitarán las pistas sin preguntar."));
    gl->addWidget(m_confirmRemove);

    auto *hint = new QLabel(QStringLiteral(
        "Al quitar una pista solo se saca de la lista de la sesión: los archivos del disco no se borran ni se modifican. "
        "Si desmarcas esta casilla (o eliges «No volver a preguntar» en el aviso), podrás reactivar la pregunta aquí."));
    hint->setWordWrap(true);
    hint->setProperty("muted", true);
    gl->addWidget(hint);
    layout->addWidget(group);

    auto *projectGroup = new QGroupBox(QStringLiteral("Proyectos y recuperación"));
    auto *pl = new QVBoxLayout(projectGroup);
    m_autoSave = new QCheckBox(QStringLiteral("Guardar copia de recuperación automática cada 30 s si hay cambios"));
    m_autoSave->setObjectName(QStringLiteral("autoSaveRecoveryCheck"));
    m_autoSave->setChecked(m_settings.autoSaveRecovery);
    m_autoSave->setToolTip(QStringLiteral("Si el programa se cierra inesperadamente, al volver a abrirlo se ofrecerá restaurar la sesión. "
                                          "La copia se guarda en la carpeta de configuración."));
    pl->addWidget(m_autoSave);
    auto *projectHint = new QLabel(QStringLiteral(
        "Los proyectos (.mmproj) guardan las pistas cargadas, los cambios en memoria y su estado para continuar después "
        "(Archivo → Guardar proyecto / Abrir proyecto). Los archivos originales nunca se modifican."));
    projectHint->setWordWrap(true);
    projectHint->setProperty("muted", true);
    pl->addWidget(projectHint);
    layout->addWidget(projectGroup);

    layout->addStretch(1);
    return tab;
}

QWidget *SettingsDialog::buildAppearanceTab()
{
    auto *tab = new QWidget;
    auto *layout = new QVBoxLayout(tab);

    // --- Fuente ---
    auto *fontGroup = new QGroupBox(QStringLiteral("Fuente"));
    auto *fontLayout = new QVBoxLayout(fontGroup);

    auto *familyInfo = new QLabel(QStringLiteral("Tipografía del sistema en uso: <b>%1</b>")
                                      .arg(UiTheme::systemFontFamily().toHtmlEscaped()));
    familyInfo->setObjectName(QStringLiteral("systemFontLabel"));
    familyInfo->setTextFormat(Qt::RichText);
    familyInfo->setWordWrap(true);
    fontLayout->addWidget(familyInfo);

    auto *familyHint = new QLabel(QStringLiteral(
        "Se usa siempre la tipografía por defecto del sistema operativo (nunca se impone una fuente fija); "
        "solo se añaden familias de respaldo para mostrar kanji y kana."));
    familyHint->setWordWrap(true);
    familyHint->setProperty("muted", true);
    fontLayout->addWidget(familyHint);

    auto *fontRow = new QHBoxLayout;
    fontRow->addWidget(new QLabel(QStringLiteral("Tamaño de la fuente:")));
    auto *fontDown = new QPushButton(QStringLiteral("A−"));
    fontDown->setObjectName(QStringLiteral("fontDecrease"));
    fontDown->setToolTip(QStringLiteral("Disminuir el tamaño de la fuente (Ctrl + -)"));
    m_fontValue = new QLabel;
    m_fontValue->setObjectName(QStringLiteral("fontScaleValue"));
    m_fontValue->setMinimumWidth(64);
    m_fontValue->setAlignment(Qt::AlignCenter);
    auto *fontUp = new QPushButton(QStringLiteral("A+"));
    fontUp->setObjectName(QStringLiteral("fontIncrease"));
    fontUp->setToolTip(QStringLiteral("Aumentar el tamaño de la fuente (Ctrl + +)"));
    auto *fontResetBtn = new QPushButton(QStringLiteral("Restablecer"));
    fontResetBtn->setObjectName(QStringLiteral("fontReset"));
    fontResetBtn->setToolTip(QStringLiteral("Volver al 100 % (Ctrl + 0)"));
    fontRow->addWidget(fontDown);
    fontRow->addWidget(m_fontValue);
    fontRow->addWidget(fontUp);
    fontRow->addSpacing(8);
    fontRow->addWidget(fontResetBtn);
    fontRow->addStretch(1);
    fontLayout->addLayout(fontRow);

    auto *fontShortcuts = new QLabel(QStringLiteral(
        "Atajos: Ctrl + + (aumentar), Ctrl + - (disminuir), Ctrl + 0 (restablecer). "
        "Tamaño: de 80 % a 180 % en pasos de 10 %."));
    fontShortcuts->setWordWrap(true);
    fontShortcuts->setProperty("muted", true);
    fontLayout->addWidget(fontShortcuts);
    layout->addWidget(fontGroup);

    // --- Iconos ---
    auto *iconGroup = new QGroupBox(QStringLiteral("Iconos"));
    auto *iconLayout = new QVBoxLayout(iconGroup);
    auto *iconHint = new QLabel(QStringLiteral(
        "Afecta a los botones de icono de la interfaz (あ→A, ↶, ?) y al tamaño de la vista previa de la portada."));
    iconHint->setWordWrap(true);
    iconHint->setProperty("muted", true);
    iconLayout->addWidget(iconHint);

    auto *iconRow = new QHBoxLayout;
    iconRow->addWidget(new QLabel(QStringLiteral("Tamaño de los iconos:")));
    auto *iconDown = new QPushButton(QStringLiteral("−"));
    iconDown->setObjectName(QStringLiteral("iconDecrease"));
    iconDown->setToolTip(QStringLiteral("Disminuir el tamaño de los iconos (Ctrl + Shift + -)"));
    m_iconValue = new QLabel;
    m_iconValue->setObjectName(QStringLiteral("iconScaleValue"));
    m_iconValue->setMinimumWidth(64);
    m_iconValue->setAlignment(Qt::AlignCenter);
    auto *iconUp = new QPushButton(QStringLiteral("+"));
    iconUp->setObjectName(QStringLiteral("iconIncrease"));
    iconUp->setToolTip(QStringLiteral("Aumentar el tamaño de los iconos (Ctrl + Shift + +)"));
    auto *iconResetBtn = new QPushButton(QStringLiteral("Restablecer"));
    iconResetBtn->setObjectName(QStringLiteral("iconReset"));
    iconResetBtn->setToolTip(QStringLiteral("Volver al 100 % (Ctrl + Shift + 0)"));
    iconRow->addWidget(iconDown);
    iconRow->addWidget(m_iconValue);
    iconRow->addWidget(iconUp);
    iconRow->addSpacing(8);
    iconRow->addWidget(iconResetBtn);
    iconRow->addStretch(1);
    iconLayout->addLayout(iconRow);

    auto *iconShortcuts = new QLabel(QStringLiteral(
        "Atajos: Ctrl + Shift + + (aumentar), Ctrl + Shift + - (disminuir), Ctrl + Shift + 0 (restablecer). "
        "Tamaño: de 80 % a 160 % en pasos de 10 %."));
    iconShortcuts->setWordWrap(true);
    iconShortcuts->setProperty("muted", true);
    iconLayout->addWidget(iconShortcuts);
    layout->addWidget(iconGroup);

    layout->addStretch(1);

    connect(fontDown, &QPushButton::clicked, this, [this]() { adjustFontScale(-UiTheme::kFontScaleStep); });
    connect(fontUp, &QPushButton::clicked, this, [this]() { adjustFontScale(UiTheme::kFontScaleStep); });
    connect(fontResetBtn, &QPushButton::clicked, this, [this]() { m_fontScale = 100; updateAppearanceLabels(); });
    connect(iconDown, &QPushButton::clicked, this, [this]() { adjustIconScale(-UiTheme::kIconScaleStep); });
    connect(iconUp, &QPushButton::clicked, this, [this]() { adjustIconScale(UiTheme::kIconScaleStep); });
    connect(iconResetBtn, &QPushButton::clicked, this, [this]() { m_iconScale = 100; updateAppearanceLabels(); });

    updateAppearanceLabels();
    return tab;
}

QWidget *SettingsDialog::buildConversionTab()
{
    auto *tab = new QWidget;
    auto *layout = new QVBoxLayout(tab);
    auto *group = new QGroupBox(QStringLiteral("FFmpeg (conversor de formato)"));
    auto *form = new QFormLayout(group);

    auto *row = new QHBoxLayout;
    m_ffmpegEdit = new QLineEdit(m_settings.ffmpegPath);
    m_ffmpegEdit->setObjectName(QStringLiteral("ffmpegPathEdit"));
    m_ffmpegEdit->setPlaceholderText(QStringLiteral("Automático (integrado o en el PATH)"));
    auto *browseBtn = new QPushButton(QStringLiteral("Examinar…"));
    browseBtn->setObjectName(QStringLiteral("ffmpegBrowseButton"));
    auto *autoBtn = new QPushButton(QStringLiteral("Automático"));
    autoBtn->setObjectName(QStringLiteral("ffmpegAutoButton"));
    row->addWidget(m_ffmpegEdit, 1);
    row->addWidget(browseBtn);
    row->addWidget(autoBtn);
    form->addRow(QStringLiteral("Ruta de FFmpeg:"), row);

    m_ffmpegStatus = new QLabel;
    m_ffmpegStatus->setObjectName(QStringLiteral("ffmpegStatusLabel"));
    m_ffmpegStatus->setWordWrap(true);
    m_ffmpegStatus->setTextInteractionFlags(Qt::TextSelectableByMouse);
    form->addRow(m_ffmpegStatus);

    auto *hint = new QLabel(QStringLiteral(
        "En modo automático se busca, por este orden: tools/ffmpeg junto a la aplicación (incluido en los paquetes), "
        "/usr/bin/ffmpeg del entorno Flatpak y ffmpeg en el PATH. Si indicas una ruta, se usa esa. "
        "El conversor de formato necesita FFmpeg para recodificar el audio; el resto de la aplicación funciona sin él."));
    hint->setWordWrap(true);
    hint->setProperty("muted", true);
    form->addRow(hint);
    layout->addWidget(group);
    layout->addStretch(1);

    connect(browseBtn, &QPushButton::clicked, this, &SettingsDialog::browseFfmpeg);
    connect(autoBtn, &QPushButton::clicked, this, &SettingsDialog::resetFfmpeg);
    connect(m_ffmpegEdit, &QLineEdit::editingFinished, this, &SettingsDialog::updateFfmpegStatus);

    updateFfmpegStatus();
    return tab;
}

QWidget *SettingsDialog::buildEngineTab()
{
    auto *tab = new QWidget;
    auto *layout = new QVBoxLayout(tab);
    const auto hint = [](const QString &text) {
        auto *label = new QLabel(text);
        label->setWordWrap(true);
        label->setProperty("muted", true);
        return label;
    };

    layout->addWidget(new QLabel(QStringLiteral("Motores activos, del que se usa primero al último:")));
    auto *listRow = new QHBoxLayout;
    m_engines = new QListWidget;
    m_engines->setObjectName(QStringLiteral("engineList"));
    m_engines->setDragDropMode(QAbstractItemView::InternalMove);
    listRow->addWidget(m_engines, 1);
    auto *moveColumn = new QVBoxLayout;
    m_engineUp = new QPushButton(QStringLiteral("Subir"));
    m_engineUp->setObjectName(QStringLiteral("engineUpButton"));
    m_engineDown = new QPushButton(QStringLiteral("Bajar"));
    m_engineDown->setObjectName(QStringLiteral("engineDownButton"));
    moveColumn->addWidget(m_engineUp);
    moveColumn->addWidget(m_engineDown);
    moveColumn->addStretch(1);
    listRow->addLayout(moveColumn);
    layout->addLayout(listRow);
    layout->addWidget(hint(QStringLiteral(
        "Cada motor convierte lo que puede y deja el resto al siguiente. Con los motores en línea, el texto japonés "
        "se envía a ese servicio. Tus correcciones mandan sobre todos. El estilo Kunrei-shiki solo existe en MeCab.")));

    m_webGroup = new QGroupBox(QStringLiteral("Google Translate (web)"));
    auto *webForm = new QFormLayout(m_webGroup);
    m_webUrl = new QLineEdit(m_settings.googleWebUrl);
    m_webUrl->setObjectName(QStringLiteral("googleWebUrlEdit"));
    m_webUrl->setPlaceholderText(QStringLiteral("Obligatoria, p. ej. https://translate.google.com"));
    m_userAgent = new QLineEdit(m_settings.googleUserAgent);
    m_userAgent->setObjectName(QStringLiteral("googleUserAgentEdit"));
    m_userAgent->setPlaceholderText(QStringLiteral("Obligatorio: el de tu navegador"));
    webForm->addRow(QStringLiteral("URL:"), m_webUrl);
    webForm->addRow(QStringLiteral("User-Agent:"), m_userAgent);
    webForm->addRow(hint(QStringLiteral(
        "Los dos campos son obligatorios. Para saber tu User-Agent, busca «my user agent» en tu navegador. "
        "Al convertir una lista se espera de 1 a 5 segundos al azar entre canciones. "
        "No es un servicio pensado para programas: Google puede rechazar las peticiones (HTTP 429) o cambiarlo "
        "sin avisar, y sus condiciones no permiten el uso automatizado.")));
    layout->addWidget(m_webGroup);

    m_cloudGroup = new QGroupBox(QStringLiteral("Google Cloud Translation"));
    auto *cloudForm = new QFormLayout(m_cloudGroup);
    m_cloudProject = new QLineEdit(m_settings.googleCloudProject);
    m_cloudProject->setObjectName(QStringLiteral("googleCloudProjectEdit"));
    m_cloudProject->setPlaceholderText(QStringLiteral("mi-proyecto-123456"));
    cloudForm->addRow(QStringLiteral("ID del proyecto:"), m_cloudProject);
    cloudForm->addRow(hint(QStringLiteral(
        "Necesita Google Cloud CLI instalado, haber ejecutado «gcloud auth login» y un proyecto con la "
        "Cloud Translation API activada y facturación. Google cobra por carácter enviado.")));
    layout->addWidget(m_cloudGroup);
    m_cloudGroup->setVisible(GoogleRomanizer::cloudAvailable());

    auto *testRow = new QHBoxLayout;
    m_engineTest = new QPushButton(QStringLiteral("Probar"));
    m_engineTest->setObjectName(QStringLiteral("engineTestButton"));
    m_engineStatus = new QLabel;
    m_engineStatus->setObjectName(QStringLiteral("engineStatusLabel"));
    m_engineStatus->setWordWrap(true);
    m_engineStatus->setTextInteractionFlags(Qt::TextSelectableByMouse);
    testRow->addWidget(m_engineTest, 0, Qt::AlignTop);
    testRow->addWidget(m_engineStatus, 1);
    layout->addLayout(testRow);
    layout->addStretch(1);

    connect(m_engines, &QListWidget::currentRowChanged, this, &SettingsDialog::updateEngineUi);
    connect(m_engines, &QListWidget::itemChanged, this, &SettingsDialog::updateEngineUi);
    connect(m_engines->model(), &QAbstractItemModel::rowsMoved, this, &SettingsDialog::updateEngineUi);
    connect(m_engineUp, &QPushButton::clicked, this, [this]() { moveEngine(-1); });
    connect(m_engineDown, &QPushButton::clicked, this, [this]() { moveEngine(1); });
    connect(m_engineTest, &QPushButton::clicked, this, &SettingsDialog::testEngine);
    setEngines(m_settings.engines);
    return tab;
}

void SettingsDialog::setEngines(const QList<EngineSetting> &engines)
{
    {
        const QSignalBlocker blocker(m_engines);
        m_engines->clear();
        for (const EngineSetting &e : engines) {
            // Fuera de Windows no se ofrece Google Cloud.
            if (e.engine == RomanizationEngine::GoogleCloud && !GoogleRomanizer::cloudAvailable())
                continue;
            auto *item = new QListWidgetItem(RomanizationChain::engineName(e.engine), m_engines);
            item->setData(Qt::UserRole, static_cast<int>(e.engine));
            item->setFlags(item->flags() | Qt::ItemIsUserCheckable);
            item->setCheckState(e.enabled ? Qt::Checked : Qt::Unchecked);
        }
        m_engines->setCurrentRow(0);
    }
    // La misma letra que el resto y que quepan todos sin desplazarse.
    m_engines->setFont(font());
    m_engines->setFixedHeight(m_engines->sizeHintForRow(0) * m_engines->count() + 2 * m_engines->frameWidth() + 4);
    updateEngineUi();
}

QList<EngineSetting> SettingsDialog::engines() const
{
    QList<EngineSetting> list;
    for (int i = 0; i < m_engines->count(); ++i) {
        const QListWidgetItem *item = m_engines->item(i);
        list.append({ static_cast<RomanizationEngine>(item->data(Qt::UserRole).toInt()),
                      item->checkState() == Qt::Checked });
    }
    // Conserva los que aqui no se muestran y garantiza que haya uno activo.
    return EngineList::fromKeys(EngineList::order(list), EngineList::enabled(list));
}

void SettingsDialog::moveEngine(int step)
{
    const int row = m_engines->currentRow();
    const int to = row + step;
    if (row < 0 || to < 0 || to >= m_engines->count())
        return;
    m_engines->insertItem(to, m_engines->takeItem(row));
    m_engines->setCurrentRow(to);
    updateEngineUi();
}

void SettingsDialog::updateEngineUi()
{
    const auto checked = [this](RomanizationEngine engine) {
        for (int i = 0; i < m_engines->count(); ++i) {
            if (m_engines->item(i)->data(Qt::UserRole).toInt() == static_cast<int>(engine))
                return m_engines->item(i)->checkState() == Qt::Checked;
        }
        return false;
    };
    m_webGroup->setEnabled(checked(RomanizationEngine::GoogleWeb));
    m_cloudGroup->setEnabled(checked(RomanizationEngine::GoogleCloud));

    const int row = m_engines->currentRow();
    m_engineUp->setEnabled(row > 0);
    m_engineDown->setEnabled(row >= 0 && row < m_engines->count() - 1);
    // «Probar» actua sobre el motor seleccionado; MeCab no necesita conexion.
    const bool online = row >= 0
                        && RomanizationChain::isOnline(static_cast<RomanizationEngine>(
                            m_engines->item(row)->data(Qt::UserRole).toInt()));
    m_engineTest->setEnabled(online);
    m_engineStatus->clear();
}

void SettingsDialog::testEngine()
{
    if (m_engines->currentRow() < 0)
        return;
    const auto engine = static_cast<RomanizationEngine>(
        m_engines->currentItem()->data(Qt::UserRole).toInt());
    const Settings s = collectSettings();
    m_engineTest->setEnabled(false);
    m_engineStatus->setStyleSheet(QString());
    m_engineStatus->setText(QStringLiteral("Probando…"));

    const QString from = QStringLiteral("東京の空");
    GoogleRomanizer google;
    google.configure({ engine, s.style, s.googleWebUrl, s.googleUserAgent, s.googleCloudProject });
    QString romaji;
    const bool ok = google.romanize(from, &romaji);
    m_engineStatus->setStyleSheet(ok ? QStringLiteral("color: #15803d;") : QStringLiteral("color: #b91c1c;"));
    m_engineStatus->setText(ok ? QStringLiteral("✓ %1 → %2").arg(from, romaji)
                               : QStringLiteral("✗ %1").arg(google.lastError()));
    m_engineTest->setEnabled(true);
}

QWidget *SettingsDialog::buildNamesTab()
{
    auto *tab = new QWidget;
    auto *layout = new QVBoxLayout(tab);
    auto *hint = new QLabel(QStringLiteral(
        "Cómo quieres que se escriban los autores. «Normalizar artistas» propone estas formas cuando encuentra "
        "otra manera de escribir el mismo nombre. Doble clic para editar."));
    hint->setWordWrap(true);
    hint->setProperty("muted", true);
    layout->addWidget(hint);

    m_names = new QListWidget;
    m_names->setObjectName(QStringLiteral("preferredNamesList"));
    m_names->setSelectionMode(QAbstractItemView::ExtendedSelection);
    m_names->setItemDelegate(new ListTools::RowDelegate(m_names));
    layout->addLayout(buildSearchRow(QStringLiteral("names"), QStringLiteral("Buscar un nombre… (Ctrl+F)"),
                                     &m_namesSearch, &m_namesOrder));
    connect(m_namesSearch, &QLineEdit::textChanged, this, &SettingsDialog::filterNames);
    connect(m_namesOrder, &QComboBox::currentIndexChanged, this, &SettingsDialog::sortNames);
    setPreferredNames(m_settings.preferredNames);
    m_namesIndex = new LetterIndex(
        [this]() {
            QHash<QChar, int> rows;
            for (int r = 0; r < m_names->count(); ++r) {
                const QChar letter = LetterIndex::letterOf(m_names->item(r)->text());
                if (!m_names->item(r)->isHidden() && !letter.isNull() && !rows.contains(letter))
                    rows.insert(letter, r);
            }
            return rows;
        },
        [this](int row) {
            m_names->setCurrentRow(row, QItemSelectionModel::ClearAndSelect);
            m_names->scrollToItem(m_names->item(row), QAbstractItemView::PositionAtTop);
        });
    m_namesIndex->setObjectName(QStringLiteral("namesIndex"));
    m_namesIndex->setDescending(m_namesOrder->currentIndex() == 1);
    connect(m_names, &QListWidget::itemChanged, m_namesIndex, qOverload<>(&QWidget::update));
    connect(m_names, &QListWidget::itemChanged, this, &SettingsDialog::markDuplicateNames);
    connect(m_names->itemDelegate(), &QAbstractItemDelegate::commitData, this,
            [this]() { warnIfDuplicateName(m_names->currentRow()); }, Qt::QueuedConnection);
    markDuplicateNames();
    auto *namesRow = new QHBoxLayout;
    namesRow->addWidget(m_names, 1);
    namesRow->addWidget(m_namesIndex);
    layout->addLayout(namesRow, 1);

    auto *row = new QHBoxLayout;
    auto *add = new QPushButton(QStringLiteral("Añadir"));
    add->setObjectName(QStringLiteral("addNameButton"));
    auto *remove = new QPushButton(QStringLiteral("Quitar seleccionados"));
    remove->setObjectName(QStringLiteral("removeNameButton"));
    row->addWidget(add);
    row->addWidget(remove);
    row->addStretch(1);
    layout->addLayout(row);

    connect(add, &QPushButton::clicked, this, [this]() {
        m_namesSearch->clear();
        auto *item = new QListWidgetItem(m_names);
        item->setFlags(item->flags() | Qt::ItemIsEditable);
        m_names->setCurrentItem(item);
        m_names->scrollToBottom();
        m_names->editItem(item);
    });
    connect(remove, &QPushButton::clicked, this, [this]() {
        // Lo que el buscador oculta no se quita aunque siga seleccionado.
        const auto selected = m_names->selectedItems();
        for (QListWidgetItem *item : selected) {
            if (!item->isHidden())
                delete item;
        }
    });
    return tab;
}

void SettingsDialog::setPreferredNames(const QStringList &names)
{
    m_names->clear();
    for (const QString &name : names) {
        auto *item = new QListWidgetItem(name, m_names);
        item->setFlags(item->flags() | Qt::ItemIsEditable);
    }
    sortNames();
}

QHBoxLayout *SettingsDialog::buildSearchRow(const QString &prefix, const QString &placeholder,
                                            QLineEdit **search, QComboBox **order)
{
    auto *row = new QHBoxLayout;
    *search = new QLineEdit;
    (*search)->setObjectName(prefix + QStringLiteral("Search"));
    (*search)->setPlaceholderText(placeholder);
    (*search)->setClearButtonEnabled(true);
    *order = new QComboBox;
    (*order)->setObjectName(prefix + QStringLiteral("Order"));
    (*order)->addItems({ QStringLiteral("A → Z"), QStringLiteral("Z → A") });
    (*order)->setToolTip(prefix == QLatin1String("corrections") ? QStringLiteral("Orden por el romaji")
                                                               : QStringLiteral("Orden por el nombre"));
    row->addWidget(*search, 1);
    row->addWidget(*order);
    return row;
}

namespace {

const QString kDuplicateTip = QStringLiteral("Repetido: ya está en la lista.");

void markItem(QTableWidgetItem *item, bool duplicated)
{
    item->setData(Qt::ForegroundRole, duplicated ? QVariant(QBrush(QColor(0xef, 0x44, 0x44))) : QVariant());
    item->setToolTip(duplicated ? kDuplicateTip : QString());
}

void markItem(QListWidgetItem *item, bool duplicated)
{
    item->setData(Qt::ForegroundRole, duplicated ? QVariant(QBrush(QColor(0xef, 0x44, 0x44))) : QVariant());
    item->setToolTip(duplicated ? kDuplicateTip : QString());
}

} // namespace

int SettingsDialog::markDuplicateCorrections()
{
    const QSignalBlocker blocker(m_table);
    QHash<QString, int> count;
    for (int r = 0; r < m_table->rowCount(); ++r)
        ++count[Duplicates::correctionKey(m_table->item(r, 0)->text())];
    int first = -1;
    for (int r = 0; r < m_table->rowCount(); ++r) {
        const QString key = Duplicates::correctionKey(m_table->item(r, 0)->text());
        const bool duplicated = !key.isEmpty() && count.value(key) > 1;
        markItem(m_table->item(r, 0), duplicated);
        if (duplicated && first < 0)
            first = r;
    }
    m_table->viewport()->update();
    return first;
}

int SettingsDialog::markDuplicateNames()
{
    const QSignalBlocker blocker(m_names);
    QHash<QString, int> count;
    for (int i = 0; i < m_names->count(); ++i)
        ++count[ArtistNormalizer::key(m_names->item(i)->text())];
    int first = -1;
    for (int i = 0; i < m_names->count(); ++i) {
        const QString key = ArtistNormalizer::key(m_names->item(i)->text());
        const bool duplicated = !key.isEmpty() && count.value(key) > 1;
        markItem(m_names->item(i), duplicated);
        if (duplicated && first < 0)
            first = i;
    }
    m_names->viewport()->update();
    return first;
}

void SettingsDialog::warnIfDuplicateCorrection(int row)
{
    if (row < 0 || row >= m_table->rowCount())
        return;
    QList<QPair<QString, QString>> others;
    for (int r = 0; r < m_table->rowCount(); ++r) {
        if (r != row)
            others.append({ m_table->item(r, 0)->text(), m_table->item(r, 1)->text() });
    }
    const int found = Duplicates::findCorrection(others, m_table->item(row, 0)->text());
    if (found < 0)
        return;
    QMessageBox::warning(this, windowTitle(),
                         QStringLiteral("Ya hay una corrección para «%1» → «%2».")
                             .arg(others.at(found).first, others.at(found).second));
}

void SettingsDialog::warnIfDuplicateName(int row)
{
    if (row < 0 || row >= m_names->count())
        return;
    QStringList others;
    for (int i = 0; i < m_names->count(); ++i) {
        if (i != row)
            others << m_names->item(i)->text();
    }
    const int found = Duplicates::findName(others, m_names->item(row)->text());
    if (found >= 0)
        QMessageBox::warning(this, windowTitle(),
                             QStringLiteral("Ese autor ya está en la lista como «%1».").arg(others.at(found)));
}

void SettingsDialog::sortNames()
{
    QStringList names;
    for (int i = 0; i < m_names->count(); ++i)
        names << m_names->item(i)->text();
    const bool descending = m_namesOrder->currentIndex() == 1;
    std::stable_sort(names.begin(), names.end(), [descending](const QString &a, const QString &b) {
        return ListTools::lessThan(a, b, descending);
    });
    for (int i = 0; i < names.size(); ++i)
        m_names->item(i)->setText(names.at(i));
    m_names->clearSelection();
    filterNames();
}

void SettingsDialog::filterNames()
{
    const QString query = m_namesSearch->text();
    for (int i = 0; i < m_names->count(); ++i) {
        QListWidgetItem *item = m_names->item(i);
        item->setHidden(!item->text().isEmpty() && !ListTools::matches(item->text(), query));
    }
    if (m_namesIndex)
        m_namesIndex->setDescending(m_namesOrder->currentIndex() == 1);
    markDuplicateNames();
}

void SettingsDialog::sortCorrections()
{
    // Por romaji; se conservan tambien las filas a medio escribir.
    QList<QPair<QString, QString>> rows;
    for (int r = 0; r < m_table->rowCount(); ++r)
        rows.append({ m_table->item(r, 0)->text(), m_table->item(r, 1)->text() });
    const bool descending = m_corrOrder->currentIndex() == 1;
    std::stable_sort(rows.begin(), rows.end(), [descending](const auto &a, const auto &b) {
        return ListTools::lessThan(a.second, b.second, descending);
    });
    for (int r = 0; r < rows.size(); ++r) {
        m_table->item(r, 0)->setText(rows.at(r).first);
        m_table->item(r, 1)->setText(rows.at(r).second);
    }
    m_table->clearSelection();
    filterCorrections();
}

void SettingsDialog::filterCorrections()
{
    const QString query = m_corrSearch->text();
    for (int r = 0; r < m_table->rowCount(); ++r) {
        const QString from = m_table->item(r, 0)->text();
        const QString to = m_table->item(r, 1)->text();
        const bool empty = from.isEmpty() && to.isEmpty();
        m_table->setRowHidden(r, !empty && !ListTools::matches(from, query) && !ListTools::matches(to, query));
    }
    if (m_corrIndex)
        m_corrIndex->setDescending(m_corrOrder->currentIndex() == 1);
    markDuplicateCorrections();
}

QWidget *SettingsDialog::buildBackupTab()
{
    auto *tab = new QWidget;
    auto *layout = new QVBoxLayout(tab);

    auto *settingsGroup = new QGroupBox(QStringLiteral("Configuración de la aplicación"));
    auto *sl = new QVBoxLayout(settingsGroup);
    auto *settingsHint = new QLabel(QStringLiteral(
        "Exporta o importa todas las preferencias: apariencia (tamaño de fuente e iconos), confirmación al quitar pistas, "
        "romanización y campos, opciones de guardado (destino, carpetas, nombres y colisiones), MusicBrainz y conversión. "
        "No incluye las correcciones ni el tamaño/posición de la ventana ni las últimas carpetas usadas. "
        "Al importar se valida todo el archivo antes de cambiar nada y se aplica al pulsar Guardar."));
    settingsHint->setWordWrap(true);
    settingsHint->setProperty("muted", true);
    sl->addWidget(settingsHint);
    auto *srow = new QHBoxLayout;
    auto *exportSettingsBtn = new QPushButton(QStringLiteral("Exportar configuración…"));
    exportSettingsBtn->setObjectName(QStringLiteral("exportSettingsButton"));
    auto *importSettingsBtn = new QPushButton(QStringLiteral("Importar configuración…"));
    importSettingsBtn->setObjectName(QStringLiteral("importSettingsButton"));
    srow->addWidget(exportSettingsBtn);
    srow->addWidget(importSettingsBtn);
    srow->addStretch(1);
    sl->addLayout(srow);
    layout->addWidget(settingsGroup);

    auto *corrGroup = new QGroupBox(QStringLiteral("Correcciones de romanización"));
    auto *cl = new QVBoxLayout(corrGroup);
    auto *corrHint = new QLabel(QStringLiteral(
        "Exporta la tabla de correcciones a JSON o CSV (UTF-8 con BOM, compatible con Excel; columnas from,to). "
        "Al importar se valida el archivo y puedes reemplazar las correcciones existentes o añadir solo las nuevas "
        "(sin duplicar el texto original). Los cambios se guardan al pulsar Guardar."));
    corrHint->setWordWrap(true);
    corrHint->setProperty("muted", true);
    cl->addWidget(corrHint);
    auto *crow = new QHBoxLayout;
    auto *exportCorrBtn = new QPushButton(QStringLiteral("Exportar correcciones…"));
    exportCorrBtn->setObjectName(QStringLiteral("exportCorrectionsButton"));
    auto *importCorrBtn = new QPushButton(QStringLiteral("Importar correcciones…"));
    importCorrBtn->setObjectName(QStringLiteral("importCorrectionsButton"));
    crow->addWidget(exportCorrBtn);
    crow->addWidget(importCorrBtn);
    crow->addStretch(1);
    cl->addLayout(crow);
    layout->addWidget(corrGroup);

    auto *namesGroup = new QGroupBox(QStringLiteral("Nombres preferidos de artistas"));
    auto *nl = new QVBoxLayout(namesGroup);
    auto *namesHint = new QLabel(QStringLiteral(
        "Exporta la lista a JSON o CSV (una columna: name). Al importar puedes reemplazarla o añadir solo los "
        "autores que no tengas. Los cambios se guardan al pulsar Guardar."));
    namesHint->setWordWrap(true);
    namesHint->setProperty("muted", true);
    nl->addWidget(namesHint);
    auto *nrow = new QHBoxLayout;
    auto *exportNamesBtn = new QPushButton(QStringLiteral("Exportar nombres…"));
    exportNamesBtn->setObjectName(QStringLiteral("exportNamesButton"));
    auto *importNamesBtn = new QPushButton(QStringLiteral("Importar nombres…"));
    importNamesBtn->setObjectName(QStringLiteral("importNamesButton"));
    nrow->addWidget(exportNamesBtn);
    nrow->addWidget(importNamesBtn);
    nrow->addStretch(1);
    nl->addLayout(nrow);
    layout->addWidget(namesGroup);
    connect(exportNamesBtn, &QPushButton::clicked, this, &SettingsDialog::onExportNames);
    connect(importNamesBtn, &QPushButton::clicked, this, &SettingsDialog::onImportNames);

    m_backupStatus = new QLabel;
    m_backupStatus->setObjectName(QStringLiteral("backupStatus"));
    m_backupStatus->setWordWrap(true);
    m_backupStatus->setStyleSheet(QStringLiteral("color: #15803d;"));
    layout->addWidget(m_backupStatus);
    layout->addStretch(1);

    connect(exportSettingsBtn, &QPushButton::clicked, this, &SettingsDialog::onExportSettings);
    connect(importSettingsBtn, &QPushButton::clicked, this, &SettingsDialog::onImportSettings);
    connect(exportCorrBtn, &QPushButton::clicked, this, &SettingsDialog::onExportCorrections);
    connect(importCorrBtn, &QPushButton::clicked, this, &SettingsDialog::onImportCorrections);
    return tab;
}

void SettingsDialog::adjustFontScale(int delta)
{
    m_fontScale = UiTheme::clampFontScale(m_fontScale + delta);
    updateAppearanceLabels();
}

void SettingsDialog::adjustIconScale(int delta)
{
    m_iconScale = UiTheme::clampIconScale(m_iconScale + delta);
    updateAppearanceLabels();
}

void SettingsDialog::updateAppearanceLabels()
{
    if (m_fontValue)
        m_fontValue->setText(QStringLiteral("%1 %").arg(m_fontScale));
    if (m_iconValue)
        m_iconValue->setText(QStringLiteral("%1 %").arg(m_iconScale));
}

void SettingsDialog::browseFfmpeg()
{
    const QString start = m_ffmpegEdit->text().trimmed().isEmpty()
                              ? QDir::homePath()
                              : QFileInfo(m_ffmpegEdit->text().trimmed()).absolutePath();
#ifdef Q_OS_WIN
    const QString filter = QStringLiteral("FFmpeg (ffmpeg.exe);;Ejecutables (*.exe);;Todos los archivos (*)");
#else
    const QString filter = QStringLiteral("Todos los archivos (*)");
#endif
    const QString path = QFileDialog::getOpenFileName(this, QStringLiteral("Elegir el ejecutable de FFmpeg"),
                                                      start, filter);
    if (path.isEmpty())
        return;
    QString err;
    if (!Converter::checkFfmpeg(path, nullptr, &err)) {
        QMessageBox::warning(this, windowTitle(), err);
        return;
    }
    m_ffmpegEdit->setText(QDir::cleanPath(path));
    updateFfmpegStatus();
}

void SettingsDialog::resetFfmpeg()
{
    m_ffmpegEdit->clear();
    updateFfmpegStatus();
}

void SettingsDialog::updateFfmpegStatus()
{
    if (!m_ffmpegStatus)
        return;
    const QString custom = m_ffmpegEdit->text().trimmed();
    if (!custom.isEmpty() && !QFileInfo::exists(custom)) {
        m_ffmpegStatus->setText(QStringLiteral("⚠ La ruta indicada no existe. Corrígela o pulsa «Automático»."));
        m_ffmpegStatus->setStyleSheet(QStringLiteral("color: #b45309;"));
        return;
    }
    const QString resolved = Converter::resolveFfmpeg(custom);
    if (resolved.isEmpty()) {
        m_ffmpegStatus->setText(QStringLiteral("✗ No se encontró FFmpeg. El conversor de formato no estará disponible hasta indicar su ruta."));
        m_ffmpegStatus->setStyleSheet(QStringLiteral("color: #b91c1c;"));
        return;
    }
    QString version;
    QString err;
    if (Converter::checkFfmpeg(resolved, &version, &err)) {
        m_ffmpegStatus->setText(QStringLiteral("✓ En uso: %1\n%2").arg(QDir::toNativeSeparators(resolved), version));
        m_ffmpegStatus->setStyleSheet(QStringLiteral("color: #15803d;"));
    } else {
        m_ffmpegStatus->setText(QStringLiteral("⚠ %1").arg(err));
        m_ffmpegStatus->setStyleSheet(QStringLiteral("color: #b45309;"));
    }
}

void SettingsDialog::updateDictionaryStatus()
{
    const QString custom = m_dictEdit->text().trimmed();
    if (!custom.isEmpty() && !AppPaths::isValidDictionary(custom)) {
        m_dictStatus->setText(QStringLiteral("⚠ Esa carpeta no contiene un diccionario válido (faltan sys.dic, unk.dic o dicrc). Se ignorará."));
        m_dictStatus->setStyleSheet(QStringLiteral("color: #b45309;"));
        return;
    }
    const QString effective = AppPaths::resolveDictionary(custom);
    if (effective.isEmpty()) {
        m_dictStatus->setText(QStringLiteral("✗ No se encontró ningún diccionario. La conversión no estará disponible."));
        m_dictStatus->setStyleSheet(QStringLiteral("color: #b91c1c;"));
    } else {
        m_dictStatus->setText(QStringLiteral("✓ En uso: %1").arg(effective));
        m_dictStatus->setStyleSheet(QStringLiteral("color: #15803d;"));
    }
}

void SettingsDialog::browseDictionary()
{
    const QString start = m_dictEdit->text().trimmed().isEmpty()
                              ? AppPaths::resolveDictionary(QString())
                              : m_dictEdit->text().trimmed();
    const QString dir = QFileDialog::getExistingDirectory(this, QStringLiteral("Elegir carpeta del diccionario"), start);
    if (!dir.isEmpty())
        m_dictEdit->setText(dir);
}

void SettingsDialog::resetDictionary()
{
    m_dictEdit->clear();
}

void SettingsDialog::addCorrection()
{
    m_corrSearch->clear();
    const int r = m_table->rowCount();
    m_table->insertRow(r);
    m_table->setItem(r, 0, new QTableWidgetItem(QString()));
    m_table->setItem(r, 1, new QTableWidgetItem(QString()));
    m_table->setCurrentCell(r, 0);
    m_table->scrollToBottom();
    m_table->editItem(m_table->item(r, 0));
}

void SettingsDialog::removeCorrections()
{
    QList<int> rows;
    const auto selected = m_table->selectionModel()->selectedRows();
    for (const QModelIndex &idx : selected)
        rows << idx.row();
    if (rows.isEmpty()) {
        if (m_table->currentRow() >= 0)
            rows << m_table->currentRow();
    }
    std::sort(rows.begin(), rows.end(), std::greater<int>());
    rows.erase(std::unique(rows.begin(), rows.end()), rows.end());
    for (int r : rows) {
        // Lo que el buscador oculta no se quita aunque siga seleccionado.
        if (r >= 0 && r < m_table->rowCount() && !m_table->isRowHidden(r))
            m_table->removeRow(r);
    }
}

QList<QPair<QString, QString>> SettingsDialog::correctionsFromTable() const
{
    QList<QPair<QString, QString>> list;
    for (int r = 0; r < m_table->rowCount(); ++r) {
        const QTableWidgetItem *from = m_table->item(r, 0);
        const QTableWidgetItem *to = m_table->item(r, 1);
        const QString f = from ? from->text() : QString();
        const QString t = to ? to->text() : QString();
        if (!f.trimmed().isEmpty())
            list.append({ f, t });
    }
    return list;
}

QList<QPair<QString, QString>> SettingsDialog::corrections() const
{
    return correctionsFromTable();
}

void SettingsDialog::setCorrections(const QList<QPair<QString, QString>> &list)
{
    m_table->setRowCount(0);
    for (const auto &c : list) {
        const int r = m_table->rowCount();
        m_table->insertRow(r);
        m_table->setItem(r, 0, new QTableWidgetItem(c.first));
        m_table->setItem(r, 1, new QTableWidgetItem(c.second));
    }
    sortCorrections();
}

Settings SettingsDialog::collectSettings() const
{
    Settings s = m_settings;
    if (m_style)
        s.style = static_cast<RomanizationStyle>(m_style->currentIndex());
    if (m_cap)
        s.capitalization = static_cast<Capitalization>(m_cap->currentIndex());
    for (int i = 0; i < 6; ++i) {
        if (m_fieldChecks[i])
            s.setConvertField(m_fieldIds[i], m_fieldChecks[i]->isChecked());
    }
    if (m_dictEdit)
        s.dictDir = m_dictEdit->text().trimmed();
    if (m_names) {
        s.preferredNames.clear();
        for (int i = 0; i < m_names->count(); ++i) {
            const QString name = m_names->item(i)->text().trimmed();
            if (!name.isEmpty())
                s.preferredNames << name;
        }
    }
    if (m_engines) {
        s.engines = engines();
        s.googleWebUrl = m_webUrl->text().trimmed();
        s.googleUserAgent = m_userAgent->text().trimmed();
        s.googleCloudProject = m_cloudProject->text().trimmed();
    }
    if (m_mbContact)
        s.mbContact = m_mbContact->text().trimmed();
    if (m_mbAutoApply)
        s.mbAutoApply = m_mbAutoApply->isChecked();
    if (m_mbDownloadCover)
        s.mbDownloadCover = m_mbDownloadCover->isChecked();
    if (m_mbWriteIds)
        s.mbWriteIds = m_mbWriteIds->isChecked();
    if (m_confirmRemove)
        s.confirmRemoveFromList = m_confirmRemove->isChecked();
    if (m_autoSave)
        s.autoSaveRecovery = m_autoSave->isChecked();
    s.fontScale = m_fontScale;
    s.iconScale = m_iconScale;
    if (m_ffmpegEdit)
        s.ffmpegPath = m_ffmpegEdit->text().trimmed();
    return s;
}

Settings SettingsDialog::settings() const
{
    return collectSettings();
}

void SettingsDialog::applySettingsToUi(const Settings &imported)
{
    Settings s = imported;
    // La carpeta del diccionario es propia de cada equipo: si la ruta
    // importada no existe aqui, se conserva la configurada en este equipo.
    if (!s.dictDir.trimmed().isEmpty() && !AppPaths::isValidDictionary(s.dictDir))
        s.dictDir = m_settings.dictDir;
    m_settings = s;
    if (m_style)
        m_style->setCurrentIndex(qBound(0, static_cast<int>(s.style), 2));
    if (m_cap)
        m_cap->setCurrentIndex(qBound(0, static_cast<int>(s.capitalization), 2));
    for (int i = 0; i < 6; ++i) {
        if (m_fieldChecks[i])
            m_fieldChecks[i]->setChecked(s.convertField(m_fieldIds[i]));
    }
    if (m_dictEdit)
        m_dictEdit->setText(s.dictDir);
    if (m_names)
        setPreferredNames(s.preferredNames);
    if (m_engines) {
        setEngines(s.engines);
        m_webUrl->setText(s.googleWebUrl);
        m_userAgent->setText(s.googleUserAgent);
        m_cloudProject->setText(s.googleCloudProject);
    }
    if (m_mbContact)
        m_mbContact->setText(s.mbContact);
    if (m_mbAutoApply)
        m_mbAutoApply->setChecked(s.mbAutoApply);
    if (m_mbDownloadCover)
        m_mbDownloadCover->setChecked(s.mbDownloadCover);
    if (m_mbWriteIds)
        m_mbWriteIds->setChecked(s.mbWriteIds);
    if (m_confirmRemove)
        m_confirmRemove->setChecked(s.confirmRemoveFromList);
    if (m_autoSave)
        m_autoSave->setChecked(s.autoSaveRecovery);
    m_fontScale = UiTheme::clampFontScale(s.fontScale);
    m_iconScale = UiTheme::clampIconScale(s.iconScale);
    updateAppearanceLabels();
    if (m_ffmpegEdit)
        m_ffmpegEdit->setText(s.ffmpegPath);
    updateFfmpegStatus();
    updateDictionaryStatus();
}

bool SettingsDialog::exportSettingsFile(const QString &path, QString *error) const
{
    return ConfigTransfer::exportSettings(path, collectSettings(), error);
}

bool SettingsDialog::importSettingsFile(const QString &path, QString *error)
{
    Settings imported = collectSettings();
    if (!ConfigTransfer::importSettings(path, &imported, error))
        return false;
    applySettingsToUi(imported);
    return true;
}

bool SettingsDialog::exportCorrectionsFile(const QString &path, QString *error) const
{
    if (QFileInfo(path).suffix().toLower() == QLatin1String("csv"))
        return ConfigTransfer::exportCorrectionsCsv(path, correctionsFromTable(), error);
    return ConfigTransfer::exportCorrectionsJson(path, correctionsFromTable(), error);
}

bool SettingsDialog::importCorrectionsFile(const QString &path, bool replace, QString *error)
{
    QList<QPair<QString, QString>> imported;
    if (!ConfigTransfer::importCorrections(path, &imported, error))
        return false;
    const QList<QPair<QString, QString>> merged =
        ConfigTransfer::mergeCorrections(correctionsFromTable(), imported, replace);
    setCorrections(merged);
    if (m_backupStatus) {
        m_backupStatus->setText(QStringLiteral("Se importaron %1 corrección(es) (%2). Pulsa Guardar para conservarlas.")
                                    .arg(imported.size())
                                    .arg(replace ? QStringLiteral("reemplazando las existentes")
                                                 : QStringLiteral("añadidas a las existentes")));
    }
    return true;
}

bool SettingsDialog::exportNamesFile(const QString &path, QString *error) const
{
    return ConfigTransfer::exportNames(path, collectSettings().preferredNames, error);
}

bool SettingsDialog::importNamesFile(const QString &path, bool replace, QString *error)
{
    QStringList imported;
    if (!ConfigTransfer::importNames(path, &imported, error))
        return false;
    const QStringList merged = ConfigTransfer::mergeNames(collectSettings().preferredNames, imported, replace);
    setPreferredNames(merged);
    if (m_backupStatus)
        m_backupStatus->setText(QStringLiteral("Nombres importados: la lista queda con %1. Pulsa Guardar para conservarla.")
                                    .arg(merged.size()));
    return true;
}

void SettingsDialog::onExportNames()
{
    const QString dir = QStandardPaths::writableLocation(QStandardPaths::DocumentsLocation);
    QString selectedFilter = QStringLiteral("JSON (*.json)");
    QString path = QFileDialog::getSaveFileName(
        this, QStringLiteral("Exportar nombres"),
        QDir(dir).filePath(QStringLiteral("MetaMusicEditor-nombres.json")),
        QStringLiteral("JSON (*.json);;CSV para Excel (*.csv)"), &selectedFilter);
    if (path.isEmpty())
        return;
    if (QFileInfo(path).suffix().isEmpty())
        path += selectedFilter.contains(QStringLiteral("CSV")) ? QStringLiteral(".csv") : QStringLiteral(".json");
    QString err;
    if (!exportNamesFile(path, &err)) {
        QMessageBox::warning(this, windowTitle(), QStringLiteral("No se pudieron exportar los nombres:\n%1").arg(err));
        return;
    }
    const QString msg = QStringLiteral("Nombres exportados a %1").arg(QDir::toNativeSeparators(path));
    if (m_backupStatus)
        m_backupStatus->setText(msg);
    QMessageBox::information(this, QStringLiteral("Exportar nombres"), msg);
}

void SettingsDialog::onImportNames()
{
    const QString dir = QStandardPaths::writableLocation(QStandardPaths::DocumentsLocation);
    const QString path = QFileDialog::getOpenFileName(
        this, QStringLiteral("Importar nombres"), dir,
        QStringLiteral("Nombres (*.json *.csv);;Todos los archivos (*)"));
    if (path.isEmpty())
        return;
    QStringList imported;
    QString err;
    if (!ConfigTransfer::importNames(path, &imported, &err)) {
        QMessageBox::warning(this, windowTitle(), QStringLiteral("No se pudieron importar los nombres:\n\n%1").arg(err));
        return;
    }
    QMessageBox box(QMessageBox::Question, QStringLiteral("Importar nombres"),
                    QStringLiteral("El archivo contiene %1 nombre(s).\n¿Qué quieres hacer?").arg(imported.size()),
                    QMessageBox::NoButton, this);
    QPushButton *replaceBtn = box.addButton(QStringLiteral("Reemplazar los existentes"), QMessageBox::AcceptRole);
    QPushButton *appendBtn = box.addButton(QStringLiteral("Añadir a los existentes"), QMessageBox::ActionRole);
    box.addButton(QStringLiteral("Cancelar"), QMessageBox::RejectRole);
    box.exec();
    if (box.clickedButton() != replaceBtn && box.clickedButton() != appendBtn)
        return;
    if (!importNamesFile(path, box.clickedButton() == replaceBtn, &err))
        QMessageBox::warning(this, windowTitle(), QStringLiteral("No se pudieron importar los nombres:\n\n%1").arg(err));
}

void SettingsDialog::onExportSettings()
{
    const QString dir = QStandardPaths::writableLocation(QStandardPaths::DocumentsLocation);
    QString path = QFileDialog::getSaveFileName(
        this, QStringLiteral("Exportar configuración"),
        QDir(dir).filePath(QStringLiteral("MetaMusicEditor-config.json")),
        QStringLiteral("Configuración de MetaMusic Editor (*.json)"));
    if (path.isEmpty())
        return;
    if (QFileInfo(path).suffix().isEmpty())
        path += QStringLiteral(".json");
    QString err;
    if (!exportSettingsFile(path, &err)) {
        QMessageBox::warning(this, windowTitle(), QStringLiteral("No se pudo exportar la configuración:\n%1").arg(err));
        return;
    }
    const QString msg = QStringLiteral("Configuración exportada a %1").arg(QDir::toNativeSeparators(path));
    if (m_backupStatus)
        m_backupStatus->setText(msg);
    QMessageBox::information(this, QStringLiteral("Exportar configuración"), msg);
}

void SettingsDialog::onImportSettings()
{
    const QString dir = QStandardPaths::writableLocation(QStandardPaths::DocumentsLocation);
    const QString path = QFileDialog::getOpenFileName(
        this, QStringLiteral("Importar configuración"), dir,
        QStringLiteral("Configuración de MetaMusic Editor (*.json);;Todos los archivos (*)"));
    if (path.isEmpty())
        return;
    Settings imported = collectSettings();
    QString err;
    if (!ConfigTransfer::importSettings(path, &imported, &err)) {
        QMessageBox::warning(this, windowTitle(), QStringLiteral("No se pudo importar la configuración:\n\n%1").arg(err));
        return;
    }
    const auto answer = QMessageBox::question(
        this, QStringLiteral("Importar configuración"),
        QStringLiteral("¿Importar la configuración de «%1»?\n\nSustituirá los ajustes actuales del diálogo "
                       "(las correcciones no cambian). Se aplicará al pulsar Guardar.")
            .arg(QFileInfo(path).fileName()),
        QMessageBox::Yes | QMessageBox::No, QMessageBox::No);
    if (answer != QMessageBox::Yes)
        return;
    applySettingsToUi(imported);
    if (m_backupStatus)
        m_backupStatus->setText(QStringLiteral("Configuración importada. Pulsa Guardar para aplicarla."));
}

void SettingsDialog::onExportCorrections()
{
    const QString dir = QStandardPaths::writableLocation(QStandardPaths::DocumentsLocation);
    QString selectedFilter = QStringLiteral("JSON (*.json)");
    QString path = QFileDialog::getSaveFileName(
        this, QStringLiteral("Exportar correcciones"),
        QDir(dir).filePath(QStringLiteral("MetaMusicEditor-correcciones.json")),
        QStringLiteral("JSON (*.json);;CSV para Excel (*.csv)"), &selectedFilter);
    if (path.isEmpty())
        return;
    const QString suffix = QFileInfo(path).suffix().toLower();
    const bool csv = suffix == QLatin1String("csv")
                     || (suffix.isEmpty() && selectedFilter.contains(QStringLiteral("CSV")));
    if (suffix.isEmpty())
        path += csv ? QStringLiteral(".csv") : QStringLiteral(".json");
    QString err;
    if (!exportCorrectionsFile(path, &err)) {
        QMessageBox::warning(this, windowTitle(), QStringLiteral("No se pudieron exportar las correcciones:\n%1").arg(err));
        return;
    }
    const QString msg = QStringLiteral("Correcciones exportadas a %1").arg(QDir::toNativeSeparators(path));
    if (m_backupStatus)
        m_backupStatus->setText(msg);
    QMessageBox::information(this, QStringLiteral("Exportar correcciones"), msg);
}

void SettingsDialog::onImportCorrections()
{
    const QString dir = QStandardPaths::writableLocation(QStandardPaths::DocumentsLocation);
    const QString path = QFileDialog::getOpenFileName(
        this, QStringLiteral("Importar correcciones"), dir,
        QStringLiteral("Correcciones (*.json *.csv);;JSON (*.json);;CSV (*.csv);;Todos los archivos (*)"));
    if (path.isEmpty())
        return;
    QList<QPair<QString, QString>> imported;
    QString err;
    if (!ConfigTransfer::importCorrections(path, &imported, &err)) {
        QMessageBox::warning(this, windowTitle(), QStringLiteral("No se pudieron importar las correcciones:\n\n%1").arg(err));
        return;
    }
    QMessageBox box(QMessageBox::Question, QStringLiteral("Importar correcciones"),
                    QStringLiteral("El archivo contiene %1 corrección(es).\n¿Qué quieres hacer?")
                        .arg(imported.size()),
                    QMessageBox::NoButton, this);
    QPushButton *replaceBtn = box.addButton(QStringLiteral("Reemplazar las existentes"), QMessageBox::AcceptRole);
    QPushButton *appendBtn = box.addButton(QStringLiteral("Añadir a las existentes"), QMessageBox::ActionRole);
    box.addButton(QStringLiteral("Cancelar"), QMessageBox::RejectRole);
    box.exec();
    if (box.clickedButton() != replaceBtn && box.clickedButton() != appendBtn)
        return;
    const bool replace = (box.clickedButton() == replaceBtn);
    if (!importCorrectionsFile(path, replace, &err)) {
        QMessageBox::warning(this, windowTitle(), QStringLiteral("No se pudieron importar las correcciones:\n\n%1").arg(err));
    }
}

void SettingsDialog::accept()
{
    const QString custom = m_dictEdit->text().trimmed();
    if (!custom.isEmpty() && !AppPaths::isValidDictionary(custom)) {
        QMessageBox::warning(this, windowTitle(),
                             QStringLiteral("La carpeta de diccionario indicada no es válida (debe contener sys.dic, unk.dic y dicrc). Corrígela o pulsa «Automático»."));
        return;
    }
    const QString webUrl = m_webUrl ? m_webUrl->text().trimmed() : QString();
    if (!webUrl.isEmpty() && !GoogleRomanizer::isAllowedUrl(QUrl(webUrl))) {
        QMessageBox::warning(this, windowTitle(),
                             QStringLiteral("La URL de Google Translate debe empezar por https://. Corrígela."));
        return;
    }
    const int correction = markDuplicateCorrections();
    const int name = markDuplicateNames();
    if (correction >= 0 || name >= 0) {
        // Se lleva a la primera fila repetida para corregirla.
        QTableWidget *table = m_table;
        auto *tabs = findChild<QTabWidget *>();
        for (int i = 0; i < tabs->count(); ++i) {
            if (tabs->widget(i)->isAncestorOf(correction >= 0 ? static_cast<QWidget *>(table) : m_names))
                tabs->setCurrentIndex(i);
        }
        if (correction >= 0) {
            m_corrSearch->clear();
            m_table->selectRow(correction);
            m_table->scrollToItem(m_table->item(correction, 0));
        } else {
            m_namesSearch->clear();
            m_names->setCurrentRow(name, QItemSelectionModel::ClearAndSelect);
        }
        QMessageBox::warning(this, windowTitle(),
                             correction >= 0
                                 ? QStringLiteral("Hay correcciones repetidas (en rojo). Deja una sola de cada texto antes de guardar.")
                                 : QStringLiteral("Hay nombres repetidos (en rojo). Deja uno solo de cada autor antes de guardar."));
        return;
    }
    const bool usesWeb = m_engines && EngineList::enabled(engines()).contains(
                             EngineList::key(RomanizationEngine::GoogleWeb));
    if (usesWeb && (webUrl.isEmpty() || m_userAgent->text().trimmed().isEmpty())) {
        QMessageBox::warning(this, windowTitle(),
                             QStringLiteral("Para usar Google Translate (web) indica su URL y tu User-Agent en la pestaña Motor, "
                                            "o desactiva ese motor."));
        return;
    }
    const QString ffmpeg = m_ffmpegEdit ? m_ffmpegEdit->text().trimmed() : QString();
    if (!ffmpeg.isEmpty()) {
        QString err;
        if (!Converter::checkFfmpeg(ffmpeg, nullptr, &err)) {
            QMessageBox::warning(this, windowTitle(),
                                 QStringLiteral("La ruta de FFmpeg indicada no es válida (%1). Corrígela o pulsa «Automático».").arg(err));
            return;
        }
    }

    m_settings = collectSettings();

    if (!Settings::saveCorrections(correctionsFromTable())) {
        QMessageBox::warning(this, windowTitle(),
                             QStringLiteral("No se pudieron guardar las correcciones en «%1».").arg(AppPaths::correctionsFile()));
    }
    QDialog::accept();
}
