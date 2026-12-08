include(headers)

add_library(wiola_bounded_queue INTERFACE)

add_library(wiola::bounded_queue ALIAS wiola_bounded_queue)

target_compile_features(wiola_bounded_queue INTERFACE cxx_std_23)

wiola_target_headers(
    wiola_bounded_queue
    wiola/foundation
    HEADERS bounded_queue.hpp
)

if(WIOLA_BUILD_TESTS)
    wiola_add_test(
        bounded_queue_test
        SOURCES tests/bounded_queue_test.cpp
        LIBS wiola::bounded_queue wiola_test_allocation_failure
    )
endif()
