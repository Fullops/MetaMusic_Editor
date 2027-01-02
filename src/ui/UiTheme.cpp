#include "ui/UiTheme.h"

#include <QAbstractButton>
#include <QApplication>
#include <QComboBox>
#include <QEvent>
#include <QFontDatabase>
#include <QFontInfo>
#include <QPalette>
#include <QStyle>
#include <QStyleFactory>
#include <QVariant>
#include <QWidget>

namespace {

QFont g_baseFont;
qreal g_basePointSize = 0.0;
int g_basePixelSize = 0;
bool g_usePixelSize = false;
bool g_fontReady = false;
int g_fontScale = 100;
int g_iconScale = 100;

class HandCursorFilter : public QObject {
public:
    explicit HandCursorFilter(QObject *parent = nullptr) : QObject(parent) {}

protected:
    static bool isInteractive(const QObject *obj)
    {
        return qobject_cast<const QAbstractButton *>(obj) || qobject_cast<const QComboBox *>(obj);
    }

    static void applyTo(QWidget *w)
    {
        if (!w || !isInteractive(w))
            return;
        if (w->isEnabled()) {
            if (w->cursor().shape() != Qt::PointingHandCursor)
                w->setCursor(Qt::PointingHandCursor);
        } else if (w->testAttribute(Qt::WA_SetCursor)) {
            w->unsetCursor();
        }
    }

    bool eventFilter(QObject *obj, QEvent *event) override
    {
        switch (event->type()) {
        case QEvent::Polish:
        case QEvent::EnabledChange:
        case QEvent::Show:
        case QEvent::Enter:
        case QEvent::HoverEnter:
        case QEvent::HoverMove:
        case QEvent::MouseMove:
            // Se reaplica en cada interaccion: algunos botones internos (como
            // la «x» de limpiar de QLineEdit) se crean tarde o devuelven su
            // cursor a flecha despues del polish.
            if (auto *w = qobject_cast<QWidget *>(obj))
                applyTo(w);
            break;
        case QEvent::ChildAdded:
            if (auto *ce = static_cast<QChildEvent *>(event)) {
                if (auto *w = qobject_cast<QWidget *>(ce->child()))
                    applyTo(w);
            }
            break;
        default:
            break;
        }
        return QObject::eventFilter(obj, event);
    }
};

void prepareBaseFont()
{
    if (g_fontReady)
        return;
    QFont font = QFontDatabase::systemFont(QFontDatabase::GeneralFont);
    QStringList families = font.families();
    if (families.isEmpty() && !font.family().isEmpty())
        families << font.family();
    const QStringList fallbacks = {
        QStringLiteral("Segoe UI"), QStringLiteral("Yu Gothic UI"), QStringLiteral("Meiryo"),
        QStringLiteral("MS Gothic"), QStringLiteral("Noto Sans CJK JP"),
        QStringLiteral("Noto Sans JP"), QStringLiteral("Noto Sans"), QStringLiteral("DejaVu Sans")
    };
    for (const QString &fallback : fallbacks) {
        if (!families.contains(fallback))
            families << fallback;
    }
    font.setFamilies(families);
    g_basePointSize = font.pointSizeF();
    if (g_basePointSize <= 0.0)
        g_basePointSize = QFontInfo(font).pointSizeF();
    g_basePixelSize = font.pixelSize();
    g_usePixelSize = (g_basePointSize <= 0.0 && g_basePixelSize > 0);
    if (g_basePointSize <= 0.0 && g_basePixelSize <= 0) {
        g_basePointSize = 10.0;
        g_usePixelSize = false;
    }
    g_baseFont = font;
    g_fontReady = true;
}

} // namespace

namespace UiTheme {

QColor accentColor()
{
    return QColor(0x25, 0x63, 0xEB); // azul con buen contraste sobre blanco
}

void install()
{
    if (!qApp)
        return;
    if (!qApp->property("_mmThemeInstalled").toBool()) {
        if (QStyle *fusion = QStyleFactory::create(QStringLiteral("Fusion")))
            QApplication::setStyle(fusion);
        qApp->setProperty("_mmThemeInstalled", true);
    }
    prepareBaseFont();
    if (!qApp->property("_mmHandCursorInstalled").toBool()) {
        qApp->installEventFilter(new HandCursorFilter(qApp));
        qApp->setProperty("_mmHandCursorInstalled", true);
    }
}

int clampFontScale(int value)
{
    return qBound(kFontScaleMin, value, kFontScaleMax);
}

int clampIconScale(int value)
{
    return qBound(kIconScaleMin, value, kIconScaleMax);
}

void applyAppearance(int fontScale, int iconScale)
{
    if (!qApp)
        return;
    install();
    g_fontScale = clampFontScale(fontScale);
    g_iconScale = clampIconScale(iconScale);

    QFont font = g_baseFont;
    if (g_usePixelSize)
        font.setPixelSize(qMax(1, qRound(g_basePixelSize * g_fontScale / 100.0)));
    else
        font.setPointSizeF(qMax(1.0, g_basePointSize * g_fontScale / 100.0));
    QApplication::setFont(font);

    // Paleta nueva a partir del estilo (Fusion) para que la seleccion de la
    // tabla y los indicadores de checkbox/radio usen el azul de acento.
    QPalette palette = QApplication::style()
                           ? QApplication::style()->standardPalette()
                           : QPalette();
    const QColor accent = accentColor();
    palette.setColor(QPalette::Highlight, accent);
    palette.setColor(QPalette::HighlightedText, QColor(Qt::white));
    palette.setColor(QPalette::Inactive, QPalette::Highlight, accent);
    palette.setColor(QPalette::Inactive, QPalette::HighlightedText, QColor(Qt::white));
    palette.setColor(QPalette::Link, accent);
    QApplication::setPalette(palette);

    // Texto secundario (ayudas y notas): legible en tema claro y oscuro.
    const bool dark = palette.color(QPalette::Window).lightness() < 128;
    const QString muted = dark ? QStringLiteral("#A8AFBA") : QStringLiteral("#4B5563");

    qApp->setStyleSheet(QStringLiteral(
        "QLabel[muted=\"true\"] { color: %1; }"
        "QToolBar#mainToolBar { spacing: 2px; padding: 4px 6px; }"
        "QToolBar#mainToolBar QToolButton { padding: 5px 7px; }"
        "QToolButton[accent=\"true\"] {"
        "  background-color: #2563EB; color: #FFFFFF;"
        "  border: 1px solid #1D4ED8; border-radius: 4px; font-weight: 600;"
        "}"
        "QToolButton[accent=\"true\"]:hover { background-color: #1D4ED8; }"
        "QToolButton[accent=\"true\"]:pressed { background-color: #1E40AF; }"
        "QToolButton[accent=\"true\"]:disabled {"
        "  background-color: transparent; border-color: palette(mid); color: %1;"
        "}"
        "QPushButton[accent=\"true\"] {"
        "  background-color: #2563EB; color: #FFFFFF;"
        "  border: 1px solid #1D4ED8; border-radius: 4px; padding: 5px 14px; font-weight: 600;"
        "}"
        "QPushButton[accent=\"true\"]:hover { background-color: #1D4ED8; }"
        "QPushButton[accent=\"true\"]:pressed { background-color: #1E40AF; }"
        "QPushButton[accent=\"true\"]:disabled { background-color: #93C5FD; border-color: #93C5FD; color: #F8FAFC; }").arg(muted));

    emit notifier()->appearanceChanged();
}

int fontScale()
{
    return g_fontScale;
}

int iconScale()
{
    return g_iconScale;
}

QFont baseFont()
{
    prepareBaseFont();
    return g_baseFont;
}

QString systemFontFamily()
{
    prepareBaseFont();
    const QStringList families = g_baseFont.families();
    return families.isEmpty() ? g_baseFont.family() : families.first();
}

QString primaryFontFamily()
{
    if (!qApp)
        return {};
    const QFont font = QApplication::font();
    const QStringList families = font.families();
    return families.isEmpty() ? font.family() : families.first();
}

QSize scaledCoverSize()
{
    const int side = qBound(160, qRound(220.0 * g_iconScale / 100.0), 320);
    return QSize(side, side);
}

void markPrimary(QWidget *button)
{
    if (!button)
        return;
    button->setProperty("accent", true);
    if (QStyle *style = button->style()) {
        style->unpolish(button);
        style->polish(button);
        button->update();
    }
}

Notifier *notifier()
{
    static Notifier instance;
    return &instance;
}

} // namespace UiTheme
