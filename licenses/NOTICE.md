# Componentes de terceros

MetaMusic Editor se distribuye bajo **GPL-3.0-or-later** (ver `GPL-3.0.txt`).
Incluye o enlaza los siguientes componentes de terceros:

| Componente | Uso | Licencia | Archivo(s) |
|---|---|---|---|
| Qt 6 (QtCore, QtGui, QtWidgets, plugins) | Interfaz gráfica | LGPL-3.0 (enlace dinámico) | https://www.qt.io/licensing/open-source-lgpl-obligations |
| TagLib 2.x | Lectura/escritura de etiquetas | LGPL-2.1 o MPL-1.1 (a elección) | `TagLib-COPYING.LGPL.txt`, `TagLib-COPYING.MPL.txt` |
| MeCab 0.996 | Análisis morfológico japonés | GPL / LGPL / BSD (triple; se usa BSD) | `MeCab-COPYING.txt`, `MeCab-BSD.txt`, `MeCab-LGPL.txt`, `MeCab-GPL.txt` |
| ipadic 2.7.0 (compilado a UTF-8) | Diccionario de MeCab | Condiciones tipo ICOT (permisiva) | `ipadic-COPYING.txt`, `ipadic-AUTHORS.txt` |
| zlib (`libz-1.dll`) | Dependencia de TagLib | zlib License | https://zlib.net/zlib_license.html |
| libiconv (`libiconv-2.dll`) | Dependencia de MeCab | LGPL-2.1 | https://www.gnu.org/licenses/old-licenses/lgpl-2.1.html |
| GNU libstdc++ / libgcc / libwinpthread | Runtime del compilador (Windows) | GPL con excepción de enlazado GCC | https://gcc.gnu.org/onlinedocs/libstdc++/manual/license.html |
| FFmpeg (`tools/ffmpeg.exe` en Windows; `ffmpeg` en AppImage/Flatpak) | Conversor de formato de audio | GPL-3.0 (build «essentials» de Gyan en Windows); en Linux, según la build del sistema (LGPL-2.1+/GPL) | `FFmpeg-LICENSE.txt` (Windows), https://ffmpeg.org/legal.html, https://www.gyan.dev/ffmpeg/builds/ |

Las DLL de Qt se distribuyen sin modificar y enlazadas dinámicamente; los textos de las
licencias aplicables están disponibles en la carpeta `licenses/` de cada paquete y en las
direcciones indicadas. El código fuente de esta aplicación está disponible bajo GPL-3.0-or-later.

FFmpeg se ejecuta como proceso externo (no se enlaza con la aplicación) para el conversor de
formato. En Windows se incluye sin modificar el binario `ffmpeg.exe` de la build «essentials»
de Gyan (licencia GPL-3.0; su código fuente y cómo obtenerlo se explican en
https://ffmpeg.org/download.html y https://www.gyan.dev/ffmpeg/builds/). En Linux se usa el
FFmpeg distribuido con el sistema, con el runtime de KDE (Flatpak) o empaquetado en el AppImage.
