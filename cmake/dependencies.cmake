# Everything the project fetches, and the versions it is fixed to. Declared in one place so that
# the set of dependencies can be read without opening every subdirectory.

include(FetchContent)

# Dependency option() calls must honor the scoped normal variables set below.
set(CMAKE_POLICY_DEFAULT_CMP0077 NEW)

if(
    (NOT WIOLA_COMPONENT_BUILD AND WIOLA_BUILD_REMOTE_CONTROL)
    OR control_protocol IN_LIST WIOLA_SELECTED_COMPONENTS
    OR control_transport IN_LIST WIOLA_SELECTED_COMPONENTS
    OR remote_control IN_LIST WIOLA_SELECTED_COMPONENTS
)
    # Keep wire codecs and networking out of every ordinary portable component.
    set(BOOST_INCLUDE_LIBRARIES json)

    if(
        NOT WIOLA_COMPONENT_BUILD
        OR control_transport IN_LIST WIOLA_SELECTED_COMPONENTS
    )
        list(APPEND BOOST_INCLUDE_LIBRARIES beast uuid)
    endif()

    set(BOOST_SKIP_INSTALL_RULES ON)

    FetchContent_Declare(
        boost
        URL
            https://github.com/boostorg/boost/releases/download/boost-1.92.0/boost-1.92.0-cmake.tar.xz
        URL_HASH
            SHA256=9bed76128d4e46755dbe818487788c6fceb6f72b378f4daa49b7e1e600d9088d
        DOWNLOAD_EXTRACT_TIMESTAMP TRUE
    )

    FetchContent_MakeAvailable(boost)
endif()

if(NOT WIOLA_COMPONENT_BUILD)
    include(ffmpeg)

    if(WIOLA_BUILD_GUI)
        find_package(Qt6 QUIET COMPONENTS Widgets)

        if(NOT Qt6_FOUND)
            message(
                FATAL_ERROR
                "Qt6 Widgets was not found. Install qt6-base-dev for a native Linux build, "
                "set QT_MINGW_ROOT for the Windows preset, or select a portable component "
                "with -DWIOLA_COMPONENTS=media to work without Qt. "
                "For another Qt installation, set CMAKE_PREFIX_PATH to its prefix."
            )
        endif()
    endif()

    set(MINIAUDIO_NO_LIBVORBIS ON)

    set(MINIAUDIO_NO_LIBOPUS ON)

    FetchContent_Declare(
        miniaudio
        GIT_REPOSITORY https://github.com/mackron/miniaudio.git
        GIT_TAG 0.11.25
        GIT_SHALLOW TRUE
    )

    FetchContent_MakeAvailable(miniaudio)
endif()

# Nothing but the tests needs this, and a build without them should not go to the network for it.
if(WIOLA_BUILD_TESTS)
    if(WIOLA_BUILD_GUI)
        find_package(Qt6 REQUIRED COMPONENTS Test)
    endif()

    # An installed static GoogleTest must not override a shared test build.
    set(googletest_find_package)

    if(NOT BUILD_SHARED_LIBS)
        set(googletest_find_package FIND_PACKAGE_ARGS NAMES GTest)
    endif()

    FetchContent_Declare(
        googletest
        GIT_REPOSITORY https://github.com/google/googletest.git
        GIT_TAG v1.17.0
        GIT_SHALLOW TRUE
        ${googletest_find_package}
    )

    FetchContent_MakeAvailable(googletest)
endif()
