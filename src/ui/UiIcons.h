#pragma once

#include <QColor>
#include <QIcon>

// Iconos de linea dibujados por la aplicacion: se ven nitidos a cualquier
// escala, toman el color del tema y no anaden archivos ni dependencias.
namespace UiIcons {

enum class Glyph {
    AddFiles,
    AddFolder,
    Detect,
    Romaji,
    Normalize,
    MusicBrainz,
    ConvertFormat,
    Undo,
    Save,
    Settings,
    Plus,
    Search,
    Music,
    PhotoAdd,
    Sort,
    Edit,
    ChevronUp,
    ChevronDown
};

// Sin color fijo usa el del texto de los botones (atenuado si esta inactivo).
QIcon icon(Glyph glyph, const QColor &color = QColor());

} // namespace UiIcons
