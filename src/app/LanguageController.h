#pragma once

#include <QByteArray>
#include <QHash>
#include <QList>
#include <QString>
#include <QStringList>

// Encargado del idioma de la aplicacion: descubre los idiomas disponibles (un
// CSV por idioma), elige cual usar y traduce los textos. El español es el
// idioma del codigo y no necesita archivo.
//
// Los CSV se leen de los incluidos en el programa (resources/i18n) y despues de
// las carpetas «i18n» junto a la aplicacion y en la de configuracion, que
// mandan: asi un traductor puede probar su archivo sin compilar.
class LanguageController {
public:
    struct Language {
        QString code; // "es", "en", "fr", "pt_BR"...
        QString name; // como se llama a si mismo
    };

    static LanguageController &instance();

    QList<Language> available() const;

    // preference: codigo de idioma, o vacio para seguir al sistema operativo.
    void setLanguage(const QString &preference);
    QString current() const { return m_current; }
    QString translate(const char *spanish) const;

    // El codigo que corresponde a un idioma del sistema ("fr_CA"): el exacto,
    // el del idioma sin region, o ingles si no hay ninguno.
    static QString match(const QString &system, const QStringList &codes);
    static bool isValidCode(const QString &code);
    // CSV de dos columnas (español; traduccion), separado por «;» o «,».
    static QHash<QString, QString> parseCsv(const QByteArray &data);
    // Huecos como %1, %v o {title}, que la traduccion debe conservar.
    static QStringList placeholders(const QString &text);

private:
    LanguageController() = default;
    static QStringList folders();
    static QHash<QString, QString> load(const QString &code);

    QString m_current = QStringLiteral("es");
    QHash<QString, QString> m_texts;
};
