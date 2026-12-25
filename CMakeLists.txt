# SPDX-FileCopyrightText: Tick-Tock contributors
# SPDX-License-Identifier: GPL-2.0-or-later

cmake_minimum_required(VERSION 3.24)

project(TickTockHomeSearch VERSION 0.1.0 LANGUAGES CXX)

# Minimums: the oldest stack the supported Plasma range can bring (see
# tick-tock-shell/docs/status.md, "Toolchain minimums", an open point).
set(QT_MIN_VERSION "6.8.0")
set(KF_MIN_VERSION "6.13.0")

find_package(ECM ${KF_MIN_VERSION} REQUIRED NO_MODULE)
list(APPEND CMAKE_MODULE_PATH ${ECM_MODULE_PATH})

include(KDEInstallDirs6)
include(KDECompilerSettings NO_POLICY_SCOPE)
if(PROJECT_IS_TOP_LEVEL)
    # Global settings (uninstall target, output folders) belong to the top level
    # only; tick-tock-shell includes this project with FetchContent.
    include(KDECMakeSettings)
endif()
include(ECMSetupVersion)
include(ECMQmlModule)
include(CMakePackageConfigHelpers)
include(FeatureSummary)

set(CMAKE_CXX_STANDARD 20)
set(CMAKE_CXX_STANDARD_REQUIRED ON)

option(TICKTOCK_BUILD_RENDERER "Build the renderer layer (QML module on Qt Quick)" ON)
option(TICKTOCK_BUILD_HOST "Build the Plasma host layer where a component has one" ON)

ecm_setup_version(PROJECT
    VARIABLE_PREFIX TICKTOCK_HOMESEARCH
    VERSION_HEADER "${CMAKE_CURRENT_BINARY_DIR}/src/core/ticktock_homesearch_version.h"
    PACKAGE_VERSION_FILE "${CMAKE_CURRENT_BINARY_DIR}/TickTockHomeSearchConfigVersion.cmake"
    COMPATIBILITY SameMinorVersion
)

# The pie engine's core: the home pie is a menu in its menu model. In the
# tick-tock-shell integration build its target already exists; otherwise an
# installed package, or the engine fetched at the commit below.
find_package(Qt6 ${QT_MIN_VERSION} REQUIRED COMPONENTS Core)
if(NOT TARGET TickTock::PieEngineCore)
    find_package(TickTockPieEngine 0.1 QUIET)
endif()
if(NOT TARGET TickTock::PieEngineCore)
    include(FetchContent)
    # A fetched copy is built for this build only, never installed: it would
    # shadow the installed engine and themes (CMake 3.28 or later).
    if(CMAKE_VERSION VERSION_GREATER_EQUAL 3.28)
        set(TICKTOCK_FETCH_ARGS EXCLUDE_FROM_ALL)
    endif()
    # The engine with menu format version 2, its gap slots (#45), the music
    # control, live items and staying actions (#127), submenus that open
    # where they were clicked (#131), and the
    # shared crash-loop guard, TickTock::CrashGuard (SH-C2). Point
    # FETCHCONTENT_SOURCE_DIR_TICKTOCKPIEENGINE at a checkout to use that.
    FetchContent_Declare(TickTockPieEngine
        GIT_REPOSITORY https://github.com/Stealthx3/tick-tock-pie-engine.git
        GIT_TAG a2b506a35c6b8ccd890a1cf776bc371b5e8983fb
        ${TICKTOCK_FETCH_ARGS})
    set(_ticktock_testing ${BUILD_TESTING})
    set(BUILD_TESTING OFF) # the engine's own tests are its project's
    FetchContent_MakeAvailable(TickTockPieEngine)
    set(BUILD_TESTING ${_ticktock_testing})
    message(STATUS "tick-tock-home-search: tick-tock-pie-engine fetched (${ticktockpieengine_SOURCE_DIR})")
endif()

# No implicit conversions between C strings and QString or QUrl, for every
# target of this project, tests included: Debian 13's ECM turns these on, so
# each build here catches what only that leg caught before (timepiece#125,
# pie-engine#100). Strings are u""_s, QStringLiteral or QLatin1StringView.
# Set after the engine is fetched, so only this project's own code is held to it.
add_compile_definitions(QT_NO_CAST_FROM_ASCII QT_NO_CAST_TO_ASCII QT_NO_URL_CAST_FROM_STRING)

# Core layer: the C++ standard library and the engine's core (which uses Qt
# Core inside its format reader); no Qt GUI and no Plasma.
add_subdirectory(src/core)

# Renderer layer: a QML module on Qt Quick and KRunner (a KDE Framework; it
# pulls no Plasma package, docs/status.md).
if(TICKTOCK_BUILD_RENDERER)
    find_package(Qt6 ${QT_MIN_VERSION} REQUIRED COMPONENTS Core Gui Qml Quick)
    find_package(KF6 ${KF_MIN_VERSION} REQUIRED COMPONENTS Runner)
    add_subdirectory(src/renderer)
endif()

# Host layer: the home app (tick-tock-home) that Meta opens, on layer-shell-qt,
# Plasma's session management, KService and KIO. Off in the Plasma-free build.
if(TICKTOCK_BUILD_HOST AND TICKTOCK_BUILD_RENDERER)
    find_package(Qt6 ${QT_MIN_VERSION} REQUIRED COMPONENTS DBus Widgets)
    find_package(KF6 ${KF_MIN_VERSION} REQUIRED COMPONENTS Config CoreAddons Service KIO WindowSystem)
    # The clipboard history reads the clipboard through KSystemClipboard
    # (Wayland's data-control, as Klipper does).
    find_package(KF6GuiAddons ${KF_MIN_VERSION} REQUIRED)
    # The clipboard reel pastes with Shift+Insert through KWin's fake input.
    # Optional: without it, picking only puts the copy on the clipboard.
    find_package(PlasmaWaylandProtocols QUIET)
    find_package(Wayland QUIET COMPONENTS Client)
    find_package(WaylandScanner QUIET)
    find_package(LayerShellQt REQUIRED)
    find_package(LibKWorkspace REQUIRED)
    # Recent in the Apps ring reads Plasma's activity history. Optional:
    # without it Recent stays dimmed.
    find_package(PlasmaActivitiesStats QUIET)
    # Restart after a crash (KCrash's AutoRestart). Optional: without it a
    # crash with a pie open leaves global shortcuts blocked until the next
    # start (docs/status.md).
    find_package(KF6Crash ${KF_MIN_VERSION} QUIET)
    set_package_properties(KF6Crash PROPERTIES TYPE RECOMMENDED
        PURPOSE "Restarts tick-tock-home after a crash")
    set_package_properties(PlasmaActivitiesStats PROPERTIES TYPE RECOMMENDED
        PURPOSE "Recently used apps in the home pie's Recent slice")
    add_subdirectory(src/host)
    set(TICKTOCK_HOME_HAS_HOST ON)
else()
    set(TICKTOCK_HOME_HAS_HOST OFF)
endif()

if(BUILD_TESTING)
    add_subdirectory(tests)
endif()

# Exported, versioned CMake package: find_package(TickTockHomeSearch 0.1 REQUIRED)
set(CMAKECONFIG_INSTALL_DIR "${KDE_INSTALL_CMAKEPACKAGEDIR}/TickTockHomeSearch")
configure_package_config_file(
    "${CMAKE_CURRENT_SOURCE_DIR}/cmake/TickTockHomeSearchConfig.cmake.in"
    "${CMAKE_CURRENT_BINARY_DIR}/TickTockHomeSearchConfig.cmake"
    INSTALL_DESTINATION "${CMAKECONFIG_INSTALL_DIR}"
)
install(FILES
    "${CMAKE_CURRENT_BINARY_DIR}/TickTockHomeSearchConfig.cmake"
    "${CMAKE_CURRENT_BINARY_DIR}/TickTockHomeSearchConfigVersion.cmake"
    DESTINATION "${CMAKECONFIG_INSTALL_DIR}"
)
install(EXPORT TickTockHomeSearchTargets
    NAMESPACE TickTock::
    FILE TickTockHomeSearchTargets.cmake
    DESTINATION "${CMAKECONFIG_INSTALL_DIR}"
)

if(PROJECT_IS_TOP_LEVEL)
    feature_summary(WHAT ALL INCLUDE_QUIET_PACKAGES FATAL_ON_MISSING_REQUIRED_PACKAGES)
endif()
