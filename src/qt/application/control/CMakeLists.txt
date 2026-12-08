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

wiola_add_library(wiola_local_control_host SOURCES local_control_host.cpp)

target_link_libraries(
    wiola_local_control_host
    PUBLIC Qt6::Core wiola::player_control
    PRIVATE wiola::qt_paths
)

if(TARGET wiola_remote_control)
    target_link_libraries(
        wiola_local_control_host
        PRIVATE wiola::remote_control
    )

    target_compile_definitions(
        wiola_local_control_host
        PRIVATE WIOLA_HAS_REMOTE_CONTROL=1
    )

    if(WIOLA_BUILD_TESTS)
        wiola_add_test(
            qt_local_control_host_test
            SOURCES tests/local_control_host_test.cpp
            LIBS
                wiola_local_control_host
                wiola::qt_paths
                wiola_test_allocation_failure
                Boost::beast
                Boost::json
        )

        target_include_directories(
            qt_local_control_host_test
            PRIVATE "${PROJECT_SOURCE_DIR}/src/remote"
        )
    endif()
else()
    target_compile_definitions(
        wiola_local_control_host
        PRIVATE WIOLA_HAS_REMOTE_CONTROL=0
    )
endif()
