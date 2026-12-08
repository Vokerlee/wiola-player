include(headers)

find_package(Threads REQUIRED)

add_library(wiola_control_protocol protocol.cpp parameters.cpp broker.cpp)

add_library(wiola::control_protocol ALIAS wiola_control_protocol)

target_compile_features(wiola_control_protocol PUBLIC cxx_std_23)

target_link_libraries(
    wiola_control_protocol
    PRIVATE Boost::json Threads::Threads wiola::bounded_queue
)

wiola_apply_build_controls(wiola_control_protocol)

add_library(wiola_control_websocket server.cpp)

add_library(wiola::control_websocket ALIAS wiola_control_websocket)

target_link_libraries(
    wiola_control_websocket
    PRIVATE
        wiola::control_protocol
        Boost::beast
        Boost::json
        Boost::uuid
        Threads::Threads
)

if(WIN32)
    target_link_libraries(wiola_control_websocket PRIVATE ws2_32 mswsock bcrypt)
endif()

wiola_target_headers(wiola_control_websocket wiola/remote HEADERS server.hpp)

if(WIN32 AND BUILD_SHARED_LIBS)
    set_target_properties(
        wiola_control_protocol
        wiola_control_websocket
        PROPERTIES WINDOWS_EXPORT_ALL_SYMBOLS ON
    )
endif()

wiola_apply_build_controls(wiola_control_websocket)

if(TARGET wiola_player_control)
    add_library(wiola_remote_control dispatcher.cpp endpoint.cpp)

    add_library(wiola::remote_control ALIAS wiola_remote_control)

    target_compile_features(wiola_remote_control PUBLIC cxx_std_23)

    target_link_libraries(
        wiola_remote_control
        PUBLIC wiola::player_control wiola::control_websocket
        PRIVATE wiola::control_protocol Boost::json
    )

    wiola_target_headers(wiola_remote_control wiola/remote HEADERS endpoint.hpp)

    wiola_apply_build_controls(wiola_remote_control)
endif()

if(WIOLA_BUILD_TESTS)
    include(GoogleTest)

    add_executable(remote_protocol_test tests/protocol_test.cpp)

    target_include_directories(
        remote_protocol_test
        PRIVATE "${CMAKE_CURRENT_SOURCE_DIR}"
    )

    target_link_libraries(
        remote_protocol_test
        PRIVATE wiola::control_protocol Boost::json GTest::gtest_main
    )

    wiola_apply_build_controls(remote_protocol_test)

    gtest_discover_tests(remote_protocol_test)

    if(TARGET wiola_remote_control)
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
            PRIVATE
                wiola::remote_control
                wiola::control_protocol
                Boost::json
                GTest::gtest_main
        )

        wiola_apply_build_controls(remote_dispatcher_test)

        gtest_discover_tests(remote_dispatcher_test)

        add_executable(remote_endpoint_test tests/endpoint_test.cpp)

        target_include_directories(
            remote_endpoint_test
            PRIVATE
                "${CMAKE_CURRENT_SOURCE_DIR}"
                "${PROJECT_SOURCE_DIR}/src"
                "${PROJECT_SOURCE_DIR}/tests"
        )

        target_link_libraries(
            remote_endpoint_test
            PRIVATE
                wiola::remote_control
                wiola::control_protocol
                Boost::beast
                Boost::json
                GTest::gtest_main
        )

        if(WIN32)
            target_link_libraries(remote_endpoint_test PRIVATE ws2_32)
        endif()

        wiola_apply_build_controls(remote_endpoint_test)

        gtest_discover_tests(remote_endpoint_test)
    endif()

    add_executable(remote_broker_test tests/broker_test.cpp)

    target_include_directories(
        remote_broker_test
        PRIVATE "${CMAKE_CURRENT_SOURCE_DIR}"
    )

    target_link_libraries(
        remote_broker_test
        PRIVATE
            wiola::control_protocol
            Boost::json
            GTest::gtest_main
            wiola_test_allocation_failure
    )

    wiola_apply_build_controls(remote_broker_test)

    gtest_discover_tests(remote_broker_test)
    add_executable(remote_server_test tests/server_test.cpp)

    target_include_directories(
        remote_server_test
        PRIVATE "${CMAKE_CURRENT_SOURCE_DIR}"
    )

    target_link_libraries(
        remote_server_test
        PRIVATE
            wiola::control_websocket
            wiola::control_protocol
            Boost::beast
            Boost::json
            GTest::gtest_main
    )

    if(WIN32)
        target_link_libraries(remote_server_test PRIVATE ws2_32)
    endif()

    wiola_apply_build_controls(remote_server_test)

    gtest_discover_tests(remote_server_test)
    if(WIN32 AND BUILD_SHARED_LIBS)
        add_custom_target(wiola_control_test_runtime ALL)

        foreach(
            test
            bounded_queue_test
            remote_protocol_test
            remote_broker_test
            remote_server_test
        )
            add_dependencies(wiola_control_test_runtime ${test})

            add_custom_command(
                TARGET wiola_control_test_runtime
                POST_BUILD
                COMMAND
                    ${CMAKE_COMMAND} -E copy_if_different
                    $<TARGET_RUNTIME_DLLS:${test}> $<TARGET_FILE_DIR:${test}>
                COMMAND_EXPAND_LISTS
            )
        endforeach()
    endif()
endif()
