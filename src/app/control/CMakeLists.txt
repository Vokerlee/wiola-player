include(headers)

add_library(wiola_player_control INTERFACE)

add_library(wiola::player_control ALIAS wiola_player_control)

target_compile_features(wiola_player_control INTERFACE cxx_std_23)

wiola_target_headers(
    wiola_player_control
    wiola/app/control
    HEADERS control_types.hpp
)

if(BUILD_TESTING)
    add_executable(player_control_consumer_test tests/consumer.cpp)

    target_link_libraries(
        player_control_consumer_test
        PRIVATE wiola::player_control
    )

    wiola_apply_build_controls(player_control_consumer_test)

    add_test(NAME PlayerControl.Consumer COMMAND player_control_consumer_test)
endif()
