#include "ui/UiTheme.h"

#include <QMessageBox>
#include <QHash>
#include "app/I18n.h"
#include <QMenu>
#include <QTranslator>
#include <QAbstractButton>
#include <QApplication>
#include <QComboBox>
#include <QEvent>
#include <QFontDatabase>
#include <QFontInfo>
#include <QGuiApplication>
#include <QStyleHints>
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
        // Los menus (tambien el de clic derecho) llevan esquinas redondeadas,
        // que piden fondo transparente, y la letra normal aunque salgan de un
        // campo con letra grande.
        if (event->type() == QEvent::Polish) {
            if (auto *menu = qobject_cast<QMenu *>(obj)) {
                menu->setWindowFlag(Qt::FramelessWindowHint);
                menu->setWindowFlag(Qt::NoDropShadowWindowHint);
                menu->setAttribute(Qt::WA_TranslucentBackground);
                menu->setFont(QApplication::font());
            }
        }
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

QColor accentTextColor()
{
    const bool dark = QApplication::palette().color(QPalette::Window).lightness() < 128;
    return dark ? QColor(0x7D, 0xB3, 0xF5) : QColor(0x1D, 0x4E, 0xD8);
}

// Textos que pone el propio Qt (menu de copiar y pegar, botones de los
// dialogos): pasan por los mismos CSV que el resto, sin depender de que el
// equipo o el paquete traigan las traducciones de Qt.
class QtStandardTexts : public QTranslator {
public:
    using QTranslator::QTranslator;
    bool isEmpty() const override { return false; }
    QString translate(const char *context, const char *source, const char *, int) const override
    {
        static const QHash<QByteArray, const char *> texts = {
            { "&Undo", I18n::mark("&Deshacer") },
            { "&Redo", I18n::mark("&Rehacer") },
            { "Cu&t", I18n::mark("Cor&tar") },
            { "&Copy", I18n::mark("&Copiar") },
            { "&Paste", I18n::mark("&Pegar") },
            { "Delete", I18n::mark("Eliminar") },
            { "Select All", I18n::mark("Seleccionar todo") },
            { "&Select All", I18n::mark("&Seleccionar todo") },
            { "Copy &Link Location", I18n::mark("Copiar &enlace") },
            { "&Step up", I18n::mark("&Aumentar") },
            { "Step &down", I18n::mark("Dis&minuir") },
            { "OK", I18n::mark("Aceptar") },
            { "Cancel", I18n::mark("Cancelar") },
            { "Close", I18n::mark("Cerrar") },
            { "Save", I18n::mark("Guardar") },
            { "Save All", I18n::mark("Guardar todo") },
            { "Open", I18n::mark("Abrir") },
            { "&Yes", I18n::mark("&Sí") },
            { "Yes to &All", I18n::mark("Sí a &todo") },
            { "&No", I18n::mark("&No") },
            { "N&o to All", I18n::mark("N&o a todo") },
            { "Abort", I18n::mark("Interrumpir") },
            { "Retry", I18n::mark("Reintentar") },
            { "Ignore", I18n::mark("Ignorar") },
            { "Discard", I18n::mark("Descartar") },
            { "Help", I18n::mark("Ayuda") },
            { "Apply", I18n::mark("Aplicar") },
            { "Reset", I18n::mark("Restablecer") },
            { "Restore Defaults", I18n::mark("Restaurar valores") }
        };
        static const QList<QByteArray> contexts = { "QLineEdit", "QWidgetTextControl",
                                                    "QAbstractSpinBox", "QPlatformTheme" };
        const char *spanish = contexts.contains(context) ? texts.value(source) : nullptr;
        return spanish ? I18n::t(spanish) : QString();
    }
};

// Los avisos con un solo boton (Acerca de, errores, informacion) lo muestran en
// azul, como la accion principal de los demas dialogos.
class SingleButtonFilter : public QObject {
public:
    using QObject::QObject;

    bool eventFilter(QObject *watched, QEvent *event) override
    {
        if (event->type() == QEvent::Show) {
            if (auto *box = qobject_cast<QMessageBox *>(watched)) {
                const auto buttons = box->buttons();
                if (buttons.size() == 1)
                    markPrimary(buttons.first());
            }
        }
        return false;
    }
};

void install()
{
    static bool translated = false;
    if (!translated) {
        translated = QApplication::installTranslator(new QtStandardTexts(qApp));
    }
    if (!qApp)
        return;
    if (!qApp->property("_mmThemeInstalled").toBool()) {
        if (QStyle *fusion = QStyleFactory::create(QStringLiteral("Fusion")))
            QApplication::setStyle(fusion);
        qApp->setProperty("_mmThemeInstalled", true);
    }
    prepareBaseFont();
#if QT_VERSION >= QT_VERSION_CHECK(6, 5, 0)
    // Al cambiar el sistema entre claro y oscuro se rehacen paleta y estilos.
    // En cola, para que Qt ya haya cambiado su propia paleta.
    if (!qApp->property("_mmSchemeConnected").toBool()) {
        QObject::connect(QGuiApplication::styleHints(), &QStyleHints::colorSchemeChanged, qApp,
                         [] { applyAppearance(g_fontScale, g_iconScale); }, Qt::QueuedConnection);
        qApp->setProperty("_mmSchemeConnected", true);
    }
#endif
    if (!qApp->property("_mmHandCursorInstalled").toBool()) {
        qApp->installEventFilter(new HandCursorFilter(qApp));
        qApp->installEventFilter(new SingleButtonFilter(qApp));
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

    const QString line = dark ? QStringLiteral("#4A4A4A") : QStringLiteral("#C9CDD3");
    const QString tint = dark ? QStringLiteral("#1E2D42") : QStringLiteral("#DBEAFE");
    const QString link = accentTextColor().name();

    const QString shapes = QStringLiteral(
        // La barra usa la misma pildora que los filtros de la lista.
        "QToolBar#mainToolBar QToolButton { border: 1px solid %1; border-radius: 13px;"
        "  padding: 4px 3px; margin: 0 3px; background: transparent; }"
        "QToolBar#mainToolBar QToolButton:hover { background-color: rgba(128,128,128,0.15); }"
        "QToolBar#mainToolBar QToolButton:pressed { background-color: rgba(128,128,128,0.28); }"
        "QToolBar#mainToolBar QToolButton[accent=\"true\"] { border-color: transparent;"
        "  background-color: %3; padding-right: 20px; }"
        // La flecha de «Romaji», separada del borde de la pildora.
        "QToolBar#mainToolBar QToolButton[accent=\"true\"]::menu-button { border: none;"
        "  background: transparent; width: 16px; subcontrol-origin: border;"
        "  subcontrol-position: center right; right: 6px; }"
        "QToolButton#addButton::menu-indicator { image: none; }"
        // Menus: misma caja redondeada y mismo tinte que la lista.
        "QMenu { background-color: %4; border: 1px solid %1; border-radius: 10px; padding: 4px; }"
        "QMenu::item { padding: 6px 24px 6px 26px; border-radius: 6px; background: transparent; }"
        "QMenu::item:selected { background-color: rgba(59,130,246,0.22); }"
        "QMenu::item:disabled { color: %5; background: transparent; }"
        "QMenu::separator { height: 1px; background: %1; margin: 4px 8px; }"
        "QMenu::icon, QMenu::indicator { left: 7px; }"
        "QToolButton[chip=\"true\"] { border: 1px solid %1; border-radius: 11px; padding: 3px 10px; }"
        // «Ordenar» es una pildora mas, sin la flecha de menu.
        "QToolButton#sortButton::menu-indicator { image: none; }"
        "QToolButton#sortButton { padding: 3px 3px; }"
        "QToolButton#sortButton:hover { background-color: rgba(128,128,128,0.15); }"
        "QToolButton[chip=\"true\"]:checked { background-color: rgba(128,128,128,0.22); border-color: transparent; }"
        "QLineEdit#trackSearch { border: 1px solid %1; border-radius: 8px; padding: 6px 4px; }"
        "QLineEdit#trackSearch:focus { border-color: #3B82F6; }"
        "TrackEditorWidget QLineEdit { border: 1px solid %1; border-radius: 8px; padding: 5px 8px; }"
        "TrackEditorWidget QLineEdit:focus { border-color: #3B82F6; }"
        "TrackEditorWidget QPlainTextEdit { border: 1px solid %1; border-radius: 8px; padding: 2px; }"
        "TrackEditorWidget QPlainTextEdit:focus { border-color: #3B82F6; }"
        "QFrame#numberBox { border: 1px solid %1; border-radius: 8px; }"
        // Botones al pie de los dialogos: misma forma que el resto de la app.
        "QDialogButtonBox QPushButton { border: 1px solid %1; border-radius: 8px;"
        "  padding: 5px 14px; min-width: 76px; background: transparent; }"
        "QDialogButtonBox QPushButton:hover { background-color: rgba(128,128,128,0.15); }"
        "QDialogButtonBox QPushButton:focus { border-color: #3B82F6; }"
        "QMessageBox#unsavedDialog QLabel#qt_msgbox_label { font-weight: 600; min-width: 340px; }"
        "QFrame#numberDivider { background-color: %1; border: none; }"
        "TrackEditorWidget QLineEdit[header=\"true\"] { border-color: transparent; background: transparent; padding: 1px 6px; }"
        "TrackEditorWidget QLineEdit[header=\"true\"]:hover { border-color: %1; }"
        "TrackEditorWidget QLineEdit[header=\"true\"]:focus { border-color: #3B82F6; }"
        "QToolButton#coverEdit { background-color: rgba(0,0,0,0.6); border: none; border-radius: 8px; }"
        "QToolButton#coverEdit:hover { background-color: #2563EB; }"
        "QToolButton#coverEdit::menu-indicator { image: none; }"
        "TrackEditorWidget QToolButton[stepper=\"true\"] { border: none; background: transparent;"
        "  padding: 0; border-radius: 3px; }"
        "TrackEditorWidget QToolButton[stepper=\"true\"]:hover { background-color: rgba(128,128,128,0.2); }"
        "TrackEditorWidget QFrame#numberBox QSpinBox { border: none; background: transparent; padding: 4px 0; }"
        "TrackEditorWidget QToolButton[objectName=\"convertButton\"] { color: %2; border: none; }"
        "TrackEditorWidget QPushButton[link=\"true\"] { border: none; background: transparent; color: %2; padding: 2px 0; }"
        "TrackEditorWidget QPushButton[link=\"true\"]:disabled { color: %1; }"
        "QListWidget#settingsMenu { border: none; border-right: 1px solid %1; background: transparent; outline: 0; }"
        "QListWidget#settingsMenu::item { padding: 7px 10px; margin: 1px 6px 1px 0; border-radius: 8px; }"
        "QListWidget#settingsMenu::item:hover { background-color: rgba(128,128,128,0.15); }"
        "QListWidget#settingsMenu::item:selected { background-color: rgba(59,130,246,0.22); color: %2; }"
        "QTabWidget#editorTabs::pane { border: none; border-top: 1px solid %1; }"
        "QTabWidget#editorTabs QTabBar::tab { background: transparent; border: none;"
        "  border-bottom: 2px solid transparent; padding: 6px 2px; margin-right: 18px; }"
        "QTabWidget#editorTabs QTabBar::tab:selected { border-bottom-color: #3B82F6; font-weight: 600; }")
        .arg(line, link, tint, palette.color(QPalette::Base).name(),
             palette.color(QPalette::Disabled, QPalette::Text).name());

    qApp->setStyleSheet(QStringLiteral(
        "QLabel[muted=\"true\"] { color: %1; }"
        "QToolBar#mainToolBar { spacing: 0; padding: 6px 7px; }"
        "QToolButton[accent=\"true\"] {"
        "  background-color: %2; color: %3; border: none; border-radius: 8px; font-weight: 600;"
        "  padding-right: 20px;"
        "}"
        "QToolButton[accent=\"true\"]::menu-button { border: none; width: 18px; }"
        "QToolButton[accent=\"true\"]:disabled { background-color: transparent; color: %1; }"
        "QPushButton[accent=\"true\"] {"
        "  background-color: #2563EB; color: #FFFFFF;"
        "  border: 1px solid #1D4ED8; border-radius: 8px; padding: 5px 14px; font-weight: 600;"
        "}"
        "QPushButton[accent=\"true\"]:hover { background-color: #1D4ED8; }"
        "QPushButton[accent=\"true\"]:pressed { background-color: #1E40AF; }"
        "QPushButton[accent=\"true\"]:disabled { background-color: #93C5FD; border-color: #93C5FD; color: #F8FAFC; }").arg(muted, tint, link) + shapes);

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
    const int side = qBound(150, qRound(180.0 * g_iconScale / 100.0), 260);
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
