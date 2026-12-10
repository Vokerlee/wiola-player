# Canonical portable component names and their currently required closure.
set(WIOLA_FOUNDATION_COMPONENTS
    bounded_queue
    borrowed_reference
    quantities
    shared_callback
    lifetime
)

set(WIOLA_PORTABLE_COMPONENTS
    ${WIOLA_FOUNDATION_COMPONENTS}
    media
    audio
    playback
    library
    library_persistence
    playlist_commands
    metadata_edits
    workspace
    playback_service
    player_control
    media_session
    control_protocol
    control_transport
    remote_control
)

set(WIOLA_COMPONENTS
    ""
    CACHE STRING
    "Build only selected portable components; empty builds the player"
)

set_property(
    CACHE WIOLA_COMPONENTS
    PROPERTY STRINGS ${WIOLA_PORTABLE_COMPONENTS}
)

set(WIOLA_SELECTED_COMPONENTS ${WIOLA_COMPONENTS})

set(WIOLA_COMPONENT_BUILD OFF)

if(NOT "${WIOLA_COMPONENTS}" STREQUAL "")
    set(WIOLA_COMPONENT_BUILD ON)

    foreach(component IN LISTS WIOLA_COMPONENTS)
        if(NOT component IN_LIST WIOLA_PORTABLE_COMPONENTS)
            list(JOIN WIOLA_PORTABLE_COMPONENTS ", " supported_components)

            message(
                FATAL_ERROR
                "Unknown portable component: ${component}. Supported: ${supported_components}"
            )
        endif()
    endforeach()

    if(remote_control IN_LIST WIOLA_SELECTED_COMPONENTS)
        list(APPEND WIOLA_SELECTED_COMPONENTS player_control control_transport)
    endif()

    if(media_session IN_LIST WIOLA_SELECTED_COMPONENTS)
        list(APPEND WIOLA_SELECTED_COMPONENTS bounded_queue)
    endif()

    if(control_transport IN_LIST WIOLA_SELECTED_COMPONENTS)
        list(APPEND WIOLA_SELECTED_COMPONENTS control_protocol bounded_queue)
    endif()

    if(player_control IN_LIST WIOLA_SELECTED_COMPONENTS)
        list(
            APPEND WIOLA_SELECTED_COMPONENTS
            playlist_commands
            playback_service
            shared_callback
            library
        )
    endif()

    if(playback_service IN_LIST WIOLA_SELECTED_COMPONENTS)
        list(APPEND WIOLA_SELECTED_COMPONENTS playback)
    endif()

    if(playback IN_LIST WIOLA_SELECTED_COMPONENTS)
        list(APPEND WIOLA_SELECTED_COMPONENTS audio lifetime)
    endif()

    if(audio IN_LIST WIOLA_SELECTED_COMPONENTS)
        list(APPEND WIOLA_SELECTED_COMPONENTS borrowed_reference lifetime media)
    endif()

    if(library_persistence IN_LIST WIOLA_SELECTED_COMPONENTS)
        list(APPEND WIOLA_SELECTED_COMPONENTS library)
    endif()

    if(playlist_commands IN_LIST WIOLA_SELECTED_COMPONENTS)
        list(APPEND WIOLA_SELECTED_COMPONENTS library)
    endif()

    if(metadata_edits IN_LIST WIOLA_SELECTED_COMPONENTS)
        list(APPEND WIOLA_SELECTED_COMPONENTS library)
    endif()

    if(workspace IN_LIST WIOLA_SELECTED_COMPONENTS)
        list(APPEND WIOLA_SELECTED_COMPONENTS library)
    endif()

    if(library IN_LIST WIOLA_SELECTED_COMPONENTS)
        list(APPEND WIOLA_SELECTED_COMPONENTS media)
    endif()

    if(media IN_LIST WIOLA_SELECTED_COMPONENTS)
        list(APPEND WIOLA_SELECTED_COMPONENTS quantities)
    endif()

    list(REMOVE_DUPLICATES WIOLA_SELECTED_COMPONENTS)

    set(WIOLA_BUILD_GUI OFF)

    message(STATUS "Portable components: ${WIOLA_SELECTED_COMPONENTS}")
endif()
