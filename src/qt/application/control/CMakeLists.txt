wiola_add_library(wiola_media_controls SOURCES media_controls.cpp)

target_link_libraries(
    wiola_media_controls
    PUBLIC Qt6::Widgets wiola::player_control wiola::bounded_queue
)

if(WIN32)
    target_sources(wiola_media_controls PRIVATE system_media_windows.cpp)

    target_link_libraries(wiola_media_controls PRIVATE runtimeobject uuid)
else()
    target_sources(wiola_media_controls PRIVATE system_media_fallback.cpp)
endif()

if(WIOLA_BUILD_TESTS)
    wiola_add_test(
        qt_media_controls_test
        SOURCES tests/media_controls_test.cpp
        LIBS wiola_media_controls
    )

    qt_finalize_target(qt_media_controls_test)

    if(WIN32)
        install(
            TARGETS qt_media_controls_test
            RUNTIME
                DESTINATION bin
                COMPONENT wiola_desktop_tests
                EXCLUDE_FROM_ALL
        )
    endif()
endif()
