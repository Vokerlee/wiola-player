include(headers)

find_package(Threads REQUIRED)

add_library(wiola_media_session)

add_library(wiola::media_session ALIAS wiola_media_session)

include(GenerateExportHeader)

generate_export_header(
    wiola_media_session
    BASE_NAME WIOLA_MEDIA_SESSION
    EXPORT_FILE_NAME "${CMAKE_CURRENT_BINARY_DIR}/media_session_export.hpp"
)

target_compile_features(wiola_media_session PUBLIC cxx_std_23)

target_link_libraries(
    wiola_media_session
    PUBLIC wiola::bounded_queue Threads::Threads
)

if(WIN32)
    target_compile_definitions(wiola_media_session PRIVATE NOMINMAX)

    target_sources(wiola_media_session PRIVATE system_media_windows.cpp)

    target_link_libraries(wiola_media_session PRIVATE runtimeobject uuid)
else()
    target_sources(wiola_media_session PRIVATE system_media_fallback.cpp)
endif()

wiola_target_headers(
    wiola_media_session
    wiola/app/media_session
    HEADERS
        system_media.hpp
        "${CMAKE_CURRENT_BINARY_DIR}/media_session_export.hpp"
)

wiola_apply_build_controls(wiola_media_session)

if(BUILD_TESTING)
    add_executable(media_session_consumer_test tests/consumer.cpp)

    target_link_libraries(
        media_session_consumer_test
        PRIVATE wiola::media_session
    )

    wiola_apply_build_controls(media_session_consumer_test)

    add_test(NAME MediaSession.Consumer COMMAND media_session_consumer_test)
endif()

if(WIOLA_BUILD_TESTS)
    wiola_add_test(
        system_media_test
        SOURCES tests/system_media_test.cpp
        LIBS wiola::media_session
    )

    if(WIN32)
        target_link_libraries(system_media_test PRIVATE user32)
    endif()
endif()
