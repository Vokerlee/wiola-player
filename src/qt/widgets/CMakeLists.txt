wiola_add_library(
    wiola_qt_widgets
    SOURCES
        controls/dj/decibel_fader.cpp
        controls/dj/filter_controls.cpp
        controls/dj/panel.cpp
        controls/dj/tone_controls.cpp
        controls/clock.cpp
        controls/transport_view.cpp
        controls/volume_view.cpp
        controls/status_view.cpp
        layout/player_layout.cpp
        appearance/artwork_presentation.cpp
        layout/editor/layout_editor_dialog.cpp
        layout/editor/layout_tree_views.cpp
        layout/editor/layout_property_inspector.cpp
        layout/editor/layout_preview_host.cpp
        layout/classic_layout.cpp
        metadata/custom_tag_editor.cpp
        controls/equalizer/panel.cpp
        controls/equalizer/listening_tools.cpp
        controls/equalizer/session_tools.cpp
        controls/equalizer/preset_browser.cpp
        controls/equalizer/band_editor.cpp
        controls/equalizer/response_graph.cpp
        layout/focused_layout.cpp
        shell/library_navigation.cpp
        layout/layout_document.cpp
        layout/view_reference.cpp
        layout/view_registry.cpp
        layout/component_descriptor.cpp
        layout/layout_builder.cpp
        layout/layout_session.cpp
        layout/prepared_layout.cpp
        layout/layout_widget_operations.cpp
        layout/layout_editor.cpp
        shell/document_host.cpp
        shell/main_window.cpp
        shell/window_panels.cpp
        shell/document_command_context.cpp
        shell/document_command_router.cpp
        shell/player_dialogs.cpp
        shell/player_menu.cpp
        metadata/metadata_conflict_panel.cpp
        metadata/metadata_edit_presentation.cpp
        metadata/metadata_inspector_binding.cpp
        documents/document_registry.cpp
        documents/now_playing_document.cpp
        metadata/track_inspector.cpp
        metadata/inspector_context.cpp
        tracks/track_column.cpp
        tracks/track_browser.cpp
        tracks/track_table_model.cpp
        tracks/track_table_view.cpp
        tracks/track_reordering.cpp
        tracks/track_search_panel.cpp
        tracks/tag_filter_panel.cpp
        appearance/theme_style.cpp
        appearance/theme.cpp
        appearance/theme_manager.cpp
        appearance/theme_editor.cpp
        shell/player_actions.cpp
        shell/player_shortcuts.cpp
        shell/action_descriptor.cpp
        shell/action_button_binding.cpp
        documents/saved_playlist_document.cpp
        shell/saved_playlist_manager.cpp
        controls/seek_bar.cpp
        metadata/standard_metadata_editor.cpp
        documents/workspace_document.cpp
    LIBS
        wiola::qt_projection
        wiola_playback_preferences
        wiola::qt_files
        wiola_qt_settings
        wiola::qt_paths
        wiola_media_revisions
        wiola_m3u
        wiola_library_documents
        wiola_saved_playlists
        wiola_workspace_scans
        wiola_workspace_watcher
)

add_library(wiola::qt_widgets ALIAS wiola_qt_widgets)

# Qt needs its own generated sources, and its headers are part of using this library.
set_target_properties(wiola_qt_widgets PROPERTIES AUTOMOC ON)

target_link_libraries(
    wiola_qt_widgets
    PUBLIC
        Qt6::Widgets
        wiola_localization_widgets
        wiola_app
        wiola::library
        wiola_library_session
        wiola::presentation
        wiola::player_control
    PRIVATE wiola::local_media
)

if(WIOLA_BUILD_BENCHMARKS)
    wiola_add_benchmark(
        gui_projection_benchmark
        SOURCES tests/benchmarks/projection_benchmark.cpp
        LIBS wiola::qt_widgets
    )
    wiola_add_benchmark(
        gui_rendering_benchmark
        SOURCES tests/benchmarks/rendering_benchmark.cpp
        LIBS wiola::qt_widgets wiola_qt_settings
    )
endif()
