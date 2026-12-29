# MetaMusic Editor

Editor de etiquetas de audio para Windows y Linux escrito en **C++20 + Qt 6**, pensado para
bibliotecas de música japonesa: además de editar todos los campos, **detecta los textos en kana
o kanji y los convierte a romaji** (Hepburn ASCII, Hepburn con macrones o Kunrei-shiki) usando
MeCab con el diccionario ipadic. También puede **consultar MusicBrainz** para completar los
metadatos con la información mantenida por la comunidad.

Los archivos originales **nunca se modifican**: al guardar se crea un archivo nuevo por pista
(copia del original con las etiquetas cambiadas y el audio intacto).

| Antes | Después de «Convertir a romaji» |
|---|---|
| ![Antes](docs/captura-antes.png) | ![Convertido](docs/captura-convertido.png) |

![Diálogo de MusicBrainz](docs/captura-musicbrainz.png)

![Diálogo de guardado](docs/captura-guardar.png)

## Características

- **Formatos**: MP3 (ID3v2.3, UTF-16), FLAC (Vorbis comments), WAV (chunk ID3v2), OGG Vorbis,
  Opus y M4A/MP4 (átomos iTunes).
- **Edición completa**: título, artista, álbum, álbum artist, compositor, género, año,
  pista/total, disco/total, comentario, letra y portada (JPEG/PNG).
- **Detección de japonés** por campo y por pista (icono `あ` y columna Estado). Se ejecuta al
  cargar, al editar y con el botón **Detectar japonés** (`Ctrl+D`).
- **Botones contextuales `あ→A`**: aparecen en cada campo que contiene japonés y lo convierten
  a romaji; el resultado queda editable y se puede restaurar (`↶`) antes de guardar.
- **Conversión masiva**: al cargar varios archivos aparece **Convertir a romaji** (`Ctrl+R`),
  que actúa sobre todas las pistas cargadas (o solo sobre la selección si seleccionas 2 o más).
  - Por defecto rellena los campos en memoria para revisarlos y corregirlos; **Deshacer
    conversión** (`Ctrl+Shift+Z`) restaura los valores previos.
  - Casilla **Omitir revisión (convertir y guardar)**: pide el destino y crea los archivos
    nuevos directamente en un solo paso, con informe final.
- **MusicBrainz con un botón** (`Ctrl+M`, consulta pública sin cuenta ni contraseña):
  - Toma los metadatos actuales de las pistas seleccionadas (si no hay selección, de todas).
  - Si el archivo ya trae MBIDs, va directo a esa edición; si son varias pistas del mismo álbum,
    busca la edición por álbum + artista y la puntúa (nº de pistas, títulos, duraciones);
    si es una sola pista, busca grabaciones por título + artista y prefiere la edición cuyo
    álbum coincide.
  - Con **una única coincidencia fiable** la aplica directamente en memoria (luego revisas y
    guardas); si hay varias candidatas o dudas abre un diálogo con la vista previa de cambios
    ordenada por confianza; si no encuentra nada abre la **búsqueda manual** precargada con los
    datos locales (artista, álbum, título, código de barras).
  - Opciones: descargar la portada del Cover Art Archive, escribir los **IDs de MusicBrainz**
    (compatibles con Picard: `MUSICBRAINZ_TRACKID`, `MUSICBRAINZ_ALBUMID`, …), aplicar
    automáticamente o preguntar siempre, y **Deshacer MusicBrainz**.
- **Guardar como nuevos archivos** (`Ctrl+S`) con nombre y carpetas a partir de los metadatos:
  - **Destino**: en una carpeta (se recuerda la última usada; la primera vez propone
    `Convertidos` junto al origen) o junto al archivo original.
  - **Estructura de carpetas**: sin subcarpetas, `Artista / Álbum`, `Artista / Álbum / Disco`
    (solo si hay varios discos), como en el origen (replica las subcarpetas de la carpeta
    cargada) o personalizada con plantilla.
  - **Nombre del archivo** (por defecto **`#. Título`**, p. ej. `01. Yoru ni Kakeru.flac`):
    `Título`, `Artista - Título`, nombre original, nombre original + sufijo (` [romaji]`),
    `#. Nombre original` o plantilla personalizada.
  - **Vista previa** de las rutas resultantes y política de colisiones: añadir número `(2)`,
    omitir o sobrescribir (el original nunca se sobrescribe).
  - Los nombres se calculan con los metadatos que se van a escribir en el archivo nuevo (tras
    editar, convertir a romaji o aplicar MusicBrainz); los caracteres no válidos se sustituyen
    por `_` y las carpetas sin dato se omiten.
  - Se recuerdan todas las opciones, la última carpeta de destino y la ruta del último archivo
    guardado (se muestra en el diálogo).
  - El botón está **siempre disponible** mientras haya pistas: si hay cambios pendientes guarda
    esas pistas; si no (por ejemplo justo después de guardar), guarda las seleccionadas si hay
    dos o más, o todas las cargadas, con los valores actuales. Se puede volver a guardar tantas
    veces como se quiera (con otro sufijo, otra carpeta, etc.).
  - Tras un guardado correcto las pistas muestran el estado **Guardado** en la tabla; al editar,
    convertir o aplicar MusicBrainz pasan a «Modificado»/«Convertido»/«Japonés».
- **Quitar de la lista con Suprimir**: con el foco en la tabla, `Supr` quita las pistas
  seleccionadas de la lista (una o varias). **No borra archivos del disco**; solo las saca de la
  sesión. Si alguna tiene cambios sin guardar, pide confirmación. También está en el menú
  contextual (clic derecho) y en el menú Edición. Mientras escribes en un campo del editor,
  `Supr` sigue borrando texto.
- **Navegar entre pistas como pestañas**: `Ctrl+Tab` (siguiente) y `Ctrl+Shift+Tab` (anterior),
  con salto circular, funcionan con el foco en la tabla o en el editor; `Ctrl+RePág` /
  `Ctrl+AvPág` hacen lo mismo. El editor muestra «Pista X de Y».
- **Escritura segura**: copia → archivo temporal `.part` → TagLib escribe → se relee para
  verificar → renombrado atómico. Si algo falla, el `.part` se borra y no queda nada a medias.
- **Diccionario de correcciones** editable para nombres propios (p. ej. `米津玄師 → Kenshi Yonezu`),
  porque MeCab no puede adivinar lecturas de nombres de artistas.
- Avisos cuando un kanji no tiene lectura fiable: se deja tal cual y se indica en el informe.
- Interfaz en español, estilo Fusion, fuentes CJK de respaldo, arrastrar y soltar.

## Instalar / ejecutar

Los paquetes ya construidos están en `dist/`:

| Plataforma | Archivo | Uso |
|---|---|---|
| Windows (portable) | `MetaMusicEditor-1.3.0-windows-x64-portable.zip` | Descomprimir y ejecutar `MetaMusicEditor.exe`. Ajustes en `settings.ini` junto al `.exe`. |
| Windows (instalador) | `MetaMusicEditor-1.3.0-windows-x64-setup.exe` | Instalación por usuario (sin administrador) o para todos. Accesos directos y desinstalador. |
| Linux (Flatpak) | `MetaMusicEditor-1.3.0-x86_64.flatpak` | `flatpak install ./MetaMusicEditor-1.3.0-x86_64.flatpak` y luego `flatpak run io.github.tuusuario.MetaMusicEditor`. |
| Linux (AppImage) | `MetaMusicEditor-1.3.0-x86_64.AppImage` | `chmod +x` y ejecutar. Si falta FUSE: `./MetaMusicEditor-1.3.0-x86_64.AppImage --appimage-extract-and-run`. |

Notas:

- El **ID de la app** (`io.github.tuusuario.MetaMusicEditor`) es un marcador de posición;
  cámbialo por tu usuario real en `packaging/flatpak/*.yml`, `packaging/linux/*.desktop`,
  `packaging/linux/*.metainfo.xml` y `CMakeLists.txt` si lo publicas.
- El Flatpak pide `--filesystem=home` para poder leer los originales y crear las copias a su
  lado y `--share=network` para consultar MusicBrainz (solo lectura). El resto de funciones
  (edición, romaji, guardado) funcionan sin conexión.
- La app no pide cuenta ni contraseña de MusicBrainz: la consulta es pública. Solo envía tu
  búsqueda (títulos/artistas) con un User-Agent identificativo, a un máximo de 1 petición por
  segundo; si MusicBrainz responde 503 (servidor ocupado) reintenta con espera.
- El AppImage se construyó sobre Ubuntu 24.04 (glibc 2.39): funciona en distribuciones con
  glibc igual o más reciente.

## Uso paso a paso

1. **Añade archivos o carpetas** con los botones de la barra, el menú Archivo o arrastrándolos
   a la ventana. También puedes pasarlos como argumentos: `MetaMusicEditor.exe cancion.flac`.
2. Selecciona una pista para editarla. Todo es editable; los campos con japonés muestran `あ→A`.
3. Pulsa **Convertir a romaji (todas, N)** para convertir todas las pistas con japonés, o
   selecciona varias filas (Ctrl/Mayús) para convertir solo la selección.
4. Revisa y corrige los campos (o **Deshacer conversión** si no te convence).
5. Pulsa **Guardar como nuevos archivos**. El diálogo propone la última carpeta usada,
   `Artista / Álbum` y `#. Título` (todo modificable; la vista previa muestra las rutas
   resultantes). Elige la política de colisiones y pulsa Continuar. El informe final lista los
   archivos creados, omitidos y los errores.

### Opciones de guardado

Por defecto: **En esta carpeta** (la última usada; si no hay, `Convertidos` junto al origen) +
**Artista / Álbum** + **`#. Título`**, de modo que un álbum de «米津玄師» titulado «STRAY SHEEP»
tras convertir a romaji queda como:

```
Convertidos/Kenshi Yonezu/STRAY SHEEP/04. Lemon.flac
```

| Apartado | Opciones |
|---|---|
| Destino | `En esta carpeta:` (se recuerda) · `Junto al archivo original` |
| Carpetas | `Sin subcarpetas` · `Artista / Álbum` · `Artista / Álbum / Disco` (solo con varios discos) · `Como en el origen` (replica subcarpetas) · `Personalizada` |
| Nombre | `Nombre original` · `Nombre original + sufijo` · `#. Título` · `Título` · `Artista - Título` · `#. Nombre original` · `Personalizado` |
| Plantillas | Marcadores `{title} {artist} {album} {albumartist} {year} {genre} {track} {disc} {orig} {suffix}`, con relleno `{track:02}`, `{disc:02}`. En carpetas, separa niveles con `/`; si la pista no tiene número se omite el prefijo; si falta un campo se omite esa carpeta y, si no hay título, se usa el nombre original. |

Las opciones se guardan en `settings.ini` y se recuperan en el siguiente guardado; el diálogo
muestra además la ruta del último archivo generado.

### MusicBrainz

1. Selecciona una pista o varias (por ejemplo, todas las de un álbum) y pulsa **MusicBrainz…**
   (`Ctrl+M`). Si no hay selección, usa todas las pistas cargadas.
2. La app consulta MusicBrainz con los metadatos que ya tienen los archivos:
   - Con MBIDs guardados en el archivo: consulta directa de esa edición.
   - Varias pistas del mismo álbum (misma carpeta, álbum y artista): busca ediciones del álbum,
     exige que coincida el número de pistas y puntúa títulos y duraciones.
   - Una sola pista: busca grabaciones por título y artista y elige la edición cuyo álbum
     coincide.
3. Si hay **una única coincidencia fiable**, se aplica directamente en memoria (verás los
   campos actualizados; nada se guarda hasta «Guardar como nuevos archivos»). Si hay varias
   candidatas o confianza media, se abre el diálogo con la lista ordenada por confianza, la
   vista previa pinta en azul los campos que cambiarían y la portada; si no encuentra nada, se
   abre la pestaña **Búsqueda manual** con los campos precargados (artista, álbum, título,
   código de barras) para corregirlos y volver a buscar.
4. Desde el diálogo puedes **Omitir este grupo**, cambiar entre grupos pendientes o **Cerrar**;
   lo ya aplicado se conserva. **Deshacer MusicBrainz** (barra o menú Archivo) restaura los
   campos anteriores en memoria.
5. Después puedes revisar, convertir a romaji o editar a mano antes de guardar. Aplicar
   MusicBrainz descarta la conversión pendiente de esas pistas.

**Ajustes** (`Ctrl+,`): estilo de romanización, mayúsculas (primera letra / cada palabra / sin
cambios), campos que se convierten (título, artista, álbum, álbum artist, compositor y
comentario; la letra nunca se convierte automáticamente), carpeta del diccionario MeCab, tabla
de correcciones y pestaña **MusicBrainz** (contacto para el User-Agent, aplicar automáticamente
si hay una única coincidencia fiable, descargar portada del Cover Art Archive y escribir los
IDs de MusicBrainz).

### Dónde se guardan los ajustes

| Modo | `settings.ini` y `corrections.json` |
|---|---|
| Windows portable (existe `portable.flag`) | Junto a `MetaMusicEditor.exe` |
| Windows instalado | `%LOCALAPPDATA%\MetaMusicEditor\MetaMusicEditor\` |
| Linux (AppImage / manual) | `~/.config/MetaMusicEditor/MetaMusicEditor/` |
| Linux Flatpak | `~/.var/app/io.github.tuusuario.MetaMusicEditor/config/MetaMusicEditor/MetaMusicEditor/` |

**Cambio de nombre (1.3.0)**: la app se llamaba antes «Modificador de Metadatos». En la versión
instalada (Windows/Linux, no Flatpak), si al arrancar no existen ajustes con el nombre nuevo y sí
los antiguos (`%LOCALAPPDATA%\ModificadorDeMetadatos\ModificadorDeMetadatos\` o
`~/.config/ModificadorDeMetadatos/ModificadorDeMetadatos/`), se copian una sola vez
`settings.ini` y `corrections.json` a la carpeta nueva. En el **portable** basta copiar esos dos
archivos a la carpeta de la nueva versión (o actualizar en sitio); en **Flatpak** el ID cambió a
`io.github.tuusuario.MetaMusicEditor`, así que es una app nueva y sus datos quedan en
`~/.var/app/io.github.tuusuario.MetaMusicEditor/`.

El diccionario se busca en `data/ipadic` junto al ejecutable, en
`../share/MetaMusicEditor/ipadic`, en `/app/share/MetaMusicEditor/...` y `/usr/share/MetaMusicEditor/...`
(también se aceptan las rutas antiguas con `ModificadorDeMetadatos`), o en la variable de entorno
`METAMUSIC_EDITOR_DICT` (o la antigua `MODIFICADOR_METADATOS_DICT`). También se puede fijar en Ajustes.

## Limitaciones conocidas

- La detección es por escritura: un texto solo en chino también se detecta como kanji.
- Los nombres propios japoneses suelen tener lecturas ambiguas; la conversión es una ayuda,
  no una verdad absoluta. Para eso están la revisión y las correcciones.
- El texto mixto conserva intacto lo que no es japonés (inglés, números, signos ASCII). La
  puntuación japonesa `、。！？` se convierte en `, . ! ?`.
- WAV usa un chunk ID3v2; algunos reproductores no leen etiquetas en WAV.
- MusicBrainz es un servicio externo: requiere internet y a veces responde 503 por saturación
  (la app reintenta con espera y, si aun así falla, lo indica y deja usar la búsqueda manual).
  Solo se consulta; no se envían ediciones ni datos de usuario a MusicBrainz. El género, el
  compositor y la letra no se rellenan desde MusicBrainz (se conservan los que ya hubiera).
  Las ediciones con el mismo álbum, artista y nº de pistas pero distinto país/formato suelen
  puntuar parecido: en ese caso la app abre el diálogo para que elijas la edición.
- Los campos con japonés que no estén en la lista de campos a convertir no se tocan en la
  conversión masiva (sí con su botón `あ→A`).
- El audio nunca se recodifica; solo cambian los metadatos del contenedor.

## Compilar desde el código fuente

Requisitos: CMake ≥ 3.21, compilador C++20, **Qt ≥ 6.4** (módulos Widgets, Network y, para
tests, Test), **TagLib 2.x**, **MeCab 0.996** y el diccionario ipadic compilado en `data/ipadic`.

### Windows (MSYS2 UCRT64)

```bash
pacman -S --needed mingw-w64-ucrt-x86_64-gcc mingw-w64-ucrt-x86_64-qt6-base \
  mingw-w64-ucrt-x86_64-qt6-tools mingw-w64-ucrt-x86_64-qt6-imageformats \
  mingw-w64-ucrt-x86_64-taglib mingw-w64-ucrt-x86_64-mecab \
  mingw-w64-ucrt-x86_64-cmake mingw-w64-ucrt-x86_64-ninja

export PATH=/ucrt64/bin:/ucrt64/libexec/mecab:/usr/bin:$PATH
bash scripts/build_ipadic.sh        # genera data/ipadic (sys.dic, …) si no existe
cmake -S . -B build -G Ninja -DCMAKE_BUILD_TYPE=Release -DCMAKE_PREFIX_PATH=/ucrt64
cmake --build build
./build/MetaMusicEditor.exe
```

En el build de desarrollo se copian el diccionario y `portable.flag` junto al ejecutable.
Para ejecutarlo fuera de la shell de MSYS2 hacen falta las DLL de Qt (`windeployqt`), que es lo
que hace el script de empaquetado.

### Linux

```bash
# Debian/Ubuntu (Qt 6.4): además hay que compilar TagLib 2.x (ver packaging/linux/build_appimage.sh)
sudo apt install build-essential cmake ninja-build qt6-base-dev qt6-base-dev-tools \
  libmecab-dev mecab libutfcpp-dev patchelf zlib1g-dev
bash scripts/build_ipadic.sh
cmake -S . -B build -G Ninja -DCMAKE_BUILD_TYPE=Release
cmake --build build
./build/MetaMusicEditor
```

### Tests

```bash
./build/mm_tests            # Qt Test: detector, kana→romaji, romanizador, MusicBrainz, exportación
```

- La prueba de exportación en los 6 formatos usa `ffmpeg` (se omite si no está en el `PATH`) y
  comprueba también los IDs de MusicBrainz en todos los formatos.
- Las pruebas de MusicBrainz (`mbParser`, `mbGrouping`, `mbScoringAndMapping`) usan fixtures
  JSON en `tests/data/musicbrainz/` y no necesitan red.
- La prueba en vivo contra MusicBrainz (búsqueda, lookup, búsqueda automática de un álbum y
  descarga de portada) está desactivada por defecto: `MM_LIVE_MB=1 ./build/mm_tests mbLive`.
- `mm_gui_tests` (Qt Test con la plataforma `offscreen`) prueba la interfaz: `Ctrl+Tab` /
  `Ctrl+Shift+Tab` / `Ctrl+PgDn` / `Ctrl+PgUp`, `Supr` en la tabla y en el editor, selección
  múltiple, y guardar dos veces seguidas (con y sin cambios) comprobando el estado «Guardado».
  Se ejecuta con `QT_QPA_PLATFORM=offscreen ./build/mm_gui_tests`.
- La prueba unitaria `destinations` cubre el motor de nombres y carpetas: destino, estructura
  (incluidas «como en el origen» y plantillas), modos de nombre, relleno con ceros, campos
  vacíos, saneado (`/ : * ? …`, nombres reservados de Windows, longitud) y colisiones.
- `mm_uiprobe` es una utilidad de desarrollo que arranca la interfaz con la plataforma
  `offscreen` y guarda una captura PNG; con `PROBE_MB_DIALOG=<lookup.json>` dibuja el diálogo
  de MusicBrainz con datos de ejemplo.

## Empaquetar

### Windows (portable + instalador)

```bash
bash scripts/package_windows.sh
```

- Genera `dist/stage` (sin `portable.flag`), `dist/MetaMusicEditor-<ver>-windows-x64-portable/`
  con `portable.flag`, el `.zip` portable y, si encuentra Inno Setup 6 (`ISCC.exe`), el
  instalador `dist/MetaMusicEditor-<ver>-windows-x64-setup.exe` a partir de
  `packaging/windows/MetaMusicEditor.iss`.
- `windeployqt` aporta Qt y su runtime; el script copia `libtag-2.dll`, `libmecab-2.dll`,
  `libz-1.dll`, `libiconv-2.dll` y las DLL del compilador.

### Flatpak

```bash
flatpak-builder --user --install --force-clean build-flatpak \
    packaging/flatpak/io.github.tuusuario.MetaMusicEditor.yml
flatpak run io.github.tuusuario.MetaMusicEditor

# Bundle instalable sin publicar en Flathub:
flatpak-builder --force-clean --repo=repo build-flatpak packaging/flatpak/io.github.tuusuario.MetaMusicEditor.yml
flatpak build-bundle repo dist/MetaMusicEditor-1.3.0-x86_64.flatpak io.github.tuusuario.MetaMusicEditor
```

El manifiesto usa `org.kde.Platform`/`org.kde.Sdk` 6.12 y compila utfcpp, TagLib 2.3.2, MeCab,
ipadic (UTF-8) y la aplicación. Requiere el runtime de Flathub.

### AppImage

```bash
bash packaging/linux/build_appimage.sh
```

Compila TagLib 2.x en un prefijo local, instala la app en un AppDir y usa `linuxdeploy` +
`linuxdeploy-plugin-qt` para producir `dist/MetaMusicEditor-<ver>-x86_64.AppImage`.

## Estructura del proyecto

```
CMakeLists.txt
src/
  main.cpp
  app/        AppPaths (modo portable/instalado, rutas), Settings
  core/       TrackFields, Track, TagIO (TagLib), Exporter (copia segura + ExportWorker)
  translit/   JapaneseDetector, KanaToRomaji, Romanizer (MeCab)
  musicbrainz/ MusicBrainzTypes, MusicBrainzParser, MusicBrainzClient (red, límite 1/s,
              reintentos), MusicBrainzService (agrupación, puntuación, mapeo)
  ui/         MainWindow, TrackTableModel, TrackEditorWidget, SaveDialog,
              SettingsDialog, ReportDialog, MusicBrainzDialog
data/ipadic/  diccionario compilado (no versionado; README, mecabrc y licencias sí)
resources/    iconos (app.png, app.ico), app.qrc, app.rc (versión/icono de Windows)
scripts/      build_ipadic.sh, make_icon.py, package_windows.sh
packaging/    windows/*.iss, flatpak/*.yml, linux/*.desktop, metainfo, build_appimage.sh
tests/        tst_core.cpp, tst_gui.cpp, uiprobe.cpp, data/musicbrainz/*.json y
              data/audio/* (fixtures para las pruebas)
licenses/     GPL-3.0 y licencias de terceros (ver licenses/NOTICE.md)
docs/         capturas
dist/         paquetes generados (no versionado)
```

## Licencia

GPL-3.0-or-later. Componentes de terceros y sus licencias en `licenses/NOTICE.md`.
