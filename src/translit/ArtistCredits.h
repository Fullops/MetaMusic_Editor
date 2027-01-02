#pragma once

#include <QString>

namespace ArtistCredits {

// Deja a quien interpreta y quita los nombres de personaje:
//   «結愛せるふ(CV.稲垣 好)»            -> «稲垣 好»
//   «ZINGS(仁淀ユウヤ/CV.今井文也)»      -> «ZINGS (今井文也)»
//   «結束バンド(CV.青山吉能、鈴代紗弓)» -> el grupo se conserva
// Un texto sin «CV» se devuelve igual.
QString performers(const QString &credit);

// Para el artista que esta en la posicion position de current (ya romanizado),
// como venia escrito en japones en source. Vacio si no hay forma de saberlo.
QString japaneseName(const QString &source, const QString &current, int position);

// El artista que esta en esa posicion del texto (vacio si no hay ninguno).
QString nameAt(const QString &credit, int position);

} // namespace ArtistCredits
