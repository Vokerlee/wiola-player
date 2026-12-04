foreach(
    suite
    IN
    ITEMS
        sound_tools
        biquad
        loudness_meter
        level_meter
        gain_protection
        cascade_peak
        output_sanitizer
        volume
        equalizer
        equalizer_program
        equalizer_settings
        equalizer_audition
        equalizer_parameters
        equalizer_publication
        processing_chain
)
    wiola_audio_add_test(audio_${suite}_test "${suite}_test.cpp" wiola::audio_dsp)
endforeach()

# These implementation tests need their owning private protocols.
foreach(
    target
    IN
    ITEMS
        audio_biquad_test
        audio_cascade_peak_test
        audio_equalizer_publication_test
        audio_equalizer_parameters_test
)
    target_include_directories(
        ${target}
        PRIVATE "${CMAKE_CURRENT_SOURCE_DIR}/../.."
    )
endforeach()

target_link_libraries(audio_equalizer_publication_test PRIVATE Threads::Threads)

foreach(
    target
    IN
    ITEMS
        audio_equalizer_test
        audio_equalizer_program_test
        audio_equalizer_settings_test
        audio_equalizer_audition_test
        audio_processing_chain_test
)
    target_link_libraries(${target} PRIVATE wiola_test_allocation_failure)
endforeach()

target_link_libraries(audio_processing_chain_test PRIVATE Threads::Threads)

foreach(suite IN ITEMS spectrum_analyzer spectrum_capture)
    wiola_audio_add_test(audio_${suite}_test "${suite}_test.cpp" wiola::audio_analysis)
endforeach()

target_link_libraries(
    audio_spectrum_capture_test
    PRIVATE wiola_test_allocation_failure Threads::Threads
)

target_link_libraries(
    audio_level_meter_test
    PRIVATE wiola_test_allocation_failure Threads::Threads
)

target_link_libraries(
    audio_gain_protection_test
    PRIVATE wiola_test_allocation_failure
)

target_link_libraries(
    audio_sound_tools_test
    PRIVATE wiola_test_allocation_failure Threads::Threads
)
