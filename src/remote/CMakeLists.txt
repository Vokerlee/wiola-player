include(headers)

add_library(
    wiola_control_protocol
    protocol.cpp
    parameters.cpp
    reply.cpp
    response_array.cpp
)

add_library(wiola::control_protocol ALIAS wiola_control_protocol)

target_compile_features(wiola_control_protocol PUBLIC cxx_std_23)

target_link_libraries(wiola_control_protocol PUBLIC Boost::json)

wiola_target_headers(
    wiola_control_protocol
    wiola/remote
    HEADERS protocol.hpp reply.hpp response_array.hpp
)

wiola_apply_build_controls(wiola_control_protocol)

if(WIN32 AND BUILD_SHARED_LIBS)
    set_target_properties(
        wiola_control_protocol
        PROPERTIES WINDOWS_EXPORT_ALL_SYMBOLS ON
    )
endif()

if(BUILD_TESTING)
    add_executable(control_protocol_consumer_test tests/protocol_consumer.cpp)

    target_link_libraries(
        control_protocol_consumer_test
        PRIVATE wiola::control_protocol
    )

    wiola_apply_build_controls(control_protocol_consumer_test)

    add_test(
        NAME ControlProtocol.Consumer
        COMMAND control_protocol_consumer_test
    )
endif()

if(WIOLA_BUILD_TESTS)
    add_executable(
        remote_protocol_test
        tests/protocol_test.cpp
        tests/reply_test.cpp
        tests/response_array_test.cpp
    )

    target_include_directories(
        remote_protocol_test
        PRIVATE "${CMAKE_CURRENT_SOURCE_DIR}"
    )

    target_link_libraries(
        remote_protocol_test
        PRIVATE
            wiola::control_protocol
            GTest::gtest_main
            wiola_test_allocation_failure
    )

    wiola_apply_build_controls(remote_protocol_test)

    wiola_discover_tests(remote_protocol_test)
endif()

if(
    WIOLA_COMPONENT_BUILD
    AND NOT control_transport IN_LIST WIOLA_SELECTED_COMPONENTS
)
    return()
endif()

find_package(Threads REQUIRED)

add_library(wiola_control_journal broker.cpp)

add_library(wiola::control_journal ALIAS wiola_control_journal)

target_link_libraries(
    wiola_control_journal
    PUBLIC wiola::control_protocol
    PRIVATE Threads::Threads wiola::bounded_queue
)

wiola_apply_build_controls(wiola_control_journal)

add_library(wiola_control_websocket server.cpp)

add_library(wiola::control_websocket ALIAS wiola_control_websocket)

target_link_libraries(
    wiola_control_websocket
    PRIVATE
        wiola::control_journal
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
        wiola_control_journal
        wiola_control_websocket
        PROPERTIES WINDOWS_EXPORT_ALL_SYMBOLS ON
    )
endif()

wiola_apply_build_controls(wiola_control_websocket)

if(TARGET wiola_player_control)
    add_library(
        wiola_remote_control
        dispatcher.cpp
        endpoint.cpp
        preset_values.cpp
        playback_values.cpp
        queue_values.cpp
        summary_text.cpp
        completion_values.cpp
    )

    add_library(wiola::remote_control ALIAS wiola_remote_control)

    target_compile_features(wiola_remote_control PUBLIC cxx_std_23)

    target_link_libraries(
        wiola_remote_control
        PUBLIC wiola::player_control wiola::control_websocket
        PRIVATE wiola::control_journal Boost::json
    )

    wiola_target_headers(wiola_remote_control wiola/remote HEADERS endpoint.hpp)

    wiola_apply_build_controls(wiola_remote_control)
endif()

if(WIOLA_BUILD_TESTS)
    if(TARGET wiola_remote_control)
        add_executable(
            remote_dispatcher_test
            tests/dispatcher_test.cpp
            tests/preset_query_test.cpp
            tests/queue_query_test.cpp
            tests/completion_query_test.cpp
        )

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

        wiola_discover_tests(remote_dispatcher_test)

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
                wiola_test_allocation_failure
        )

        if(WIN32)
            target_link_libraries(remote_endpoint_test PRIVATE ws2_32)
        endif()

        wiola_apply_build_controls(remote_endpoint_test)

        wiola_discover_tests(remote_endpoint_test)
    endif()

    add_executable(remote_broker_test tests/broker_test.cpp)

    target_include_directories(
        remote_broker_test
        PRIVATE "${CMAKE_CURRENT_SOURCE_DIR}"
    )

    target_link_libraries(
        remote_broker_test
        PRIVATE
            wiola::control_journal
            Boost::json
            GTest::gtest_main
            wiola_test_allocation_failure
    )

    wiola_apply_build_controls(remote_broker_test)

    wiola_discover_tests(remote_broker_test)
    add_executable(remote_server_test tests/server_test.cpp)

    target_include_directories(
        remote_server_test
        PRIVATE "${CMAKE_CURRENT_SOURCE_DIR}"
    )

    target_link_libraries(
        remote_server_test
        PRIVATE
            wiola::control_websocket
            wiola::control_journal
            Boost::beast
            Boost::json
            GTest::gtest_main
    )

    if(WIN32)
        target_link_libraries(remote_server_test PRIVATE ws2_32)
    endif()

    wiola_apply_build_controls(remote_server_test)

    wiola_discover_tests(remote_server_test)
endif()
