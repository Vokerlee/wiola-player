include("${CMAKE_CURRENT_LIST_DIR}/../../cmake/headers.cmake")

add_library(wiola_audio_output INTERFACE)

add_library(wiola::audio_output ALIAS wiola_audio_output)

target_compile_features(wiola_audio_output INTERFACE cxx_std_23)

wiola_target_headers(
    wiola_audio_output
    wiola/audio
    HEADERS
        source.hpp
        output.hpp
        output_connection.hpp
        output_progress.hpp
        render_clock.hpp
        stage.hpp
)

target_link_libraries(
    wiola_audio_output
    INTERFACE wiola::borrowed_reference wiola::lifetime wiola::media
)

add_library(
    wiola_audio_dsp
    processing/sound_tools/processor.cpp
    processing/sound_tools/sound_tools_settings.cpp
    processing/biquad.cpp
    processing/cascade_peak.cpp
    processing/equalizer.cpp
    processing/equalizer_program.cpp
    processing/equalizer_audition.cpp
    processing/equalizer_parameters.cpp
    processing/equalizer_processor.cpp
    processing/equalizer_publication.cpp
    processing/output_sanitizer.cpp
    processing/processing_chain.cpp
    processing/volume.cpp
    processing/loudness_meter.cpp
    processing/level_meter.cpp
    processing/peak_guard.cpp
    processing/smoothed_gain.cpp
)

add_library(wiola::audio_dsp ALIAS wiola_audio_dsp)

target_compile_features(wiola_audio_dsp PUBLIC cxx_std_23)

target_include_directories(
    wiola_audio_dsp
    PRIVATE "${CMAKE_CURRENT_SOURCE_DIR}"
)

wiola_target_headers(
    wiola_audio_dsp
    wiola/audio
    HEADERS
        processing/equalizer.hpp
        processing/equalizer_config.hpp
        processing/equalizer_program.hpp
        processing/tone_settings.hpp
        processing/sound_tools/sound_tools_settings.hpp
        processing/sound_tools/sound_tools.hpp
        processing/equalizer_audition.hpp
        processing/equalizer_settings.hpp
        processing/output_sanitizer.hpp
        processing/processing_chain.hpp
        processing/loudness_meter.hpp
        processing/level_meter.hpp
        processing/peak_guard.hpp
        processing/smoothed_gain.hpp
        processing/volume.hpp
        processing/volume_policy.hpp
)

target_link_libraries(wiola_audio_dsp PUBLIC wiola::audio_output)

add_library(
    wiola_audio_analysis
    processing/spectrum_analyzer.cpp
    processing/spectrum_capture.cpp
)

add_library(wiola::audio_analysis ALIAS wiola_audio_analysis)

target_compile_features(wiola_audio_analysis PUBLIC cxx_std_23)

target_link_libraries(wiola_audio_analysis PUBLIC wiola::audio_output)

wiola_target_headers(
    wiola_audio_analysis
    wiola/audio
    HEADERS processing/spectrum_analyzer.hpp processing/spectrum_capture.hpp
)

if(COMMAND wiola_apply_build_controls)
    wiola_apply_build_controls(wiola_audio_dsp)
    wiola_apply_build_controls(wiola_audio_analysis)
endif()

if(WIOLA_BUILD_TESTS)
    add_subdirectory(tests)
endif()

# The complete audio owner includes its native adapter, while portable component builds do not
# prepare or compile a device SDK. The kernel still links only the contracts it consumes.
if(NOT WIOLA_COMPONENT_BUILD)
    add_subdirectory(miniaudio)
endif()

if(WIOLA_BUILD_BENCHMARKS)
    wiola_add_benchmark(
        audio_processing_benchmark
        SOURCES tests/processing/processing_benchmark.cpp
        LIBS wiola::audio_dsp
    )
endif()
