#pragma once

#include <QDialog>
#include <QHash>
#include <QStringList>

#include "core/ArtistNormalizer.h"

class QCheckBox;
class QTableWidget;

// Muestra los autores escritos de varias formas y pregunta cual usar.
class NormalizeDialog : public QDialog {
    Q_OBJECT
public:
    explicit NormalizeDialog(const QList<ArtistNormalizer::Group> &groups, QWidget *parent = nullptr);

    QHash<QString, QString> replacements() const; // forma actual -> elegida
    QStringList chosenNames() const;              // formas elegidas en las filas marcadas
    bool rememberChoices() const;

private:
    QString chosen(int row) const; // vacio si la fila no esta marcada

    QList<ArtistNormalizer::Group> m_groups;
    QTableWidget *m_table = nullptr;
    QCheckBox *m_remember = nullptr;
};
