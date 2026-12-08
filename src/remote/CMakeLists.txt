include(headers)

add_library(wiola_remote_control protocol.cpp dispatcher.cpp broker.cpp)

add_library(wiola::remote_control ALIAS wiola_remote_control)

target_compile_features(wiola_remote_control PUBLIC cxx_std_23)

target_link_libraries(
    wiola_remote_control
    PUBLIC wiola::player_control
    PRIVATE Boost::json wiola::bounded_queue
)

wiola_apply_build_controls(wiola_remote_control)

if(WIOLA_BUILD_TESTS)
    add_executable(remote_protocol_test tests/protocol_test.cpp)

    target_include_directories(
        remote_protocol_test
        PRIVATE "${CMAKE_CURRENT_SOURCE_DIR}"
    )

    target_link_libraries(
        remote_protocol_test
        PRIVATE wiola::remote_control Boost::json GTest::gtest_main
    )

    wiola_apply_build_controls(remote_protocol_test)

    include(GoogleTest)

    gtest_discover_tests(remote_protocol_test)
endif()

if(WIOLA_BUILD_TESTS)
    add_executable(remote_dispatcher_test tests/dispatcher_test.cpp)

    target_include_directories(
        remote_dispatcher_test
        PRIVATE
            "${CMAKE_CURRENT_SOURCE_DIR}"
            "${PROJECT_SOURCE_DIR}/src"
            "${PROJECT_SOURCE_DIR}/tests"
    )

    target_link_libraries(
        remote_dispatcher_test
        PRIVATE wiola::remote_control Boost::json GTest::gtest_main
    )

    wiola_apply_build_controls(remote_dispatcher_test)

    gtest_discover_tests(remote_dispatcher_test)
endif()

if(WIOLA_BUILD_TESTS)
    add_executable(remote_broker_test tests/broker_test.cpp)

    target_include_directories(
        remote_broker_test
        PRIVATE "${CMAKE_CURRENT_SOURCE_DIR}"
    )

    target_link_libraries(
        remote_broker_test
        PRIVATE
            wiola::remote_control
            Boost::json
            GTest::gtest_main
            wiola_test_allocation_failure
    )

    wiola_apply_build_controls(remote_broker_test)

    gtest_discover_tests(remote_broker_test)
endif()
