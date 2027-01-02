#pragma once

#include <QString>

// Idioma de la interfaz. Los textos se escriben en español en el codigo y
// I18n::t() devuelve su traduccion (tabla en I18nEn.cpp) cuando toca. El idioma
// se fija una vez al arrancar; cambiarlo en Ajustes requiere reiniciar.
namespace I18n {

// preference: "es", "en" o vacio para seguir al sistema operativo.
void setLanguage(const QString &preference);
// El idioma que corresponde al sistema: español si lo es; ingles en otro caso.
QString systemLanguage();
bool isSpanish();

QString t(const char *spanish);

} // namespace I18n
