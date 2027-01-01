# SPDX-FileCopyrightText: Tick-Tock contributors
# SPDX-License-Identifier: GPL-2.0-or-later

# Renderer layer: QML module org.ticktock.homesearch. Depends on Qt Quick,
# KRunner (a KDE Framework), tick-tock-themes' QML module (the active theme's
# colors) and the core, never on Plasma.

# org.ticktock.themes: from the integration build, an installed
# TickTockThemes package, or fetched at the commit below (themes main with
# ThemePalette and ActiveTheme, tick-tock-themes#7 and #10).
# FETCHCONTENT_SOURCE_DIR_TICKTOCKTHEMES=<checkout> uses a checkout instead.
if(NOT TARGET TickTockThemesQml)
    find_package(TickTockThemes 0.1 QUIET)
endif()
if(NOT TARGET TickTockThemesQml AND NOT TickTockThemes_FOUND)
    include(FetchContent)
    if(CMAKE_VERSION VERSION_GREATER_EQUAL 3.28) # never installed (top level)
        set(TICKTOCK_FETCH_ARGS EXCLUDE_FROM_ALL)
    endif()
    FetchContent_Declare(TickTockThemes
        GIT_REPOSITORY https://github.com/Stealthx3/tick-tock-themes.git
        GIT_TAG ed296a5069292308627a08bd054609e07f4ce2c6
        ${TICKTOCK_FETCH_ARGS})
    set(_ticktock_fetched_themes ON)
    set(_ticktock_testing ${BUILD_TESTING})
    set(BUILD_TESTING OFF) # the themes' own tests are its project's
    FetchContent_MakeAvailable(TickTockThemes)
    set(BUILD_TESTING ${_ticktock_testing})
    message(STATUS "tick-tock-home-search: tick-tock-themes fetched (${ticktockthemes_SOURCE_DIR})")
endif()

ecm_add_qml_module(TickTockHomeSearchQml URI "org.ticktock.homesearch" VERSION 0.1 GENERATE_PLUGIN_SOURCE
    DEPENDENCIES "org.ticktock.themes")
target_sources(TickTockHomeSearchQml PRIVATE
    moduleinfo.cpp moduleinfo.h
    searchcontroller.cpp searchcontroller.h
)
ecm_target_qml_sources(TickTockHomeSearchQml SOURCES SearchOverlay.qml)
ecm_target_qml_sources(TickTockHomeSearchQml PRIVATE SOURCES HoldArea.qml Fingers.qml)
target_link_libraries(TickTockHomeSearchQml PRIVATE Qt6::Gui Qt6::Qml Qt6::Quick KF6::Runner TickTock::HomeSearchCore)
# KService (a KDE Framework) finds the apps for a context pie's "Open with"
# group (rule 2.48); without it the group is never shown.
find_package(KF6Service ${KF_MIN_VERSION} QUIET)
if(TARGET KF6::Service)
    target_link_libraries(TickTockHomeSearchQml PRIVATE KF6::Service)
    target_compile_definitions(TickTockHomeSearchQml PRIVATE TICKTOCK_HOMESEARCH_HAS_KSERVICE)
endif()
# The default search engine for the web row (plates pp. 59, 60); without KIO
# the row comes only from KRunner's own runners.
find_package(KF6KIO ${KF_MIN_VERSION} QUIET)
if(TARGET KF6::KIOGui)
    target_link_libraries(TickTockHomeSearchQml PRIVATE KF6::KIOGui)
    target_compile_definitions(TickTockHomeSearchQml PRIVATE TICKTOCK_HOMESEARCH_HAS_KIO)
endif()
ecm_finalize_qml_module(TickTockHomeSearchQml DESTINATION ${KDE_INSTALL_QMLDIR})
# Nothing links the fetched themes' module, which the tests import: build it.
if(_ticktock_fetched_themes)
    foreach(target TickTockThemesQml TickTockThemesQmlplugin)
        if(TARGET ${target})
            add_dependencies(TickTockHomeSearchQml ${target})
        endif()
    endforeach()
endif()
