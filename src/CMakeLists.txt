add_subdirectory(foundation)

if(NOT WIOLA_COMPONENT_BUILD OR media IN_LIST WIOLA_SELECTED_COMPONENTS)
    add_subdirectory(media)
endif()

if(NOT WIOLA_COMPONENT_BUILD OR audio IN_LIST WIOLA_SELECTED_COMPONENTS)
    add_subdirectory(audio)
endif()

if(NOT WIOLA_COMPONENT_BUILD OR playback IN_LIST WIOLA_SELECTED_COMPONENTS)
    add_subdirectory(playback)
endif()

if(NOT WIOLA_COMPONENT_BUILD OR library IN_LIST WIOLA_SELECTED_COMPONENTS)
    add_subdirectory(library)
endif()

if(
    NOT WIOLA_COMPONENT_BUILD
    OR library_persistence IN_LIST WIOLA_SELECTED_COMPONENTS
    OR playlist_commands IN_LIST WIOLA_SELECTED_COMPONENTS
    OR metadata_edits IN_LIST WIOLA_SELECTED_COMPONENTS
    OR workspace IN_LIST WIOLA_SELECTED_COMPONENTS
    OR playback_service IN_LIST WIOLA_SELECTED_COMPONENTS
    OR player_control IN_LIST WIOLA_SELECTED_COMPONENTS
    OR media_session IN_LIST WIOLA_SELECTED_COMPONENTS
)
    add_subdirectory(app)
endif()

if(
    (NOT WIOLA_COMPONENT_BUILD AND WIOLA_BUILD_REMOTE_CONTROL)
    OR control_protocol IN_LIST WIOLA_SELECTED_COMPONENTS
    OR control_transport IN_LIST WIOLA_SELECTED_COMPONENTS
    OR remote_control IN_LIST WIOLA_SELECTED_COMPONENTS
)
    add_subdirectory(remote)
endif()

if(WIOLA_COMPONENT_BUILD)
    return()
endif()

add_subdirectory(presentation)

add_subdirectory(qt)
