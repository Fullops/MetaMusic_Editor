# MetaMusic Editor

Editor de etiquetas de audio para Windows y Linux escrito en **C++20 + Qt 6**, pensado para
bibliotecas de música japonesa: además de editar todos los campos, **detecta los textos en kana
o kanji y los convierte a romaji** (Hepburn ASCII, Hepburn con macrones o Kunrei-shiki) usando
MeCab con el diccionario ipadic. También puede **consultar MusicBrainz** para completar los
metadatos con la información mantenida por la comunidad y **convertir el audio a otro formato**
(MP3, FLAC, WAV, OGG Vorbis, Opus o M4A/AAC) con FFmpeg usando perfiles sencillos u opciones
avanzadas.

Los archivos originales **nunca se modifican**: al guardar se crea un archivo nuevo por pista
(copia del original con las etiquetas cambiadas y el audio intacto).

| Antes | Después de «Convertir a romaji» |
|---|---|
| ![Antes](docs/captura-antes.png) | ![Convertido](docs/captura-convertido.png) |

![Diálogo de MusicBrainz](docs/captura-musicbrainz.png)

![Diálogo de guardado](docs/captura-guardar.png)

## Características

- **Formatos**: MP3 (ID3v2.3, UTF-16; se respeta ID3v2.4 si el archivo ya lo usa), FLAC (Vorbis comments), WAV (chunk ID3v2), OGG Vorbis,
  Opus y M4A/MP4 (átomos iTunes).
- **Edición completa**: título, artista, álbum, álbum artist, compositor, género, año,
  pista/total, disco/total, comentario, letra y portada (JPEG/PNG). El editor muestra ayudas de
  formato y estructura (texto Unicode, año de 4 dígitos, pista/total, letra en texto plano UTF-8
  una línea por verso y los formatos de etiqueta de cada campo), la portada a 220 px y Comentario
  y Letra al mismo ancho; el botón `?` resume formatos y campos compatibles.
- **Accesibilidad y apariencia**: usa la **tipografía por defecto del sistema operativo** (solo
  añade fuentes de respaldo para kanji/kana). Tamaño de fuente ajustable de 80 % a 180 % con
  `Ctrl` + `+` / `Ctrl` + `-` / `Ctrl` + `0`, y de iconos (y portada) de 80 % a 160 % con
  `Ctrl` + `Shift` + `+` / `Ctrl` + `Shift` + `-` / `Ctrl` + `Shift` + `0`; también en **Ver** y en
  **Ajustes → Apariencia**. La selección de la tabla, los checkbox/radio y los botones principales
  (como **Añadir** en Correcciones) usan un azul de acento con buen contraste, y el cursor cambia
  a mano sobre botones, iconos y controles.
- **Lista de canciones** con portada, filtros **Todas**, **Japonés** y **Modificadas** y botón
  **Ordenar**. En **Ver → Lista detallada (tabla)** se muestra como tabla con columnas.
- **Detección de japonés** por campo y por pista (marca `あ` en la lista). Se ejecuta al
  cargar, al editar y con **Detectar japonés** (flecha del botón **Romaji** o menú Archivo, `Ctrl+D`).
- **Botones contextuales `あ→A`**: aparecen en cada campo que contiene japonés y lo convierten
  a romaji; el resultado queda editable y se puede restaurar (`↶`) antes de guardar.
- **Conversión masiva**: al cargar varios archivos aparece **Convertir a romaji** (`Ctrl+R`),
  que actúa sobre todas las pistas cargadas (o solo sobre la selección si seleccionas 2 o más).
  - Por defecto rellena los campos en memoria para revisarlos y corregirlos; **Deshacer
    conversión** (`Ctrl+Shift+Z`) restaura los valores previos.
  - Opción **Omitir revisión** (flecha del botón **Romaji** o menú Archivo): pide el destino y crea los archivos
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
    omitir o sobrescribir (ningún archivo cargado en la lista se sobrescribe nunca, y dos
    pistas del mismo lote nunca comparten destino: se numera).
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
  sesión. Siempre pide confirmación (con aviso si hay cambios sin guardar) y ofrece la casilla
  **«No volver a preguntar la próxima vez»**; la pregunta se puede reactivar en
  **Ajustes → General**. También está en el menú contextual (clic derecho) y en el menú Edición.
  Mientras escribes en un campo del editor, `Supr` sigue borrando texto.
- **Proyectos (.mmproj)**: guarda y reabre la sesión completa para continuar después (Archivo →
  Nuevo proyecto / Abrir proyecto / Abrir reciente / Guardar proyecto / Guardar proyecto como…).
  Guarda la lista y el orden de pistas, metadatos originales y actuales, IDs de MusicBrainz,
  estado de edición (modificada, convertida, guardada, avisos, deshacer de conversión y de
  MusicBrainz), portadas modificadas y la pista seleccionada. Las portadas originales no se
  duplican: se leen bajo demanda de los archivos fuente. El título de la ventana muestra el
  proyecto y `*` si hay cambios sin guardar; al cerrar (o al abrir otro proyecto) se pregunta si
  quieres guardar. **Copia de recuperación automática** cada 30 s si hay cambios (activada por
  defecto en Ajustes → General): si el programa se cierra inesperadamente, al abrir de nuevo
  ofrece **Restaurar** o **Descartar**. Guardar el proyecto o cerrar limpiamente borra la copia.
- **Rendimiento con listas grandes (500–2000+ pistas)**: las **portadas se cargan bajo demanda**
  (solo la pista seleccionada; el resto no ocupa memoria) con una caché pequeña de miniaturas ya
  decodificadas, de modo que el consumo de RAM baja de más de 1 GB con cientos de pistas a unas
  decenas de MB. La detección de japonés no hace asignaciones y cada pista guarda en caché su
  máscara de japonés y su estado modificado; los contadores globales se actualizan de forma
  incremental (no se recorre toda la lista en cada selección) y el editor se recarga una sola vez
  por cambio de pista. Al añadir más de 20 archivos o una carpeta grande, las etiquetas se leen en
  segundo plano con barra de progreso y **Cancelar**. La tabla usa desplazamiento por píxeles.
- **Copias de configuración y correcciones** (Ajustes → Copias): exporta e importa **toda la
  configuración** en un JSON versionado (apariencia, confirmación al quitar, romanización y
  campos, guardado, MusicBrainz y conversión; excluye correcciones, tamaño/posición de ventana y
  últimas carpetas usadas) y las **correcciones** en JSON o CSV (UTF-8 con BOM para Excel,
  columnas `from,to`), con opción de reemplazar o añadir sin duplicados. La importación valida
  todo el archivo antes de cambiar nada y los errores no modifican la configuración actual.
- **Conversor de formato** («Convertir formato…» en la barra y en Archivo): convierte a MP3,
  FLAC, WAV, OGG Vorbis, Opus o M4A (AAC) con FFmpeg, copiando las etiquetas y la portada
  actuales y sin tocar el original. Excluye automáticamente las pistas que ya están en el formato
  destino y desactiva Continuar si todas lo están. Perfiles simplificados **Máxima calidad /
  Equilibrado / Tamaño reducido** (en FLAC/WAV: sin pérdida, con compresión o PCM) u opciones
  **avanzadas** (bitrate o VBR, calidad Vorbis, compresión FLAC, bits PCM, frecuencia de muestreo
  y canales). Avisa si se convierte de formato con pérdida a uno sin pérdida. Después elige el
  destino con el diálogo de guardado habitual (con la extensión destino), muestra el progreso con
  Cancelar y un informe final.
- **Español e inglés**: por defecto se usa el idioma del sistema (inglés si no es español) y se
  puede cambiar en Ajustes → General; se aplica al reiniciar. Las traducciones son archivos CSV: ver [resources/i18n](resources/i18n/README.md).
- **Añadir correcciones y nombres**: `Ctrl+N` o `Ctrl+T` en esas pestañas de Ajustes.
- **Navegar entre pistas como pestañas**: `Ctrl+Tab` (siguiente) y `Shift+Tab` (anterior),
  con salto circular, funcionan con el foco en la tabla o en el editor; `Ctrl+RePág` /
  `Ctrl+AvPág` hacen lo mismo. El editor muestra «Pista X de Y».
- **Escritura segura**: copia → archivo temporal `.part` → TagLib escribe → se relee para
  verificar → renombrado atómico. Si algo falla, el `.part` se borra y no queda nada a medias.
- **Diccionario de correcciones** editable para nombres propios (p. ej. `米津玄師 → Kenshi Yonezu`),
  porque MeCab no puede adivinar lecturas de nombres de artistas.
- **Normalizar artistas**: después de convertir, junta las formas distintas de un mismo artista,
  artista del álbum o compositor (orden de nombre y apellido, vocales largas, mayúsculas) y
  pregunta cuál usar. Las elegidas se recuerdan (Ajustes → Nombres) y la lista se
  puede exportar e importar en JSON o CSV (Ajustes → Copias).
- **Motores de conversión** (Ajustes → Motor): se activan los que se quieran y se ordenan; cada
  uno convierte lo que puede y deja el resto al siguiente, y si uno en línea falla se omite y
  siguen los demás. Las correcciones propias mandan sobre todos. Disponibles:
  - MeCab en el equipo (por defecto, sin conexión).
  - La web de Google Translate (hay que indicar la URL y el User-Agent, no hay valores por defecto; no es un servicio oficial y Google
    puede bloquearlo).
  - Solo en Windows, Cloud Translation v3 (requiere Google Cloud CLI con `gcloud auth login` y un
    proyecto con la API activada y facturación).

  En listas se espera de 1 a 5 s al azar entre canciones en los motores web. Con los motores en
  línea, el texto japonés que se convierte se envía a ese servicio.
- En los créditos «Personaje (CV. Intérprete)» se deja solo a quien interpreta; el nombre del grupo
  se conserva.
- Avisos cuando un kanji no tiene lectura fiable: se deja tal cual y se indica en el informe.
- Interfaz en español, estilo Fusion, fuentes CJK de respaldo, arrastrar y soltar.

## Instalar / ejecutar

Los paquetes ya construidos están en `dist/`:

| Plataforma | Archivo | Uso |
|---|---|---|
| Windows (portable) | `MetaMusicEditor-2.0.0-windows-x64-portable.zip` | Descomprimir y ejecutar `MetaMusicEditor.exe`. Ajustes en `settings.ini` junto al `.exe`. Incluye `tools/ffmpeg.exe` para el conversor. |
| Windows (instalador) | `MetaMusicEditor-2.0.0-windows-x64-setup.exe` | Instalación por usuario (sin administrador) o para todos. Accesos directos y desinstalador. |
| Linux (Flatpak) | `MetaMusicEditor-2.0.0-x86_64.flatpak` | `flatpak install ./MetaMusicEditor-2.0.0-x86_64.flatpak` y luego `flatpak run io.github.fullops.MetaMusicEditor`. Usa el FFmpeg del runtime de KDE. |
| Linux (AppImage) | `MetaMusicEditor-2.0.0-x86_64.AppImage` | `chmod +x` y ejecutar. Si falta FUSE: `./MetaMusicEditor-2.0.0-x86_64.AppImage --appimage-extract-and-run`. Incluye FFmpeg. |

Notas:

- El **ID de la app** es `io.github.fullops.MetaMusicEditor`. Si publicas un fork, cámbialo
  en `packaging/flatpak/*.yml`, `packaging/linux/*.desktop`, `packaging/linux/*.metainfo.xml`
  y `CMakeLists.txt`.
- El Flatpak pide `--filesystem=home` para poder leer los originales y crear las copias a su
  lado y `--share=network` para consultar MusicBrainz (solo lectura) y, si eliges ese motor, Google
  Translate. El resto de funciones (edición, romaji con MeCab, guardado) funcionan sin conexión.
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

**Ajustes** (`Ctrl+,`), con un menú lateral: **General** (preguntar antes de quitar pistas de la lista y
copia de recuperación automática cada 30 s),
**Apariencia** (tamaño de fuente e iconos, con la tipografía del sistema en uso), **Conversión**
(ruta de FFmpeg; automático por defecto), **Romanización** (estilo, mayúsculas y campos que se
convierten: título, artista, álbum, álbum artist, compositor y comentario; la letra nunca se
convierte automáticamente), **Diccionario** (carpeta del MeCab ipadic), **MusicBrainz**
(contacto para el User-Agent, aplicar automáticamente si hay una única coincidencia fiable,
descargar portada del Cover Art Archive y escribir los IDs de MusicBrainz), **Correcciones**
(tabla de correcciones) y **Copias** (exportar/importar configuración y correcciones).

### Proyectos y recuperación

- **Archivo → Guardar proyecto** (`Ctrl+Shift+S`), **Guardar proyecto como…**, **Abrir
  proyecto…** (`Ctrl+Alt+O`), **Abrir reciente** y **Nuevo proyecto**. Los proyectos usan la
  extensión `.mmproj` (formato binario versionado con escritura atómica).
- Al cerrar con cambios sin guardar, o al abrir/crear otro proyecto, se pregunta **Guardar
  proyecto / No guardar / Cancelar**. La pista seleccionada se recuerda al reabrir.
- El proyecto guarda solo las portadas modificadas o eliminadas; las originales se leen bajo
  demanda de los archivos fuente, así el archivo es pequeño y se abre rápido. Si algún archivo
  original falta, se restauran igualmente los metadatos y se avisa (para exportar audio hará
  falta el archivo).
- **Autoguardado de recuperación**: mientras haya cambios sin guardar se escribe una copia en la
  carpeta de configuración (`recuperacion.mmproj`). Al volver a abrir la aplicación tras un cierre
  inesperado, se ofrece restaurarla o descartarla. Se puede desactivar en **Ajustes → General**;
  al guardar el proyecto o cerrar limpiamente se elimina.
- Los proyectos recientes se guardan en `settings.ini` (máximo 10; se excluyen al exportar la
  configuración). La configuración global (Ajustes) no se guarda dentro del proyecto.

### Listas grandes y portadas bajo demanda

- Al añadir archivos o abrir un proyecto no se leen las portadas de todas las pistas: solo los
  metadatos. Al seleccionar una pista se lee y decodifica su portada tras una pequeña pausa (para
  no leer portadas intermedias si navegas rápido con las flechas) y se guarda una miniatura de
  hasta 320 px en una caché de 16 pistas; las portadas modificadas o eliminadas sí se conservan
  en memoria mientras exista el cambio.
- Al exportar o convertir, el hilo de trabajo lee la portada original de cada archivo justo
  antes de escribirla (una cada vez) y la libera después. En disco no se crean cachés
  persistentes; los proyectos solo añaden las portadas modificadas.
- La primera visita a una pista puede leer la etiqueta de su archivo para obtener la portada
  (imperceptible en SSD; en HDD lento o red puede notarse solo esa primera vez).
- La lista mantiene por pista una caché de detección de japonés y de estado modificado; los
  totales de la barra de estado y los botones se actualizan incrementalmente. A partir de 20
  archivos añadidos de golpe, la lectura se hace en segundo plano con progreso y Cancelar.

### Conversor de formato y FFmpeg

1. Selecciona dos o más pistas para convertir solo la selección; si no, se usan todas las
   cargadas. Pulsa **Convertir formato…**.
2. Elige el formato destino. Las pistas que ya están en ese formato se omiten; si todas lo
   están, **Continuar** se desactiva con el aviso «El formato de destino debe ser distinto del
   de origen». M4A y MP4 se consideran el mismo formato.
3. Elige el perfil simplificado o las opciones avanzadas. La configuración efectiva se muestra
   siempre debajo (p. ej. «MP3 · 320 kbps CBR», «FLAC · compresión nivel 8 (sin pérdida)»). En los
   perfiles simplificados: MP3 320/192/128 kbps CBR, OGG Vorbis calidad 10/6/3, Opus 510/128/64
   kbps, M4A (AAC) 320/192/128 kbps, FLAC compresión 8/5/0 (niveles clásicos 0–8) y WAV PCM
   24 bits / 16 bits / 16 bits a 44,1 kHz. En modo avanzado: CBR o VBR (MP3), bitrate (Opus, AAC),
   calidad Vorbis, nivel de compresión FLAC (0–8), bits PCM (WAV), frecuencia de muestreo y canales
   (mono/estéreo).
4. En el diálogo de destino se reutilizan tus carpetas, nombres y política de colisiones con la
   extensión del formato destino. La conversión muestra una barra de progreso con **Cancelar** y
   un informe final. Las etiquetas y la portada se vuelven a escribir y verificar en el archivo
   convertido; el original nunca se modifica.
5. FFmpeg se busca en este orden: ruta indicada en **Ajustes → Conversión** → `tools/ffmpeg.exe`
   (o `tools/ffmpeg`) junto a la aplicación, incluido en los paquetes → `/usr/bin/ffmpeg` del
   runtime Flatpak → `PATH`. Si no aparece, el diálogo del conversor lo explica y permite elegir
   el ejecutable con **Examinar…**.

**Copias**: en **Ajustes → Copias**, «Exportar configuración…» guarda un JSON con todas las
preferencias (sin correcciones ni rutas/geometría de la última sesión) e «Importar
configuración…» lo valida, pide confirmación y lo aplica al pulsar Guardar. «Exportar
correcciones…» permite JSON o CSV (UTF-8 con BOM, columnas `from,to`); al importar se valida el
archivo y se elige entre reemplazar las existentes o añadir solo las nuevas sin duplicar el
texto original.

### Dónde se guardan los ajustes

| Modo | `settings.ini`, `corrections.json` y copia `recuperacion.mmproj` |
|---|---|
| Windows portable (existe `portable.flag`) | Junto a `MetaMusicEditor.exe` |
| Windows instalado | `%LOCALAPPDATA%\MetaMusicEditor\MetaMusicEditor\` |
| Linux (AppImage / manual) | `~/.config/MetaMusicEditor/MetaMusicEditor/` |
| Linux Flatpak | `~/.var/app/io.github.fullops.MetaMusicEditor/config/MetaMusicEditor/MetaMusicEditor/` |

**Cambio de nombre (1.3.0)**: la app se llamaba antes «Modificador de Metadatos». En la versión
instalada (Windows/Linux, no Flatpak), si al arrancar no existen ajustes con el nombre nuevo y sí
los antiguos (`%LOCALAPPDATA%\ModificadorDeMetadatos\ModificadorDeMetadatos\` o
`~/.config/ModificadorDeMetadatos/ModificadorDeMetadatos/`), se copian una sola vez
`settings.ini` y `corrections.json` a la carpeta nueva. En el **portable** basta copiar esos dos
archivos a la carpeta de la nueva versión (o actualizar en sitio); en **Flatpak** el ID cambió a
`io.github.fullops.MetaMusicEditor`, así que es una app nueva y sus datos quedan en
`~/.var/app/io.github.fullops.MetaMusicEditor/`.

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
- El conversor **recodifica el audio con FFmpeg** (no es un simple cambio de contenedor): al
  convertir de un formato con pérdida a otro se pierde algo de calidad y de pérdida a sin
  pérdida no se recupera la calidad ya perdida (la app lo avisa). M4A usa el codificador AAC
  nativo de FFmpeg; el perfil de máxima calidad solicita 320 kbps, aunque el bitrate real puede
  ser algo menor según el contenido. Opus siempre se guarda a 48 kHz.
- Exportar la configuración no incluye las correcciones (se exportan aparte) ni la geometría de
  la ventana, las últimas carpetas usadas ni los proyectos recientes, que se conservan al
  importar.
- Los proyectos `.mmproj` guardan metadatos y cambios, pero para **exportar audio** de una pista
  hace falta su archivo original en la ruta guardada. Las portadas originales no se duplican en
  el proyecto: se leen del archivo fuente cuando se muestran o al exportar.
- La copia de recuperación se actualiza como máximo cada 30 s: ante un cierre inesperado se puede
  perder lo editado en los últimos segundos (para conservar todo, guarda el proyecto).
- Las listas con miles de pistas siguen cargando en memoria los metadatos de texto de todas ellas
  (unos pocos MB); lo que no se carga es la imagen de la portada salvo la pista seleccionada.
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
tests, Test), **TagLib 2.x**, **MeCab** (los paquetes usan el fork mantenido 0.996.16, que compila `scripts/build_mecab.sh`; para desarrollar sirve el del sistema) y el diccionario ipadic compilado en `data/ipadic`.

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
  libmecab-dev mecab make libutfcpp-dev patchelf zlib1g-dev
bash scripts/build_ipadic.sh
cmake -S . -B build -G Ninja -DCMAKE_BUILD_TYPE=Release
cmake --build build
./build/MetaMusicEditor
```

### Tests

```bash
./build/mm_tests            # Qt Test: detector, kana→romaji, MusicBrainz, exportación, copias y conversor
```

- Las pruebas de exportación y de conversión real usan `ffmpeg` y `ffprobe` (se omiten si no
  están en el `PATH`) y comprueban las etiquetas, la portada y los IDs de MusicBrainz en todos
  los formatos, que el original no cambia y que los perfiles dan la calidad esperada: bitrate
  real de MP3/AAC, tamaño decreciente de OGG, Opus a 510/128/64 kbps y 48 kHz, FLAC sin pérdida
  bit a bit (PCM decodificado idéntico) con los niveles 8 y 5 sin superar en tamaño al nivel 0
  (el más rápido), y WAV de
  24/16 bits con 44,1 kHz solo en el perfil reducido.
- `configTransfer` y `correctionsTransfer` cubren la ida y vuelta de configuración (JSON) y
  correcciones (JSON y CSV con comas, comillas y saltos de línea), la fusión con reemplazar o
  añadir sin duplicados, y que los archivos inválidos se rechacen sin modificar nada.
- `lazyCoversAndCache` comprueba la lectura de etiquetas sin portada, `readCover`, la caché de
  japonés/modificado de `Track`, los cambios con portada diferida y la exportación y conversión
  leyendo la portada del original solo en el hilo de trabajo.
- `projectFileRoundTrip` y `projectFileErrors` cubren el `.mmproj`: metadatos, Unicode, saltos de
  línea, estados, deshacer de conversión y MusicBrainz, portadas modificadas/eliminadas, rutas
  ausentes y rechazo sin tocar la lista actual ante archivos dañados, truncados, magia incorrecta
  o versión futura.
- Las pruebas de MusicBrainz (`mbParser`, `mbGrouping`, `mbScoringAndMapping`) usan fixtures
  JSON en `tests/data/musicbrainz/` y no necesitan red.
- La prueba en vivo contra MusicBrainz (búsqueda, lookup, búsqueda automática de un álbum y
  descarga de portada) está desactivada por defecto: `MM_LIVE_MB=1 ./build/mm_tests mbLive`.
- `mm_gui_tests` (Qt Test con la plataforma `offscreen`) prueba la interfaz: `Ctrl+Tab` /
  `Shift+Tab` / `Ctrl+PgDn` / `Ctrl+PgUp`, `Supr` en la tabla y en el editor, selección
  múltiple, la confirmación al quitar pistas (incluida «No volver a preguntar» y su reactivación
  en Ajustes → General), la tipografía del sistema, los atajos y límites de fuente/iconos, el
  color de acento, el cursor de mano, la portada de 220 px, el mismo ancho de Comentario y Letra,
  las ayudas de formato, la importación/exportación desde Ajustes → Copias, la validación del
  conversor (mismo formato, perfiles y opciones avanzadas), una conversión completa desde la
  interfaz y guardar dos veces seguidas comprobando el estado «Guardado». Además prueba las
  portadas bajo demanda en el editor (con caché de miniaturas), guardar/abrir proyecto con
  portada modificada y estado de conversión, la copia de recuperación (restaurar y descartar), el
  cierre con cambios sin guardar, la importación en segundo plano de más de 20 archivos y una
  lista sintética de **2000 pistas** (carga, 500 cambios de selección y llamadas repetidas a
  `data()` con límites holgados de tiempo). Se ejecuta con
  `QT_QPA_PLATFORM=offscreen ./build/mm_gui_tests` (con `ffmpeg` en el `PATH` para las pruebas
  del conversor).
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
- **FFmpeg incluido**: el script coloca `ffmpeg.exe` en `tools/ffmpeg.exe` dentro de ambos
  paquetes. Usa `FFMPEG_EXE=/ruta/ffmpeg.exe` si ya tienes un binario, o `tools/ffmpeg.exe` en
  el repositorio; si no, descarga una vez la build «essentials» de Gyan (~110 MB) en
  `dist/cache/` y copia su licencia a `licenses/FFmpeg-LICENSE.txt`.

### Flatpak

```bash
flatpak-builder --user --install --force-clean build-flatpak \
    packaging/flatpak/io.github.fullops.MetaMusicEditor.yml
flatpak run io.github.fullops.MetaMusicEditor

# Bundle instalable sin publicar en Flathub:
flatpak-builder --force-clean --repo=repo build-flatpak packaging/flatpak/io.github.fullops.MetaMusicEditor.yml
flatpak build-bundle repo dist/MetaMusicEditor-2.0.0-x86_64.flatpak io.github.fullops.MetaMusicEditor
```

El manifiesto usa `org.kde.Platform`/`org.kde.Sdk` 6.12 y compila utfcpp, TagLib 2.3.2, MeCab,
ipadic (UTF-8) y la aplicación. Requiere el runtime de Flathub. El conversor usa el `ffmpeg` que
ya incluye el runtime de KDE (`/usr/bin/ffmpeg`).

### AppImage

```bash
bash packaging/linux/build_appimage.sh
```

Compila TagLib 2.x en un prefijo local, instala la app en un AppDir, copia `ffmpeg` a
`usr/bin/ffmpeg` (o usa `FFMPEG_BIN=/ruta/ffmpeg`) y usa `linuxdeploy` +
`linuxdeploy-plugin-qt` para producir `dist/MetaMusicEditor-<ver>-x86_64.AppImage` con FFmpeg
y sus bibliotecas incluidas.

## Estructura del proyecto

```
CMakeLists.txt
src/
  main.cpp
  app/        AppPaths (modo portable/instalado, rutas), Settings, ConfigTransfer
              (exportar/importar configuración y correcciones)
  core/       TrackFields, Track, TagIO (TagLib), Exporter (copia segura + ExportWorker),
              Converter (perfiles, argumentos de FFmpeg y ConversionWorker), ProjectFile
              (.mmproj), ImportWorker (lectura de lotes en segundo plano)
  translit/   JapaneseDetector, KanaToRomaji, Romanizer (MeCab)
  musicbrainz/ MusicBrainzTypes, MusicBrainzParser, MusicBrainzClient (red, límite 1/s,
              reintentos), MusicBrainzService (agrupación, puntuación, mapeo)
  ui/         MainWindow, TrackTableModel, TrackEditorWidget, UiTheme (tipografía, escalas,
              azul de acento, cursor de mano), SaveDialog, ConverterDialog, SettingsDialog,
              ReportDialog, MusicBrainzDialog, TaskProgressDialog, RemoveConfirmDialog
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
