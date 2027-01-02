# MetaMusic Editor

**Organiza la información de tus canciones en Windows y Linux.** Edita títulos, artistas, álbumes y portadas, convierte nombres escritos en Kanji a Romaji y transforma tus archivos de audio a otros formatos.

| Antes                                                       | Después de pulsar **Romaji**                                              |
| :---------------------------------------------------------- | :------------------------------------------------------------------------ |
| ![Canciones con nombres en japonés](docs/captura-antes.png) | ![Las mismas canciones convertidas a romaji](docs/captura-convertido.png) |

## ¿Qué puedes hacer?

- **Editar los metadatos de tus canciones:** modifica el título, artista, álbum, artista del álbum, compositor, género, año, número de pista y disco, comentario, letra y portada.
- **Convertir nombres japoneses a romaji:** transforma kana y kanji a romaji, ya sea en una canción individual o en todas a la vez. Puedes revisar el resultado y deshacer los cambios antes de guardar.
- **Completar información desde internet:** busca álbumes en [MusicBrainz](https://musicbrainz.org), una base de datos musical libre, y descarga sus portadas. No necesitas una cuenta.
- **Unificar artistas:** normaliza los nombres de un mismo artista cuando aparecen escritos de diferentes formas.
- **Organizar tus archivos:** crea carpetas por artista y álbum, y asigna nombres a los archivos como `01. Título.flac` o según el formato que prefieras.
- **Convertir formatos de audio:** transforma tus canciones a MP3, FLAC, WAV, OGG, Opus o M4A, conservando los metadatos y las portadas.
- **Guardar y recuperar proyectos:** conserva tu trabajo para continuarlo más adelante. La aplicación también mantiene una copia de recuperación en caso de cierre inesperado.

Compatible con archivos **MP3, FLAC, WAV, OGG, Opus y M4A/MP4**. La interfaz está disponible en **español e inglés** y admite tema claro u oscuro según la configuración de tu sistema.

## Instalación

Descarga la versión correspondiente a tu sistema operativo desde [Releases](https://github.com/Fullops/MetaMusic_Editor/releases).

| Sistema               | Archivo                      | Cómo abrirlo                                                                             |
| :-------------------- | :--------------------------- | :--------------------------------------------------------------------------------------- |
| Windows (recomendado) | `…-windows-x64-setup.exe`    | Ejecuta el instalador y sigue las instrucciones. No necesitas permisos de administrador. |
| Windows (portable)    | `…-windows-x64-portable.zip` | Descomprime el archivo y ejecuta `MetaMusicEditor.exe`.                                  |
| Linux (AppImage)      | `…-x86_64.AppImage`          | Concede permisos de ejecución y abre el archivo.                                         |
| Linux (Flatpak)       | `…-x86_64.flatpak`           | Ejecuta `flatpak install ./NOMBRE-DEL-ARCHIVO.flatpak`.                                  |

## Primeros pasos

1. **Añade tus canciones:** utiliza el botón **Añadir** o arrastra archivos y carpetas directamente a la ventana.
2. **Selecciona una canción:** elige un elemento de la lista y edita sus metadatos en el panel derecho.
3. **Convierte los nombres japoneses:** si la canción contiene texto en japonés, pulsa **Romaji** para realizar la conversión.
4. **Completa la información:** pulsa **MusicBrainz** para buscar los datos y las portadas disponibles.
5. **Guarda los cambios:** pulsa **Guardar**, selecciona la ubicación y confirma la operación. La aplicación generará los archivos nuevos.

Los filtros de la parte superior permiten organizar la revisión de tu biblioteca:

- **Todas:** muestra todas las canciones.
- **Japonés:** muestra las canciones identificadas con texto japonés.
- **Modificadas:** muestra las canciones que tienen cambios pendientes.
- **Sin cambios:** muestra las canciones que no han sido modificadas.

Si ordenas la lista por archivo, título, artista o álbum, aparece a su lado un índice de letras: pulsa una para saltar a ella. La letra marcada indica en qué parte de la lista estás.

Si prefieres una lista más ligera, puedes ocultar las portadas en **Ajustes → Apariencia**.

## Atajos de teclado

| Atajo                            | Acción                                              |
| :------------------------------- | :-------------------------------------------------- |
| `Ctrl` + `O`                     | Añadir archivos                                     |
| `Ctrl` + `Shift` + `O`           | Añadir una carpeta                                  |
| `Ctrl` + `F`                     | Buscar en la lista                                  |
| `Ctrl` + `Tab` / `Shift` + `Tab` | Canción siguiente / anterior                        |
| `Ctrl` + `R`                     | Convertir a romaji                                  |
| `Ctrl` + `M`                     | Buscar en MusicBrainz                               |
| `Ctrl` + `S`                     | Guardar como archivos nuevos                        |
| `Ctrl` + `Shift` + `S`           | Guardar el proyecto                                 |
| `Supr`                           | Quitar de la lista (no elimina el archivo original) |
| `Ctrl` + `+` / `Ctrl` + `-`      | Aumentar / reducir el tamaño de letra               |
| `Ctrl` + `,`                     | Abrir los ajustes                                   |

## Preguntas frecuentes

**¿Puedo dañar mis canciones originales?**

No. La aplicación genera archivos nuevos y no sobrescribe los archivos cargados. Sin embargo, al convertir el formato, el audio de la copia se vuelve a codificar. Si conviertes entre formatos con pérdida, como MP3, puede producirse una reducción adicional de calidad.

**¿La conversión a romaji es exacta?**

No siempre. Los nombres propios japoneses pueden tener diferentes lecturas, por lo que es recomendable revisar el resultado. Puedes guardar tus propias correcciones en **Ajustes → Correcciones** para que se apliquen en futuras conversiones. Utiliza `Ctrl` + `N` para añadir una fila.

**¿Necesito conexión a internet?**

No para las funciones principales. La conexión solo es necesaria para consultar MusicBrainz y utilizar los traductores en línea, que son opcionales. Puedes editar metadatos, convertir a romaji, transformar formatos y guardar archivos sin conexión.

**¿Se envía información a servicios externos?**

Al realizar búsquedas en MusicBrainz, se envían los títulos y artistas consultados. Si activas un traductor en línea, también se envía el texto japonés que deseas convertir. Los archivos de audio no se suben a estos servicios.

**¿Cómo puedo cambiar el idioma?**

Ingresa a **Ajustes → General → Idioma** y selecciona el idioma deseado. El cambio se aplica al volver a abrir la aplicación.

Por defecto, se utiliza el idioma del sistema. Si no es español, la aplicación utiliza inglés.

## Colaborar

- **Traducir la aplicación:** no necesitas conocimientos de programación. Consulta la [guía para traductores](resources/i18n/README.md).
- **Compilar o modificar el programa:** consulta la [documentación técnica](docs/DESARROLLO.md).

## Licencia

Software libre distribuido bajo la licencia [GPL-3.0](LICENSE) o cualquier versión posterior.

Los componentes de terceros y sus respectivas licencias se encuentran documentados en [licenses/NOTICE.md](licenses/NOTICE.md).
