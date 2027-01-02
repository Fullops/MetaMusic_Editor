# Cómo traducir MetaMusic Editor

Cada idioma es un archivo de esta carpeta: `en.csv` (inglés), `fr.csv` (francés)...
El español es el idioma original y no tiene archivo.

## Corregir una traducción

1. Abre el archivo con LibreOffice Calc o Excel (separador: punto y coma).
2. Cambia **solo la segunda columna**. La primera es el texto original y sirve para encontrarlo.
3. Guarda como **CSV UTF-8**, para no perder acentos ni caracteres japoneses.

## Añadir un idioma

1. Copia `en.csv` y ponle el código del idioma: `fr.csv`, `it.csv`, `pt_BR.csv`...
2. En la fila `_idioma`, escribe el nombre del idioma tal como lo llaman sus hablantes: `Français`.
3. Traduce la segunda columna. Las celdas vacías se muestran en español.

No hace falta tocar el código: el idioma aparece solo en Ajustes → General.

## Probarlo sin compilar

Copia el archivo a una carpeta llamada `i18n` dentro de la carpeta de configuración
(en Windows, `%LOCALAPPDATA%\MetaMusicEditor`; la ruta exacta aparece en Ajustes → Diccionario)
o junto al ejecutable. Vuelve a abrir la aplicación.

## Reglas

| En el texto | Qué es | Qué hacer |
|---|---|---|
| `%1`, `%2`, `%v`, `%m` | Un dato que pone el programa (un número, un nombre) | Conservarlos todos; puedes cambiarlos de sitio |
| `{title}`, `{track:02}` | Marcadores de nombres de archivo | Dejarlos igual |
| `\n` | Salto de línea | Dejarlo donde empiece la línea nueva |
| `&` antes de una letra | Atajo de teclado (`&Archivo` → Alt+A) | Ponerlo antes de una letra de tu traducción |
| `<b>`, `<p>`, `<a href=...>` | Formato | No tocarlo |
| `*.mp3 *.flac` | Tipos de archivo | No tocarlo |

Si una traducción pierde o cambia un `%1` o un marcador, el programa muestra el texto en español
en su lugar, para no enseñar un mensaje roto.
