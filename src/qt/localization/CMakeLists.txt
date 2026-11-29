# Translation generators execute on the build host, including in Windows cross-builds.
# Qt supplies the host CMake directory, including its native multiarch layout.
find_package(
    Qt6LinguistTools
    CONFIG
    REQUIRED
    HINTS "${QT_HOST_PATH_CMAKE_DIR}/Qt6LinguistTools"
    NO_CMAKE_FIND_ROOT_PATH
)

wiola_add_library(
    wiola_localization
    SOURCES language_catalog.cpp localization.cpp text.cpp
)

set_target_properties(wiola_localization PROPERTIES AUTOMOC ON)

wiola_add_library(wiola_localization_widgets SOURCES language_menu.cpp)

target_link_libraries(wiola_localization PUBLIC Qt6::Core)

target_link_libraries(
    wiola_localization_widgets
    PUBLIC wiola_localization Qt6::Widgets
)

file(
    GLOB catalogs
    CONFIGURE_DEPENDS
    "${CMAKE_CURRENT_SOURCE_DIR}/translations/wiola_*.ts"
)

qt6_add_lrelease(
    wiola_localization
    TS_FILES ${catalogs}
    QM_FILES_OUTPUT_VARIABLE compiled_catalogs
    OPTIONS -nounfinished
)

# Catalogs must also load in minimal QtCore SDKs without optional compression features.
qt6_add_resources(
    wiola_localization
    wiola_translations
    PREFIX "/wiola/i18n"
    BASE "${CMAKE_CURRENT_BINARY_DIR}"
    FILES ${compiled_catalogs}
    OPTIONS --no-compress
)

# Use the imported host tool; a cross-compiled qmake must never execute here.
get_target_property(host_qmake Qt6::qmake LOCATION)

execute_process(
    COMMAND "${host_qmake}" -query QT_INSTALL_TRANSLATIONS
    OUTPUT_VARIABLE qt_catalog_directory
    OUTPUT_STRIP_TRAILING_WHITESPACE
    COMMAND_ERROR_IS_FATAL ANY
)

set(qt_catalogs)

foreach(catalog IN LISTS catalogs)
    get_filename_component(language "${catalog}" NAME_WE)
    string(REGEX REPLACE "^wiola_" "" language "${language}")
    set(qt_catalog "${qt_catalog_directory}/qtbase_${language}.qm")

    if(EXISTS "${qt_catalog}")
        list(APPEND qt_catalogs "${qt_catalog}")
    endif()
endforeach()

if(qt_catalogs)
    target_compile_definitions(
        wiola_localization
        PRIVATE WIOLA_HAS_QT_TRANSLATIONS
    )

    qt6_add_resources(
        wiola_localization
        wiola_qt_translations
        PREFIX "/wiola/i18n/qt"
        BASE "${qt_catalog_directory}"
        FILES ${qt_catalogs}
        OPTIONS --no-compress
    )
endif()

set(translation_sources
    "${CMAKE_CURRENT_SOURCE_DIR}"
    "${CMAKE_CURRENT_SOURCE_DIR}/../widgets"
    "${CMAKE_CURRENT_SOURCE_DIR}/../application"
)

# Source-language text already lives in C++; only its plural forms need a catalog.
set(source_catalog "${CMAKE_CURRENT_SOURCE_DIR}/translations/wiola_en.ts")
set(translated_catalogs ${catalogs})
list(REMOVE_ITEM translated_catalogs "${source_catalog}")

# lupdate's CLI scans directories; its project-file mode expects individual files.
add_custom_target(
    wiola_localization_lupdate
    COMMAND
        Qt6::lupdate -I "${PROJECT_SOURCE_DIR}/src" ${translation_sources}
        -no-obsolete -ts ${translated_catalogs}
    COMMAND
        Qt6::lupdate -I "${PROJECT_SOURCE_DIR}/src" ${translation_sources}
        -pluralonly -no-obsolete -ts "${source_catalog}"
    VERBATIM
)

if(WIOLA_BUILD_TESTS)
    wiola_add_test(
        gui_localization_test
        SOURCES tests/localization_test.cpp
        LIBS wiola_localization_widgets Qt6::Test
    )

    qt6_add_resources(
        gui_localization_test
        wiola_translation_sources
        PREFIX "/wiola/catalog-tests"
        BASE "${CMAKE_CURRENT_SOURCE_DIR}/translations"
        FILES ${catalogs}
        OPTIONS --no-compress
    )

    wiola_add_test(
        gui_language_switch_test
        SOURCES tests/language_switch_test.cpp
        LIBS
            wiola::qt_widgets
            wiola_playback_preferences
            wiola::ffmpeg
            wiola::local_media
            wiola::qt_paths
            Qt6::Test
    )
endif()
