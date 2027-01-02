#pragma once

#include <QColor>
#include <QFont>
#include <QObject>
#include <QSize>
#include <QString>

class QWidget;

// Tema de la aplicacion: estilo Fusion, tipografia del sistema con respaldo
// CJK, color de acento azul (seleccion, checkbox, botones principales), escalas
// de fuente e iconos y cursor de mano en los controles interactivos.
namespace UiTheme {

constexpr int kFontScaleMin = 80;
constexpr int kFontScaleMax = 180;
constexpr int kFontScaleStep = 10;
constexpr int kIconScaleMin = 80;
constexpr int kIconScaleMax = 160;
constexpr int kIconScaleStep = 10;

QColor accentColor();
// Azul para texto e iconos sobre un fondo tintado (segun tema claro u oscuro).
QColor accentTextColor();

// Instala el estilo Fusion, la fuente del sistema y el filtro del cursor de
// mano. Es idempotente.
void install();

// Aplica la escala de fuente e iconos (porcentajes sobre el sistema) y
// actualiza la paleta/hoja de estilo. Emite Notifier::appearanceChanged().
void applyAppearance(int fontScale, int iconScale);

int fontScale();
int iconScale();
int clampFontScale(int value);
int clampIconScale(int value);

// Fuente del sistema sin escalar, con familias de respaldo para kanji/kana.
QFont baseFont();
// Familia principal del sistema operativo (la que debe usarse al inicio).
QString systemFontFamily();
// Familia principal de la fuente actual de la aplicacion (debe coincidir con
// la del sistema; nunca se impone una tipografia fija).
QString primaryFontFamily();

// Tamano de la vista previa de portada segun la escala de iconos (180 px al
// 100 %, limitado a 150..260).
QSize scaledCoverSize();

// Marca un boton como principal (fondo azul de acento).
void markPrimary(QWidget *button);

class Notifier : public QObject {
    Q_OBJECT
public:
signals:
    void appearanceChanged();
};
Notifier *notifier();

} // namespace UiTheme
