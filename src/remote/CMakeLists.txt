include(headers)

add_library(wiola_remote_control protocol.cpp)

add_library(wiola::remote_control ALIAS wiola_remote_control)

target_compile_features(wiola_remote_control PUBLIC cxx_std_23)

target_link_libraries(wiola_remote_control PRIVATE Boost::json)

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
