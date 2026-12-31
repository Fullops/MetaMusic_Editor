#include "ui/NormalizeDialog.h"

#include <QCheckBox>
#include <QComboBox>
#include <QDialogButtonBox>
#include <QHeaderView>
#include <QLabel>
#include <QPushButton>
#include <QTableWidget>
#include <QVBoxLayout>

#include "ui/UiTheme.h"

NormalizeDialog::NormalizeDialog(const QList<ArtistNormalizer::Group> &groups, QWidget *parent)
    : QDialog(parent), m_groups(groups)
{
    setWindowTitle(QStringLiteral("Normalizar artistas"));
    resize(760, 460);
    auto *layout = new QVBoxLayout(this);

    auto *hint = new QLabel(QStringLiteral(
        "Estos autores aparecen escritos de varias formas. Marca los que quieras unificar y elige (o escribe) "
        "cómo deben quedar. Las filas sin marcar no se tocan."));
    hint->setWordWrap(true);
    layout->addWidget(hint);

    m_table = new QTableWidget(static_cast<int>(groups.size()), 2);
    m_table->setObjectName(QStringLiteral("normalizeTable"));
    m_table->setHorizontalHeaderLabels({ QStringLiteral("Formas encontradas (veces)"), QStringLiteral("Usar") });
    m_table->horizontalHeader()->setSectionResizeMode(QHeaderView::Stretch);
    m_table->verticalHeader()->setVisible(false);
    m_table->setSelectionMode(QAbstractItemView::NoSelection);
    m_table->setWordWrap(true);

    for (int row = 0; row < groups.size(); ++row) {
        const ArtistNormalizer::Group &g = groups.at(row);
        QStringList found;
        auto *combo = new QComboBox;
        combo->setEditable(true);
        combo->setInsertPolicy(QComboBox::NoInsert);
        if (g.preferred)
            combo->addItem(g.proposed);
        for (const ArtistNormalizer::Variant &v : g.variants) {
            found << QStringLiteral("%1 (%2)").arg(v.text).arg(v.count);
            if (combo->findText(v.text, Qt::MatchExactly | Qt::MatchCaseSensitive) < 0)
                combo->addItem(v.text);
        }
        combo->setCurrentText(g.proposed.isEmpty() ? g.variants.first().text : g.proposed);

        auto *item = new QTableWidgetItem(found.join(QStringLiteral(" · ")));
        item->setFlags(Qt::ItemIsEnabled | Qt::ItemIsUserCheckable);
        // Con empate no se decide por el usuario: la fila empieza sin marcar.
        item->setCheckState(g.proposed.isEmpty() ? Qt::Unchecked : Qt::Checked);
        item->setToolTip(found.join(QLatin1Char('\n')));
        m_table->setItem(row, 0, item);
        m_table->setCellWidget(row, 1, combo);
        connect(combo, &QComboBox::currentTextChanged, combo, [item]() { item->setCheckState(Qt::Checked); });
        connect(combo, &QComboBox::activated, this, [item]() { item->setCheckState(Qt::Checked); });
    }
    m_table->resizeRowsToContents();
    layout->addWidget(m_table, 1);

    m_remember = new QCheckBox(QStringLiteral("Recordar las formas elegidas (se editan en Ajustes → Nombres)"));
    m_remember->setObjectName(QStringLiteral("rememberNamesCheck"));
    m_remember->setChecked(true);
    layout->addWidget(m_remember);

    auto *buttons = new QDialogButtonBox(QDialogButtonBox::Ok | QDialogButtonBox::Cancel);
    buttons->button(QDialogButtonBox::Ok)->setText(QStringLiteral("Aplicar"));
    buttons->button(QDialogButtonBox::Cancel)->setText(QStringLiteral("Cancelar"));
    UiTheme::markPrimary(buttons->button(QDialogButtonBox::Ok));
    connect(buttons, &QDialogButtonBox::accepted, this, &QDialog::accept);
    connect(buttons, &QDialogButtonBox::rejected, this, &QDialog::reject);
    layout->addWidget(buttons);
}

QString NormalizeDialog::chosen(int row) const
{
    if (m_table->item(row, 0)->checkState() != Qt::Checked)
        return QString();
    return static_cast<QComboBox *>(m_table->cellWidget(row, 1))->currentText().trimmed();
}

QHash<QString, QString> NormalizeDialog::replacements() const
{
    QHash<QString, QString> map;
    for (int row = 0; row < m_groups.size(); ++row) {
        const QString name = chosen(row);
        if (name.isEmpty())
            continue;
        for (const ArtistNormalizer::Variant &v : m_groups.at(row).variants) {
            if (v.text != name)
                map.insert(v.text, name);
        }
    }
    return map;
}

QStringList NormalizeDialog::chosenNames() const
{
    QStringList names;
    for (int row = 0; row < m_groups.size(); ++row) {
        const QString name = chosen(row);
        if (!name.isEmpty())
            names << name;
    }
    return names;
}

bool NormalizeDialog::rememberChoices() const
{
    return m_remember->isChecked();
}
