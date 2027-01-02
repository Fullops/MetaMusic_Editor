#include "ui/UiIcons.h"

#include <QApplication>
#include <QIconEngine>
#include <QPainter>
#include <QPainterPath>
#include <QPalette>
#include <QPixmap>

namespace {

using UiIcons::Glyph;

// Trazos en una cuadricula de 24 x 24.
QPainterPath glyphPath(Glyph glyph)
{
    QPainterPath p;
    const auto line = [&p](qreal x1, qreal y1, qreal x2, qreal y2) {
        p.moveTo(x1, y1);
        p.lineTo(x2, y2);
    };
    const auto poly = [&p](std::initializer_list<QPointF> points) {
        bool first = true;
        for (const QPointF &pt : points) {
            if (first)
                p.moveTo(pt);
            else
                p.lineTo(pt);
            first = false;
        }
    };

    switch (glyph) {
    case Glyph::AddFiles:
        poly({ { 13, 3 }, { 6, 3 }, { 6, 21 }, { 18, 21 }, { 18, 8 }, { 13, 3 }, { 13, 8 }, { 18, 8 } });
        line(12, 11.5, 12, 17.5);
        line(9, 14.5, 15, 14.5);
        break;
    case Glyph::AddFolder:
        poly({ { 3, 19 }, { 3, 5 }, { 9, 5 }, { 11, 7.5 }, { 21, 7.5 }, { 21, 19 }, { 3, 19 } });
        line(12, 10.5, 12, 16.5);
        line(9, 13.5, 15, 13.5);
        break;
    case Glyph::Detect:
        p.addEllipse(QPointF(10.5, 10.5), 6.5, 6.5);
        line(15.5, 15.5, 21, 21);
        break;
    case Glyph::Romaji:
        // Una «A» y una flecha hacia ella.
        poly({ { 12.5, 20 }, { 17, 8 }, { 21.5, 20 } });
        line(14.2, 16, 19.8, 16);
        line(3, 7, 11, 7);
        poly({ { 8, 4 }, { 11, 7 }, { 8, 10 } });
        break;
    case Glyph::Normalize:
        p.addEllipse(QPointF(9, 8), 3.5, 3.5);
        p.moveTo(3, 20);
        p.cubicTo(3, 13, 15, 13, 15, 20);
        p.moveTo(15.5, 4.8);
        p.cubicTo(19.5, 5.5, 19.5, 10.5, 15.5, 11.2);
        p.moveTo(18, 15);
        p.cubicTo(20, 16, 21, 17.5, 21, 20);
        break;
    case Glyph::MusicBrainz:
        p.addEllipse(QPointF(12, 6), 8, 3);
        p.moveTo(4, 6);
        p.lineTo(4, 18);
        p.cubicTo(4, 22, 20, 22, 20, 18);
        p.lineTo(20, 6);
        p.moveTo(4, 12);
        p.cubicTo(4, 16, 20, 16, 20, 12);
        break;
    case Glyph::ConvertFormat:
        line(4, 8, 19, 8);
        poly({ { 15, 4 }, { 19, 8 }, { 15, 12 } });
        line(20, 16, 5, 16);
        poly({ { 9, 12 }, { 5, 16 }, { 9, 20 } });
        break;
    case Glyph::Undo:
        poly({ { 9, 4 }, { 4, 9 }, { 9, 14 } });
        p.moveTo(4, 9);
        p.lineTo(14, 9);
        p.cubicTo(22, 9, 22, 20, 14, 20);
        p.lineTo(11, 20);
        break;
    case Glyph::Save:
        poly({ { 4, 4 }, { 16, 4 }, { 20, 8 }, { 20, 20 }, { 4, 20 }, { 4, 4 } });
        poly({ { 8, 4 }, { 8, 9 }, { 15, 9 }, { 15, 4 } });
        poly({ { 8, 20 }, { 8, 13 }, { 16, 13 }, { 16, 20 } });
        break;
    case Glyph::Settings:
        // Engranaje.
        p.addEllipse(QPointF(12, 12), 3.2, 3.2);
        p.addEllipse(QPointF(12, 12), 7.2, 7.2);
        line(12, 2.5, 12, 4.8);
        line(12, 19.2, 12, 21.5);
        line(2.5, 12, 4.8, 12);
        line(19.2, 12, 21.5, 12);
        line(5.3, 5.3, 6.9, 6.9);
        line(17.1, 17.1, 18.7, 18.7);
        line(5.3, 18.7, 6.9, 17.1);
        line(17.1, 6.9, 18.7, 5.3);
        break;
    case Glyph::Plus:
        line(12, 5, 12, 19);
        line(5, 12, 19, 12);
        break;
    case Glyph::Search:
        p.addEllipse(QPointF(10.5, 10.5), 6.5, 6.5);
        line(15.5, 15.5, 20, 20);
        break;
    case Glyph::Music:
        p.addEllipse(QPointF(7, 17.5), 3, 3);
        p.addEllipse(QPointF(17, 15.5), 3, 3);
        poly({ { 10, 17.5 }, { 10, 5 }, { 20, 3 }, { 20, 15.5 } });
        line(10, 9, 20, 7);
        break;
    case Glyph::PhotoAdd:
        poly({ { 13, 4 }, { 4, 4 }, { 4, 20 }, { 20, 20 }, { 20, 11 } });
        poly({ { 4, 17 }, { 9, 12 }, { 17, 20 } });
        line(18, 3, 18, 9);
        line(15, 6, 21, 6);
        break;
    case Glyph::Edit:
        // Lapiz.
        poly({ { 4, 20 }, { 5, 15.5 }, { 16, 4.5 }, { 19.5, 8 }, { 8.5, 19 }, { 4, 20 } });
        line(14, 6.5, 17.5, 10);
        break;
    case Glyph::ChevronUp:
        poly({ { 5, 15 }, { 12, 8 }, { 19, 15 } });
        break;
    case Glyph::ChevronDown:
        poly({ { 5, 9 }, { 12, 16 }, { 19, 9 } });
        break;
    case Glyph::Sort:
        line(4, 7, 20, 7);
        line(4, 12, 15, 12);
        line(4, 17, 10, 17);
        break;
    }
    return p;
}

class GlyphEngine : public QIconEngine {
public:
    GlyphEngine(Glyph glyph, const QColor &color) : m_glyph(glyph), m_color(color) {}

    void paint(QPainter *painter, const QRect &rect, QIcon::Mode mode, QIcon::State) override
    {
        const QPalette palette = QApplication::palette();
        QColor color = m_color.isValid() ? m_color : palette.color(QPalette::Active, QPalette::ButtonText);
        if (mode == QIcon::Disabled)
            color = palette.color(QPalette::Disabled, QPalette::ButtonText);

        const qreal side = qMin(rect.width(), rect.height());
        painter->save();
        painter->setRenderHint(QPainter::Antialiasing);
        painter->translate(rect.x() + (rect.width() - side) / 2.0, rect.y() + (rect.height() - side) / 2.0);
        painter->scale(side / 24.0, side / 24.0);
        painter->setPen(QPen(color, 1.8, Qt::SolidLine, Qt::RoundCap, Qt::RoundJoin));
        painter->setBrush(Qt::NoBrush);
        painter->drawPath(glyphPath(m_glyph));
        painter->restore();
    }

    QPixmap pixmap(const QSize &size, QIcon::Mode mode, QIcon::State state) override
    {
        QPixmap pm(size);
        pm.fill(Qt::transparent);
        QPainter painter(&pm);
        paint(&painter, QRect(QPoint(0, 0), size), mode, state);
        return pm;
    }

    QIconEngine *clone() const override { return new GlyphEngine(m_glyph, m_color); }

private:
    Glyph m_glyph;
    QColor m_color;
};

} // namespace

namespace UiIcons {

QIcon icon(Glyph glyph, const QColor &color)
{
    return QIcon(new GlyphEngine(glyph, color));
}

} // namespace UiIcons
