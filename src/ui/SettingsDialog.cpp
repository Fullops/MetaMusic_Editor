#include "ui/SettingsDialog.h"

#include <QCheckBox>
#include <QComboBox>
#include <QDialogButtonBox>
#include <QFileDialog>
#include <QFormLayout>
#include <QGroupBox>
#include <QHBoxLayout>
#include <QHeaderView>
#include <QLabel>
#include <QLineEdit>
#include <QMessageBox>
#include <QPushButton>
#include <QTableWidget>
#include <QTabWidget>
#include <QVBoxLayout>

#include "app/AppPaths.h"

SettingsDialog::SettingsDialog(const Settings &current, QWidget *parent)
    : QDialog(parent), m_settings(current)
{
    setWindowTitle(QStringLiteral("Ajustes"));
    resize(660, 620);

    auto *layout = new QVBoxLayout(this);
    auto *tabs = new QTabWidget;
    layout->addWidget(tabs, 1);

    // ------------------------------------------------------------------
    // Tab 1: Romanizacion y campos
    // ------------------------------------------------------------------
    auto *romanTab = new QWidget;
    auto *romanLayout = new QVBoxLayout(romanTab);

    auto *romanGroup = new QGroupBox(QStringLiteral("Romanización (kanji/kana → romaji)"));
    auto *romanForm = new QFormLayout(romanGroup);
    m_style = new QComboBox;
    m_style->addItem(QStringLiteral("Hepburn ASCII (Tokyo, Yoru ni Kakeru)"));
    m_style->addItem(QStringLiteral("Hepburn con macrones (Tōkyō, Yōru)"));
    m_style->addItem(QStringLiteral("Kunrei-shiki (Tôkyô, Yoru ni Kakeru)"));
    m_style->setCurrentIndex(qBound(0, static_cast<int>(current.style), 2));
    m_cap = new QComboBox;
    m_cap->addItem(QStringLiteral("Solo la primera letra del campo"));
    m_cap->addItem(QStringLiteral("Cada palabra"));
    m_cap->addItem(QStringLiteral("Sin cambios (minúsculas)"));
    m_cap->setCurrentIndex(qBound(0, static_cast<int>(current.capitalization), 2));
    romanForm->addRow(QStringLiteral("Estilo:"), m_style);
    romanForm->addRow(QStringLiteral("Mayúsculas:"), m_cap);
    auto *hint = new QLabel(QStringLiteral(
        "La conversión se aplica a los campos marcados abajo que contengan kana o kanji. "
        "El texto que no es japonés se conserva. Antes de escribir nada se muestra el resultado "
        "para revisarlo (salvo que marques «Omitir revisión»)."));
    hint->setWordWrap(true);
    hint->setStyleSheet(QStringLiteral("color: #6b7280;"));
    romanForm->addRow(hint);
    romanLayout->addWidget(romanGroup);

    auto *fieldsGroup = new QGroupBox(QStringLiteral("Campos que se convierten"));
    auto *fieldsLayout = new QVBoxLayout(fieldsGroup);
    const Field ids[6] = { Field::Title, Field::Artist, Field::Album,
                           Field::AlbumArtist, Field::Composer, Field::Comment };
    for (int i = 0; i < 6; ++i) {
        m_fieldIds[i] = ids[i];
        m_fieldChecks[i] = new QCheckBox(Fields::label(ids[i]));
        m_fieldChecks[i]->setChecked(current.convertField(ids[i]));
        fieldsLayout->addWidget(m_fieldChecks[i]);
    }
    auto *fieldsHint = new QLabel(QStringLiteral(
        "La letra y los campos numéricos no se convierten nunca automáticamente; "
        "siempre se pueden editar a mano. Los botones «あ→A» de cada campo funcionan "
        "aunque el campo esté desmarcado aquí."));
    fieldsHint->setWordWrap(true);
    fieldsHint->setStyleSheet(QStringLiteral("color: #6b7280;"));
    fieldsLayout->addWidget(fieldsHint);
    romanLayout->addWidget(fieldsGroup);
    romanLayout->addStretch(1);
    tabs->addTab(romanTab, QStringLiteral("Romanización"));

    // ------------------------------------------------------------------
    // Tab 2: Diccionario
    // ------------------------------------------------------------------
    auto *dictTab = new QWidget;
    auto *dictLayout = new QVBoxLayout(dictTab);
    auto *dictGroup = new QGroupBox(QStringLiteral("Diccionario de MeCab (ipadic)"));
    auto *dictForm = new QFormLayout(dictGroup);
    auto *dictRow = new QHBoxLayout;
    m_dictEdit = new QLineEdit(current.dictDir);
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
    dictHint->setStyleSheet(QStringLiteral("color: #6b7280;"));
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
    mbInfo->setStyleSheet(QStringLiteral("color: #6b7280;"));
    mbForm->addRow(mbInfo);

    m_mbContact = new QLineEdit(current.mbContact);
    m_mbContact->setPlaceholderText(QStringLiteral("https://github.com/tuusuario/ModificadorDeMetadatos"));
    m_mbContact->setToolTip(QStringLiteral("Dato de contacto que MusicBrainz pide incluir en el User-Agent (una URL o un correo). No es un usuario ni una contraseña."));
    mbForm->addRow(QStringLiteral("Contacto (User-Agent):"), m_mbContact);

    m_mbAutoApply = new QCheckBox(QStringLiteral("Aplicar automáticamente si hay una única coincidencia fiable"));
    m_mbAutoApply->setChecked(current.mbAutoApply);
    m_mbAutoApply->setToolTip(QStringLiteral("Si se desmarca, el botón MusicBrainz siempre abre el diálogo para que elijas la coincidencia."));
    mbForm->addRow(m_mbAutoApply);

    m_mbDownloadCover = new QCheckBox(QStringLiteral("Descargar la portada del Cover Art Archive al aplicar"));
    m_mbDownloadCover->setChecked(current.mbDownloadCover);
    mbForm->addRow(m_mbDownloadCover);

    m_mbWriteIds = new QCheckBox(QStringLiteral("Escribir los IDs de MusicBrainz en los archivos nuevos"));
    m_mbWriteIds->setChecked(current.mbWriteIds);
    m_mbWriteIds->setToolTip(QStringLiteral("IDs compatibles con MusicBrainz Picard: permiten volver a consultar la misma edición y completar datos más adelante."));
    mbForm->addRow(m_mbWriteIds);

    mbLayout->addWidget(mbGroup);
    mbLayout->addStretch(1);
    tabs->addTab(mbTab, QStringLiteral("MusicBrainz"));

    // ------------------------------------------------------------------
    // Tab 3: Correcciones
    // ------------------------------------------------------------------
    auto *corrTab = new QWidget;
    auto *corrLayout = new QVBoxLayout(corrTab);
    auto *corrHint = new QLabel(QStringLiteral(
        "Correcciones manuales para palabras que el diccionario lee mal (sobre todo nombres de artistas). "
        "La columna izquierda es el texto tal cual aparece en la etiqueta (puede ser una palabra o una frase) "
        "y la derecha el romaji que debe ponerse en su lugar. Se aplican antes que MeCab, respetando mayúsculas."));
    corrHint->setWordWrap(true);
    corrHint->setStyleSheet(QStringLiteral("color: #6b7280;"));
    corrLayout->addWidget(corrHint);

    m_table = new QTableWidget(0, 2);
    m_table->setHorizontalHeaderLabels({ QStringLiteral("Japonés (texto original)"),
                                         QStringLiteral("Romaji") });
    m_table->horizontalHeader()->setSectionResizeMode(QHeaderView::Stretch);
    m_table->verticalHeader()->setVisible(false);
    m_table->setSelectionBehavior(QAbstractItemView::SelectRows);
    const auto corrections = Settings::loadCorrections();
    for (const auto &c : corrections) {
        const int r = m_table->rowCount();
        m_table->insertRow(r);
        m_table->setItem(r, 0, new QTableWidgetItem(c.first));
        m_table->setItem(r, 1, new QTableWidgetItem(c.second));
    }
    corrLayout->addWidget(m_table, 1);

    auto *corrButtons = new QHBoxLayout;
    auto *addBtn = new QPushButton(QStringLiteral("Añadir"));
    auto *removeBtn = new QPushButton(QStringLiteral("Quitar seleccionadas"));
    corrButtons->addWidget(addBtn);
    corrButtons->addWidget(removeBtn);
    corrButtons->addStretch(1);
    corrLayout->addLayout(corrButtons);
    tabs->addTab(corrTab, QStringLiteral("Correcciones"));

    auto *buttons = new QDialogButtonBox(QDialogButtonBox::Ok | QDialogButtonBox::Cancel);
    buttons->button(QDialogButtonBox::Ok)->setText(QStringLiteral("Guardar"));
    buttons->button(QDialogButtonBox::Cancel)->setText(QStringLiteral("Cancelar"));
    layout->addWidget(buttons);

    connect(browseBtn, &QPushButton::clicked, this, &SettingsDialog::browseDictionary);
    connect(autoBtn, &QPushButton::clicked, this, &SettingsDialog::resetDictionary);
    connect(m_dictEdit, &QLineEdit::textChanged, this, &SettingsDialog::updateDictionaryStatus);
    connect(addBtn, &QPushButton::clicked, this, &SettingsDialog::addCorrection);
    connect(removeBtn, &QPushButton::clicked, this, &SettingsDialog::removeCorrections);
    connect(buttons, &QDialogButtonBox::accepted, this, &SettingsDialog::accept);
    connect(buttons, &QDialogButtonBox::rejected, this, &SettingsDialog::reject);

    updateDictionaryStatus();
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
    const int r = m_table->rowCount();
    m_table->insertRow(r);
    m_table->setItem(r, 0, new QTableWidgetItem(QString()));
    m_table->setItem(r, 1, new QTableWidgetItem(QString()));
    m_table->setCurrentCell(r, 0);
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
        if (r >= 0 && r < m_table->rowCount())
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

void SettingsDialog::accept()
{
    const QString custom = m_dictEdit->text().trimmed();
    if (!custom.isEmpty() && !AppPaths::isValidDictionary(custom)) {
        QMessageBox::warning(this, windowTitle(),
                             QStringLiteral("La carpeta de diccionario indicada no es válida (debe contener sys.dic, unk.dic y dicrc). Corrígela o pulsa «Automático»."));
        return;
    }

    m_settings.style = static_cast<RomanizationStyle>(m_style->currentIndex());
    m_settings.capitalization = static_cast<Capitalization>(m_cap->currentIndex());
    for (int i = 0; i < 6; ++i)
        m_settings.setConvertField(m_fieldIds[i], m_fieldChecks[i]->isChecked());
    m_settings.dictDir = custom;

    m_settings.mbContact = m_mbContact->text().trimmed();
    m_settings.mbAutoApply = m_mbAutoApply->isChecked();
    m_settings.mbDownloadCover = m_mbDownloadCover->isChecked();
    m_settings.mbWriteIds = m_mbWriteIds->isChecked();

    if (!Settings::saveCorrections(correctionsFromTable())) {
        QMessageBox::warning(this, windowTitle(),
                             QStringLiteral("No se pudieron guardar las correcciones en «%1».").arg(AppPaths::correctionsFile()));
    }
    QDialog::accept();
}
