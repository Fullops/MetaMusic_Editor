#pragma once

enum class RomanizationStyle {
    HepburnAscii = 0,  // Hepburn sin diacriticos: Tokyo, Yoru ni Kakeru
    HepburnMacron = 1, // Hepburn con macrones: Tōkyō
    Kunrei = 2         // Kunrei-shiki con circunflejos: Tôkyô
};

// Quien convierte el japones. Los numeros son los que guardaban las versiones
// anteriores a la 1.9 (cuando solo se usaba un motor).
enum class RomanizationEngine {
    Local = 0,       // MeCab + ipadic, sin conexion
    GoogleWeb = 1,   // web de Google Translate (no oficial)
    GoogleCloud = 2  // Cloud Translation v3 (solo Windows)
};

// Un motor en la lista de prioridad.
struct EngineSetting {
    RomanizationEngine engine = RomanizationEngine::Local;
    bool enabled = false;

    bool operator==(const EngineSetting &other) const
    {
        return engine == other.engine && enabled == other.enabled;
    }
};

enum class Capitalization {
    FirstLetter = 0, // Solo la primera letra del campo
    EachWord = 1,    // Cada palabra, salvo particulas (no, ni, wa...)
    None = 2         // Sin cambios
};
