include(headers)

add_library(
    wiola_player_control
    player_control.cpp
    completion_history.cpp
    control_observers.cpp
    catalog_control.cpp
    queue_control.cpp
    preset_control.cpp
)

add_library(wiola::player_control ALIAS wiola_player_control)

target_compile_features(wiola_player_control PUBLIC cxx_std_23)

target_link_libraries(
    wiola_player_control
    PUBLIC
        wiola::playback_service
        wiola::shared_callback
        wiola::catalog_search
        wiola::queue_workflow
        wiola::playlist_commands
)

wiola_apply_build_controls(wiola_player_control)

wiola_target_headers(
    wiola_player_control
    wiola/app/control
    HEADERS
        control_types.hpp
        player_control.hpp
        completion_history.hpp
        control_observers.hpp
        catalog_control.hpp
        queue_control.hpp
        preset_control.hpp
)

if(BUILD_TESTING)
    add_executable(player_control_consumer_test tests/consumer.cpp)

    target_link_libraries(
        player_control_consumer_test
        PRIVATE wiola::player_control
    )

    target_include_directories(
        player_control_consumer_test
        PRIVATE "${PROJECT_SOURCE_DIR}/tests"
    )

    wiola_apply_build_controls(player_control_consumer_test)

    add_test(NAME PlayerControl.Consumer COMMAND player_control_consumer_test)
endif()

if(WIOLA_BUILD_TESTS)
    add_executable(
        app_player_control_test
        tests/player_control_test.cpp
        tests/volume_test.cpp
        tests/options_test.cpp
        tests/completion_test.cpp
        tests/observers_test.cpp
        tests/catalog_test.cpp
        tests/playlist_query_test.cpp
        tests/queue_query_test.cpp
        tests/queue_open_test.cpp
        tests/saved_playback_test.cpp
        tests/queue_append_test.cpp
        tests/queue_remove_test.cpp
        tests/queue_clear_test.cpp
        tests/playlist_edit_test.cpp
        tests/preset_test.cpp
    )

    target_link_libraries(
        app_player_control_test
        PRIVATE wiola::player_control GTest::gtest_main
    )

    target_include_directories(
        app_player_control_test
        PRIVATE "${PROJECT_SOURCE_DIR}/tests"
    )

    wiola_apply_build_controls(app_player_control_test)

    include(GoogleTest)

    gtest_discover_tests(app_player_control_test)
endif()

if(WIOLA_BUILD_BENCHMARKS)
    wiola_add_benchmark(
        player_control_benchmark
        SOURCES tests/benchmark.cpp
        LIBS wiola::player_control
    )
endif()
