cmake_minimum_required(VERSION 3.21)

project(MetaMusicEditor VERSION 2.1.0 LANGUAGES CXX)

if(WIN32)
    enable_language(RC)
endif()

set(CMAKE_CXX_STANDARD 20)
set(CMAKE_CXX_STANDARD_REQUIRED ON)
set(CMAKE_CXX_EXTENSIONS OFF)
set(CMAKE_AUTOMOC ON)
set(CMAKE_AUTORCC ON)

if(NOT CMAKE_BUILD_TYPE AND NOT CMAKE_CONFIGURATION_TYPES)
    set(CMAKE_BUILD_TYPE Release CACHE STRING "Tipo de build" FORCE)
endif()

include(GNUInstallDirs)
include(CTest)

# ---------------------------------------------------------------------------
# Dependencias
# ---------------------------------------------------------------------------
find_package(Qt6 6.4 REQUIRED COMPONENTS Widgets Network)

# Busqueda de fugas y errores de memoria (GCC/Clang en Linux):
#   cmake -S . -B build-asan -DMM_SANITIZE=ON
option(MM_SANITIZE "Compilar con AddressSanitizer y LeakSanitizer" OFF)
if(MM_SANITIZE)
    add_compile_options(-fsanitize=address -fno-omit-frame-pointer -g)
    add_link_options(-fsanitize=address)
endif()

# TagLib: primero el paquete CMake (TagLib 2.x), si no pkg-config / find manual.
find_package(TagLib CONFIG QUIET)
if(TagLib_FOUND AND TARGET TagLib::TagLib)
    message(STATUS "TagLib: paquete CMake (TagLib::TagLib)")
else()
    find_path(TAGLIB_INCLUDE_DIR NAMES taglib/tag.h REQUIRED)
    find_library(TAGLIB_LIBRARY NAMES tag taglib REQUIRED)
    add_library(TagLib::TagLib UNKNOWN IMPORTED)
    set_target_properties(TagLib::TagLib PROPERTIES
        IMPORTED_LOCATION "${TAGLIB_LIBRARY}"
        INTERFACE_INCLUDE_DIRECTORIES "${TAGLIB_INCLUDE_DIR}")
    message(STATUS "TagLib: ${TAGLIB_LIBRARY} (cabeceras en ${TAGLIB_INCLUDE_DIR})")
endif()

# MeCab (analizador morfologico para kanji -> lectura).
find_path(MECAB_INCLUDE_DIR NAMES mecab.h REQUIRED)
find_library(MECAB_LIBRARY NAMES mecab libmecab REQUIRED)
add_library(MeCab::MeCab UNKNOWN IMPORTED)
set_target_properties(MeCab::MeCab PROPERTIES
    IMPORTED_LOCATION "${MECAB_LIBRARY}"
    INTERFACE_INCLUDE_DIRECTORIES "${MECAB_INCLUDE_DIR}")
message(STATUS "MeCab: ${MECAB_LIBRARY} (cabeceras en ${MECAB_INCLUDE_DIR})")

# ---------------------------------------------------------------------------
# Nucleo + interfaz (biblioteca estatica)
# ---------------------------------------------------------------------------
set(MM_SOURCES
    src/core/TrackFields.cpp
    src/core/TagIO.cpp
    src/core/Exporter.cpp
    src/core/Converter.cpp
    src/core/ProjectFile.cpp
    src/core/ArtistNormalizer.cpp
    src/core/ImportWorker.cpp
    src/translit/JapaneseDetector.cpp
    src/translit/KanaToRomaji.cpp
    src/translit/Romanizer.cpp
    src/translit/GoogleRomanizer.cpp
    src/translit/ArtistCredits.cpp
    src/translit/RomanizationChain.cpp
    src/app/AppPaths.cpp
    src/app/Settings.cpp
    src/app/LanguageController.cpp
    src/app/ConfigTransfer.cpp
    src/musicbrainz/MusicBrainzTypes.cpp
    src/musicbrainz/MusicBrainzParser.cpp
    src/musicbrainz/MusicBrainzClient.cpp
    src/musicbrainz/MusicBrainzService.cpp
    src/ui/TrackTableModel.cpp
    src/ui/AdaptiveLayout.cpp
    src/ui/TrackEditorWidget.cpp
    src/ui/UiTheme.cpp
    src/ui/UiIcons.cpp
    src/ui/TrackListDelegate.cpp
    src/ui/TaskProgressDialog.cpp
    src/ui/RemoveConfirmDialog.cpp
    src/ui/SaveDialog.cpp
    src/ui/ReportDialog.cpp
    src/ui/SettingsDialog.cpp
    src/ui/NormalizeDialog.cpp
    src/ui/MusicBrainzController.cpp
    src/ui/MusicBrainzDialog.cpp
    src/ui/ConverterDialog.cpp
    src/ui/MainWindow.cpp
    src/ui/ProjectController.cpp
    src/ui/ExportController.cpp
    src/ui/MainWindowMusicBrainz.cpp
)

set(MM_HEADERS
    src/core/TrackFields.h
    src/core/Track.h
    src/core/TagIO.h
    src/core/Exporter.h
    src/core/Converter.h
    src/core/ProjectFile.h
    src/core/ArtistNormalizer.h
    src/core/Duplicates.h
    src/core/WinPath.h
    src/core/ImportWorker.h
    src/translit/JapaneseDetector.h
    src/translit/RomanizationTypes.h
    src/translit/KanaToRomaji.h
    src/translit/Romanizer.h
    src/translit/GoogleRomanizer.h
    src/translit/ArtistCredits.h
    src/translit/RomanizationChain.h
    src/translit/EngineList.h
    src/translit/Pause.h
    src/app/AppPaths.h
    src/app/Settings.h
    src/app/I18n.h
    src/app/LanguageController.h
    src/app/ConfigTransfer.h
    src/musicbrainz/MusicBrainzTypes.h
    src/musicbrainz/MusicBrainzParser.h
    src/musicbrainz/MusicBrainzClient.h
    src/musicbrainz/MusicBrainzService.h
    src/ui/TrackTableModel.h
    src/ui/AdaptiveLayout.h
    src/ui/TrackEditorWidget.h
    src/ui/UiTheme.h
    src/ui/UiIcons.h
    src/ui/TrackListDelegate.h
    src/ui/TaskProgressDialog.h
    src/ui/RemoveConfirmDialog.h
    src/ui/SaveDialog.h
    src/ui/ReportDialog.h
    src/ui/SettingsDialog.h
    src/ui/NormalizeDialog.h
    src/ui/BackgroundCall.h
    src/ui/ListTools.h
    src/ui/LetterIndex.h
    src/ui/ProgressCount.h
    src/ui/MusicBrainzController.h
    src/ui/MusicBrainzDialog.h
    src/ui/ConverterDialog.h
    src/ui/MainWindow.h
    src/ui/ControllerHost.h
    src/ui/CoverLabel.h
    src/ui/ProjectController.h
    src/ui/ExportController.h
)

add_library(mm STATIC ${MM_SOURCES} ${MM_HEADERS})

# Un CSV por idioma; basta con dejarlo en la carpeta para que se incluya.
file(GLOB MM_LANGUAGES CONFIGURE_DEPENDS "${CMAKE_CURRENT_SOURCE_DIR}/resources/i18n/*.csv")
qt_add_resources(mm mm_i18n PREFIX "/i18n" BASE "resources/i18n" FILES ${MM_LANGUAGES})

target_include_directories(mm PUBLIC "${CMAKE_CURRENT_SOURCE_DIR}/src")
target_link_libraries(mm PUBLIC Qt6::Widgets Qt6::Network TagLib::TagLib MeCab::MeCab)
target_compile_definitions(mm PUBLIC APP_VERSION="${PROJECT_VERSION}")

if(MSVC)
    target_compile_options(mm PUBLIC /utf-8 /W3)
else()
    target_compile_options(mm PUBLIC -Wall -Wextra)
endif()

# ---------------------------------------------------------------------------
# Ejecutable
# ---------------------------------------------------------------------------
add_executable(MetaMusicEditor WIN32
    src/main.cpp
    resources/app.qrc
)

if(WIN32)
    target_sources(MetaMusicEditor PRIVATE resources/app.rc)
endif()

target_link_libraries(MetaMusicEditor PRIVATE mm)

# En el build de desarrollo: diccionario junto al ejecutable y marcador de modo
# portable (los ajustes se guardan en config.ini al lado del .exe).
add_custom_command(TARGET MetaMusicEditor POST_BUILD
    COMMAND ${CMAKE_COMMAND} -E copy_directory
        "${CMAKE_CURRENT_SOURCE_DIR}/data/ipadic"
        "$<TARGET_FILE_DIR:MetaMusicEditor>/data/ipadic"
    COMMAND ${CMAKE_COMMAND} -E touch "$<TARGET_FILE_DIR:MetaMusicEditor>/portable.flag"
    COMMENT "Copiando diccionario ipadic junto al ejecutable"
)

# ---------------------------------------------------------------------------
# Instalacion (CMake install)
# ---------------------------------------------------------------------------
if(WIN32)
    install(TARGETS MetaMusicEditor RUNTIME DESTINATION .)
    install(DIRECTORY data/ipadic DESTINATION data)
else()
    install(TARGETS MetaMusicEditor RUNTIME DESTINATION ${CMAKE_INSTALL_BINDIR})
    # Diccionario ipadic (si existe en data/ipadic; en Flatpak lo instala el
    # modulo ipadic del manifiesto y aqui solo se copian README/mecabrc).
    install(DIRECTORY data/ipadic DESTINATION ${CMAKE_INSTALL_DATADIR}/MetaMusicEditor)
    install(FILES packaging/linux/io.github.fullops.MetaMusicEditor.desktop
            DESTINATION ${CMAKE_INSTALL_DATADIR}/applications)
    install(FILES packaging/linux/io.github.fullops.MetaMusicEditor.metainfo.xml
            DESTINATION ${CMAKE_INSTALL_DATADIR}/metainfo)
    install(FILES resources/icons/app.png
            DESTINATION ${CMAKE_INSTALL_DATADIR}/icons/hicolor/256x256/apps
            RENAME io.github.fullops.MetaMusicEditor.png)
endif()

# ---------------------------------------------------------------------------
# Tests
# ---------------------------------------------------------------------------
if(BUILD_TESTING)
    find_package(Qt6 6.4 QUIET COMPONENTS Test)
    if(Qt6Test_FOUND AND EXISTS "${CMAKE_CURRENT_SOURCE_DIR}/tests/tst_core.cpp")
        add_executable(mm_tests tests/tst_core.cpp)
        target_link_libraries(mm_tests PRIVATE mm Qt6::Test)
        target_compile_definitions(mm_tests PRIVATE
            MM_TEST_DICT_DIR="${CMAKE_CURRENT_SOURCE_DIR}/data/ipadic"
            MM_TEST_DATA_DIR="${CMAKE_CURRENT_SOURCE_DIR}/tests/data")
        add_test(NAME mm_tests COMMAND mm_tests)
        set_tests_properties(mm_tests PROPERTIES
            ENVIRONMENT "QT_QPA_PLATFORM=offscreen")

        # Utilidad de desarrollo para capturas offscreen de la interfaz.
        if(EXISTS "${CMAKE_CURRENT_SOURCE_DIR}/tests/uiprobe.cpp")
            add_executable(mm_uiprobe tests/uiprobe.cpp)
            target_link_libraries(mm_uiprobe PRIVATE mm)
        endif()

        # Pruebas de interfaz (navegacion, Suprimir, guardar repetido).
        if(EXISTS "${CMAKE_CURRENT_SOURCE_DIR}/tests/tst_gui.cpp")
            add_executable(mm_gui_tests tests/tst_gui.cpp)
            target_link_libraries(mm_gui_tests PRIVATE mm Qt6::Test)
            target_compile_definitions(mm_gui_tests PRIVATE
                MM_TEST_DATA_DIR="${CMAKE_CURRENT_SOURCE_DIR}/tests/data"
                MM_SOURCE_DIR="${CMAKE_CURRENT_SOURCE_DIR}")
            add_test(NAME mm_gui_tests COMMAND mm_gui_tests)
            set_tests_properties(mm_gui_tests PROPERTIES
                ENVIRONMENT "QT_QPA_PLATFORM=offscreen")
        endif()
    else()
        message(STATUS "Tests deshabilitados (falta Qt6::Test o tests/tst_core.cpp)")
    endif()
endif()
