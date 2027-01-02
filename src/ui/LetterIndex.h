#pragma once

#include <QAbstractItemView>
#include <QHash>
#include <QMouseEvent>
#include <QPainter>
#include <QScrollBar>
#include <QWidget>

#include <algorithm>
#include <functional>

#include "ui/ListTools.h"
#include "app/I18n.h"

// Indice de letras junto a una lista ordenada, como en los reproductores de
// musica: al pulsar (o arrastrar sobre) una letra se salta a su primera fila, y
// se marca la letra en la que se esta. «#» son cifras y signos; las demas
// escrituras tienen cada una la suya (ver letterOf).
class LetterIndex : public QWidget {
public:
    // Primera fila visible de cada letra.
    using Rows = std::function<QHash<QChar, int>()>;
    using Jump = std::function<void(int row)>;

    LetterIndex(Rows rows, Jump jump, QWidget *parent = nullptr)
        : QWidget(parent), m_rows(std::move(rows)), m_jump(std::move(jump))
    {
        setSizePolicy(QSizePolicy::Fixed, QSizePolicy::Expanding);
        setCursor(Qt::PointingHandCursor);
        setAccessibleName(I18n::t("Índice alfabético"));
    }

    // Letra de un texto: A-Z sin acentos, kana «あ», kanji «漢», coreano «한»,
    // cirilico «Я», griego «Ω»... y «…» para las demas escrituras.
    static QChar letterOf(const QString &text)
    {
        const QString folded = ListTools::fold(text.trimmed());
        if (folded.isEmpty())
            return QChar();
        const char32_t first = folded.toUcs4().first();
        if (!QChar::isLetter(first))
            return QLatin1Char('#');
        if (first >= U'a' && first <= U'z')
            return QChar(first).toUpper();
        switch (QChar::script(first)) {
        case QChar::Script_Hiragana:
        case QChar::Script_Katakana: return QChar(0x3042); // あ
        case QChar::Script_Han:      return QChar(0x6F22); // 漢
        case QChar::Script_Hangul:   return QChar(0xD55C); // 한
        case QChar::Script_Cyrillic: return QChar(0x042F); // Я
        case QChar::Script_Greek:    return QChar(0x03A9); // Ω
        case QChar::Script_Arabic:   return QChar(0x0639); // ع
        case QChar::Script_Hebrew:   return QChar(0x05D0); // א
        case QChar::Script_Thai:     return QChar(0x0E01); // ก
        default: break;
        }
        // Letras latinas que no se descomponen en una letra y un acento.
        switch (first) {
        case U'æ': return QLatin1Char('A');
        case U'đ': case U'ð': return QLatin1Char('D');
        case U'ł': return QLatin1Char('L');
        case U'ø': case U'œ': return QLatin1Char('O');
        case U'þ': return QLatin1Char('T');
        default: return QChar(0x2026); // …
        }
    }

    // Marca la letra por la que va el desplazamiento: la de la fila de arriba
    // (al llegar al final, la de la ultima), este o no seleccionada. column()
    // es la columna por la que se ordena (-1: ninguna).
    void follow(QAbstractItemView *view, std::function<int()> column)
    {
        m_view = view;
        m_column = std::move(column);
        // La letra pulsada se mantiene hasta que la lista se mueva o cambie: cerca
        // del final no siempre puede quedar arriba.
        const auto reset = [this]() {
            m_clicked = QChar();
            update();
        };
        connect(view->verticalScrollBar(), &QScrollBar::valueChanged, this, reset);
        connect(view->model(), &QAbstractItemModel::layoutChanged, this, reset);
        connect(view->model(), &QAbstractItemModel::modelReset, this, reset);
        connect(view->model(), &QAbstractItemModel::rowsRemoved, this, reset);
    }
    QChar currentLetter() const
    {
        if (!m_view)
            return QChar();
        const int column = m_column();
        if (column < 0)
            return QChar();
        if (!m_clicked.isNull())
            return m_clicked;
        const QScrollBar *bar = m_view->verticalScrollBar();
        const bool atEnd = bar->maximum() > 0 && bar->value() == bar->maximum();
        QModelIndex index = m_view->indexAt(QPoint(4, atEnd ? m_view->viewport()->height() - 4 : 4));
        if (!index.isValid())
            index = m_view->indexAt(QPoint(4, 4));
        if (!index.isValid())
            return QChar();
        return letterOf(index.sibling(index.row(), column).data().toString());
    }

    // De arriba abajo, en el mismo sentido que la lista: siempre el abecedario;
    // las otras escrituras, solo si estan y donde las deja el orden.
    QString letters() const { return letters(m_rows()); }
    void setDescending(bool descending)
    {
        m_descending = descending;
        update();
    }

    QRect letterRect(QChar letter) const { return letterRect(letters(), letter); }

    QSize sizeHint() const override { return QSize(fontMetrics().horizontalAdvance(QChar(0x3042)) + 8, 0); }
    QSize minimumSizeHint() const override { return sizeHint(); }

protected:
    void paintEvent(QPaintEvent *) override
    {
        const QHash<QChar, int> rows = m_rows();
        const QString all = letters(rows);
        QPainter painter(this);
        // La letra encoge si no caben todas.
        QFont f = font();
        f.setPixelSize(qBound(7, height() / static_cast<int>(all.size()) - 1, fontInfo().pixelSize()));
        painter.setFont(f);
        const QChar current = currentLetter();
        for (QChar letter : all) {
            painter.setPen(palette().color(rows.contains(letter) ? QPalette::Active : QPalette::Disabled,
                                           QPalette::WindowText));
            if (letter == current) {
                const QRect cell = letterRect(all, letter);
                const int side = qMin(width() - 2, qMax(cell.height(), f.pixelSize() + 4));
                QRect mark(0, 0, side, side);
                mark.moveCenter(cell.center());
                painter.setRenderHint(QPainter::Antialiasing);
                painter.setPen(Qt::NoPen);
                painter.setBrush(palette().color(QPalette::Highlight));
                painter.drawRoundedRect(mark, 4, 4);
                painter.setPen(palette().color(QPalette::HighlightedText));
            }
            painter.drawText(letterRect(all, letter), Qt::AlignCenter, QString(letter));
        }
    }
    void mousePressEvent(QMouseEvent *event) override { jumpAt(event->position().toPoint().y()); }
    void mouseMoveEvent(QMouseEvent *event) override
    {
        if (event->buttons() & Qt::LeftButton)
            jumpAt(event->position().toPoint().y());
    }

private:
    void jumpAt(int y)
    {
        const QHash<QChar, int> rows = m_rows();
        const QString all = letters(rows);
        if (height() <= 0)
            return;
        const int i = qBound(0, y * static_cast<int>(all.size()) / height(), static_cast<int>(all.size()) - 1);
        const int row = rows.value(all.at(i), -1);
        if (row >= 0) {
            m_jump(row);
            m_clicked = all.at(i);
            update();
        }
    }

    QString letters(const QHash<QChar, int> &rows) const
    {
        QString latin = QStringLiteral("#ABCDEFGHIJKLMNOPQRSTUVWXYZ");
        QString others;
        for (auto it = rows.cbegin(); it != rows.cend(); ++it) {
            if (!latin.contains(it.key()))
                others += it.key();
        }
        std::sort(others.begin(), others.end(),
                  [&rows](QChar a, QChar b) { return rows.value(a) < rows.value(b); });
        if (!m_descending)
            return latin + others;
        std::reverse(latin.begin(), latin.end());
        return others + latin;
    }

    QRect letterRect(const QString &all, QChar letter) const
    {
        const int i = static_cast<int>(all.indexOf(letter));
        if (i < 0)
            return QRect();
        const int top = height() * i / static_cast<int>(all.size());
        const int bottom = height() * (i + 1) / static_cast<int>(all.size());
        return QRect(0, top, width(), bottom - top);
    }

    Rows m_rows;
    Jump m_jump;
    QAbstractItemView *m_view = nullptr;
    std::function<int()> m_column;
    QChar m_clicked;
    bool m_descending = false;
};
