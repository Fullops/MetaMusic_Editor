#pragma once

enum class RomanizationStyle {
    HepburnAscii = 0,  // Hepburn sin diacriticos: Tokyo, Yoru ni Kakeru
    HepburnMacron = 1, // Hepburn con macrones: Tōkyō
    Kunrei = 2         // Kunrei-shiki con circunflejos: Tôkyô
};

enum class Capitalization {
    FirstLetter = 0, // Solo la primera letra del campo
    EachWord = 1,    // Cada palabra
    None = 2         // Sin cambios
};
