#pragma once

#include <QHash>
#include <QMouseEvent>
#include <QPainter>
#include <QWidget>

#include <functional>

#include "ui/ListTools.h"
#include "app/I18n.h"

// Indice de letras junto a una lista ordenada, como en los reproductores de
// musica: al pulsar (o arrastrar sobre) una letra se salta a su primera fila.
// «#» son cifras y signos; «あ», lo que empieza en japones.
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

    // Letra bajo la que queda un texto en el orden de ListTools::lessThan.
    static QChar letterOf(const QString &text)
    {
        const QString folded = ListTools::fold(text.trimmed());
        if (folded.isEmpty())
            return QChar();
        const QChar first = folded.at(0);
        if (first >= QLatin1Char('a') && first <= QLatin1Char('z'))
            return first.toUpper();
        return first < QLatin1Char('a') ? QLatin1Char('#') : QChar(0x3042);
    }

    // De arriba abajo, en el mismo sentido que la lista.
    QString letters() const
    {
        QString all = QStringLiteral("#ABCDEFGHIJKLMNOPQRSTUVWXYZ") + QChar(0x3042);
        if (m_descending)
            std::reverse(all.begin(), all.end());
        return all;
    }
    void setDescending(bool descending)
    {
        m_descending = descending;
        update();
    }

    QRect letterRect(QChar letter) const
    {
        const QString all = letters();
        const int i = static_cast<int>(all.indexOf(letter));
        if (i < 0)
            return QRect();
        const int top = height() * i / static_cast<int>(all.size());
        const int bottom = height() * (i + 1) / static_cast<int>(all.size());
        return QRect(0, top, width(), bottom - top);
    }

    QSize sizeHint() const override { return QSize(fontMetrics().horizontalAdvance(QChar(0x3042)) + 8, 0); }
    QSize minimumSizeHint() const override { return sizeHint(); }

protected:
    void paintEvent(QPaintEvent *) override
    {
        const QHash<QChar, int> rows = m_rows();
        const QString all = letters();
        QPainter painter(this);
        // La letra encoge si no caben todas.
        QFont f = font();
        f.setPixelSize(qBound(7, height() / static_cast<int>(all.size()) - 1, fontInfo().pixelSize()));
        painter.setFont(f);
        for (QChar letter : all) {
            painter.setPen(palette().color(rows.contains(letter) ? QPalette::Active : QPalette::Disabled,
                                           QPalette::WindowText));
            painter.drawText(letterRect(letter), Qt::AlignCenter, QString(letter));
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
        const QString all = letters();
        if (height() <= 0)
            return;
        const int i = qBound(0, y * static_cast<int>(all.size()) / height(), static_cast<int>(all.size()) - 1);
        const int row = m_rows().value(all.at(i), -1);
        if (row >= 0)
            m_jump(row);
    }

    Rows m_rows;
    Jump m_jump;
    bool m_descending = false;
};
