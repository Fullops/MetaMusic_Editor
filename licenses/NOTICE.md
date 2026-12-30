# Componentes de terceros

MetaMusic Editor se distribuye bajo **GPL-3.0-or-later** (ver `GPL-3.0.txt`).
Incluye o enlaza los siguientes componentes de terceros:

| Componente | Uso | Licencia | Archivo(s) |
|---|---|---|---|
| Qt 6 (QtCore, QtGui, QtWidgets, plugins) | Interfaz gráfica | LGPL-3.0 (enlace dinámico) | https://www.qt.io/licensing/open-source-lgpl-obligations |
| TagLib 2.x | Lectura/escritura de etiquetas | LGPL-2.1 o MPL-1.1 (a elección) | `TagLib-COPYING.LGPL.txt`, `TagLib-COPYING.MPL.txt` |
| MeCab 0.996.16 ([fork mantenido](https://github.com/shogo82148/mecab); en Flatpak, AppImage y Windows) | Análisis morfológico japonés | GPL / LGPL / BSD (triple; se usa BSD) | `MeCab-COPYING.txt`, `MeCab-BSD.txt`, `MeCab-LGPL.txt`, `MeCab-GPL.txt` |
| ipadic 2.7.0 (compilado a UTF-8) | Diccionario de MeCab | Condiciones tipo ICOT (permisiva) | `ipadic-COPYING.txt`, `ipadic-AUTHORS.txt` |
| zlib (`libz-1.dll`) | Dependencia de TagLib | zlib License | https://zlib.net/zlib_license.html |
| libiconv (`libiconv-2.dll`) | Dependencia de MeCab | LGPL-2.1 | https://www.gnu.org/licenses/old-licenses/lgpl-2.1.html |
| GNU libstdc++ / libgcc / libwinpthread | Runtime del compilador (Windows) | GPL con excepción de enlazado GCC | https://gcc.gnu.org/onlinedocs/libstdc++/manual/license.html |
| ICU | Unicode, usado por Qt | Unicode/ICU License | https://github.com/unicode-org/icu/blob/main/LICENSE |
| FreeType | Fuentes (Qt) | FTL o GPL-2.0+ (se usa FTL) | https://freetype.org/license.html |
| HarfBuzz | Composición de texto (Qt) | MIT | https://github.com/harfbuzz/harfbuzz |
| Graphite2 | Composición de texto (HarfBuzz) | LGPL-2.1+ | https://github.com/silnrsi/graphite |
| GLib y gettext (libintl) | Dependencias de Qt/HarfBuzz | LGPL-2.1+ | https://gitlab.gnome.org/GNOME/glib |
| PCRE2 | Expresiones regulares (Qt) | BSD-3-Clause | https://pcre.org/ |
| double-conversion | Números (Qt) | BSD-3-Clause | https://github.com/google/double-conversion |
| libb2 | BLAKE2 (Qt) | CC0-1.0 | https://blake2.net/ |
| md4c | Markdown (Qt) | MIT | https://github.com/mity/md4c |
| libffi | Dependencia de GLib | MIT | https://sourceware.org/libffi |
| libpng | Imágenes PNG | libpng License | http://www.libpng.org/pub/png/libpng.html |
| libjpeg-turbo | Imágenes JPEG | IJG / BSD-3-Clause / zlib. «This software is based in part on the work of the Independent JPEG Group.» | https://libjpeg-turbo.org/ |
| bzip2, Brotli, Zstandard, XZ (liblzma), libdeflate | Compresión | bzip2 (tipo BSD), MIT, BSD-3-Clause, 0BSD, MIT | — |
| libtiff, libwebp, Lerc, JBIG-KIT | Formatos de imagen (solo si el paquete los incluye) | libtiff (tipo BSD), BSD-3-Clause, Apache-2.0, GPL-2.0 | — |
| FFmpeg (`tools/ffmpeg.exe` en Windows; `ffmpeg` en AppImage/Flatpak) | Conversor de formato de audio | GPL-3.0 (build «essentials» de Gyan en Windows); en Linux, según la build del sistema (LGPL-2.1+/GPL) | `FFmpeg-LICENSE.txt` (Windows), https://ffmpeg.org/legal.html, https://www.gyan.dev/ffmpeg/builds/ |

En el paquete de Windows, `licenses/third-party/` contiene los textos de licencia que
acompañan a cada biblioteca de MSYS2 incluida.

Las DLL de Qt se distribuyen sin modificar y enlazadas dinámicamente; los textos de las
licencias aplicables están disponibles en la carpeta `licenses/` de cada paquete y en las
direcciones indicadas. El código fuente de esta aplicación está disponible bajo GPL-3.0-or-later.

FFmpeg se ejecuta como proceso externo (no se enlaza con la aplicación) para el conversor de
formato. En Windows se incluye sin modificar el binario `ffmpeg.exe` de la build «essentials»
de Gyan, versión 9.1 (licencia GPL-3.0), compilada a partir de
https://github.com/FFmpeg/FFmpeg/commit/74e4393595. Las bibliotecas que enlaza de forma
estática (x264, x265 y otras) figuran en el README de la build,
https://github.com/GyanD/codexffmpeg/releases/tag/9.1; su código fuente también forma parte del
«código fuente correspondiente» que exige la GPL a quien redistribuye el binario. En Linux se usa el
FFmpeg distribuido con el sistema, con el runtime de KDE (Flatpak) o empaquetado en el AppImage.
