#pragma once

#include <QLabel>
#include <QPainter>

// La portada del editor. El borde discontinuo se dibuja aqui, de un solo trazo:
// con hojas de estilo, Qt pinta por separado lados y esquinas (a ratos se ve
// continuo) y ademas lo hereda el boton del lapiz.
class CoverLabel : public QLabel {
public:
    using QLabel::QLabel;

    void setOutlined(bool outlined)
    {
        m_outlined = outlined;
        update();
    }
    bool isOutlined() const { return m_outlined; }

protected:
    void paintEvent(QPaintEvent *event) override
    {
        QLabel::paintEvent(event);
        if (!m_outlined)
            return;
        QPainter painter(this);
        painter.setRenderHint(QPainter::Antialiasing);
        QPen pen(QColor(0x80, 0x80, 0x80), 1.2, Qt::CustomDashLine, Qt::FlatCap);
        pen.setDashPattern({ 4, 3 });
        painter.setPen(pen);
        painter.drawRoundedRect(QRectF(rect()).adjusted(1, 1, -1, -1), 12, 12);
    }

private:
    bool m_outlined = false;
};
