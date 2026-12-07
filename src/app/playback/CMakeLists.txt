if(
    WIOLA_COMPONENT_BUILD
    AND NOT playback_service IN_LIST WIOLA_SELECTED_COMPONENTS
)
    return()
endif()

include(headers)

add_library(
    wiola_playback_preferences_api
    equalizer_workspace.cpp
    equalizer_presets.cpp
)

add_library(
    wiola::playback_preferences_api
    ALIAS wiola_playback_preferences_api
)

target_compile_features(wiola_playback_preferences_api PUBLIC cxx_std_23)

target_link_libraries(
    wiola_playback_preferences_api
    PUBLIC wiola::playback_api wiola::audio_dsp
)

wiola_target_headers(
    wiola_playback_preferences_api
    wiola/app/playback
    HEADERS
        sound_tools/sound_tools_store.hpp
        playback_settings.hpp
        queue_settings_store.hpp
        volume_scale.hpp
        equalizer_workspace.hpp
        equalizer_presets.hpp
)

wiola_apply_build_controls(wiola_playback_preferences_api)

add_library(
    wiola_playback_service
    sound_tools/control.cpp
    playback_service.cpp
    volume_control.cpp
    equalizer_control.cpp
    equalizer_history.cpp
    spectrum_monitor.cpp
    comparison_monitor.cpp
)

add_library(wiola::playback_service ALIAS wiola_playback_service)

set_target_properties(wiola_playback_service PROPERTIES CXX_EXTENSIONS OFF)

target_link_libraries(
    wiola_playback_service
    PUBLIC
        wiola::playback
        wiola::audio_dsp
        wiola::audio_analysis
        wiola::playback_preferences_api
        wiola::lifetime
)

wiola_target_headers(
    wiola_playback_service
    wiola/app/playback
    HEADERS
        sound_tools/sound_tools_control.hpp
        playback_service.hpp
        playback_presentation.hpp
        volume_control.hpp
        equalizer_control.hpp
        equalizer_history.hpp
        spectrum_monitor.hpp
        comparison_monitor.hpp
)

wiola_apply_build_controls(wiola_playback_service)

if(
    NOT WIOLA_COMPONENT_BUILD
    OR player_control IN_LIST WIOLA_SELECTED_COMPONENTS
)
    add_library(wiola_queue_workflow playback_queue.cpp)

    add_library(wiola::queue_workflow ALIAS wiola_queue_workflow)

    target_link_libraries(
        wiola_queue_workflow
        PUBLIC wiola::playback_service wiola::library
    )

    wiola_target_headers(
        wiola_queue_workflow
        wiola/app/playback
        HEADERS playback_queue.hpp
    )

    wiola_apply_build_controls(wiola_queue_workflow)
endif()
