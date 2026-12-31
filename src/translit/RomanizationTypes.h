#pragma once

enum class RomanizationStyle {
    HepburnAscii = 0,  // Hepburn sin diacriticos: Tokyo, Yoru ni Kakeru
    HepburnMacron = 1, // Hepburn con macrones: Tōkyō
    Kunrei = 2         // Kunrei-shiki con circunflejos: Tôkyô
};

// Quien lee el japones.
enum class RomanizationEngine {
    Local = 0,      // MeCab + ipadic, sin conexion
    GoogleWeb = 1,  // web de Google Translate (no oficial)
    GoogleCloud = 2 // Cloud Translation v3 (solo Windows)
};

enum class Capitalization {
    FirstLetter = 0, // Solo la primera letra del campo
    EachWord = 1,    // Cada palabra, salvo particulas (no, ni, wa...)
    None = 2         // Sin cambios
};
