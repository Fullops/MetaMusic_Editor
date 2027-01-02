#pragma once

#include <QString>

// Textos de la interfaz. Se escriben en español en el codigo y I18n::t() da su
// traduccion en el idioma activo (ver LanguageController y resources/i18n).
namespace I18n {

QString t(const char *spanish);

// Marca un texto que se traduce mas tarde, para que las pruebas exijan que
// figure en los CSV.
constexpr const char *mark(const char *spanish) { return spanish; }

} // namespace I18n
