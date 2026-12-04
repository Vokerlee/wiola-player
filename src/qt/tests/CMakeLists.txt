wiola_add_test(
    qt_path_adapter_test
    SOURCES path_adapter_test.cpp
    LIBS wiola::qt_paths
)

wiola_add_test(
    qt_queued_delivery_test
    SOURCES queued_delivery_test.cpp
    LIBS wiola::qt_delivery
)

add_subdirectory(compatibility)

wiola_add_test(
    qt_desktop_session_test
    SOURCES desktop_session_test.cpp
    LIBS
        wiola_desktop_session
        wiola_player_application
        wiola::qt_widgets
        wiola::ffmpeg
        Qt6::Test
)

target_link_libraries(qt_desktop_session_test PRIVATE wiola::qt_paths)
