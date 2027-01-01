#pragma once

#include <QDialog>
#include <QLineEdit>
#include <QScreen>
#include <QString>
#include <QStyledItemDelegate>

// Utilidades comunes de las listas (buscador, orden y celdas editables) y de
// las ventanas en pantallas con escala alta.
namespace ListTools {

// Texto para buscar y ordenar: sin mayusculas ni acentos ("Shōjo" = "shojo").
// Los dakuten japoneses no son acentos latinos y se conservan.
inline QString fold(const QString &text)
{
    QString out;
    const QString decomposed = text.normalized(QString::NormalizationForm_KD);
    for (const QChar c : decomposed) {
        if (c.unicode() < 0x0300 || c.unicode() > 0x036F)
            out += c;
    }
    return out.toCaseFolded();
}

inline bool matches(const QString &text, const QString &query)
{
    return fold(text).contains(fold(query.trimmed()));
}

// A-Z (o Z-A); los textos vacios (filas recien anadidas) quedan al final.
inline bool lessThan(const QString &a, const QString &b, bool descending)
{
    const QString x = fold(a.trimmed());
    const QString y = fold(b.trimmed());
    if (x.isEmpty() || y.isEmpty())
        return !x.isEmpty() && y.isEmpty();
    return descending ? y < x : x < y;
}

// Alto de fila en el que cabe entero el campo de edicion.
inline int editorHeight() { return QLineEdit().sizeHint().height() + 4; }

class RowDelegate : public QStyledItemDelegate {
public:
    using QStyledItemDelegate::QStyledItemDelegate;
    QSize sizeHint(const QStyleOptionViewItem &option, const QModelIndex &index) const override
    {
        QSize size = QStyledItemDelegate::sizeHint(option, index);
        size.setHeight(qMax(size.height(), editorHeight()));
        return size;
    }
};

// Lleva el foco al buscador, con lo escrito marcado para reemplazarlo.
inline void focusSearch(QLineEdit *search)
{
    search->setFocus(Qt::ShortcutFocusReason);
    search->selectAll();
}

// Limita el tamano de la ventana a lo que cabe en la pantalla.
inline void fitToScreen(QDialog *dialog, int width, int height)
{
    if (const QScreen *screen = dialog->screen()) {
        const QSize available = screen->availableGeometry().size() - QSize(40, 80);
        width = qMin(width, available.width());
        height = qMin(height, available.height());
    }
    dialog->resize(width, height);
}

} // namespace ListTools
