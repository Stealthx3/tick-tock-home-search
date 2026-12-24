# SPDX-FileCopyrightText: Tick-Tock contributors
# SPDX-License-Identifier: GPL-2.0-or-later

add_library(tick_tock_homesearch_core STATIC
    version.cpp
    homemenu.cpp
    search.cpp
    textfold.cpp
    clipboardhistory.cpp
)
add_library(TickTock::HomeSearchCore ALIAS tick_tock_homesearch_core)
set_target_properties(tick_tock_homesearch_core PROPERTIES
    EXPORT_NAME HomeSearchCore
    POSITION_INDEPENDENT_CODE ON
)
target_include_directories(tick_tock_homesearch_core PUBLIC
    "$<BUILD_INTERFACE:${CMAKE_CURRENT_SOURCE_DIR}>"
    "$<BUILD_INTERFACE:${CMAKE_CURRENT_BINARY_DIR}>"
    "$<INSTALL_INTERFACE:${KDE_INSTALL_INCLUDEDIR}/TickTock/HomeSearch>"
)
target_compile_features(tick_tock_homesearch_core PUBLIC cxx_std_20)
# The menu model (menu.h) is part of this library's API.
target_link_libraries(tick_tock_homesearch_core PUBLIC TickTock::PieEngineCore)

install(TARGETS tick_tock_homesearch_core EXPORT TickTockHomeSearchTargets ${KDE_INSTALL_TARGETS_DEFAULT_ARGS})
install(FILES
    ticktock_homesearch.h
    homemenu.h
    search.h
    textfold.h
    clipboardhistory.h
    "${CMAKE_CURRENT_BINARY_DIR}/ticktock_homesearch_version.h"
    DESTINATION "${KDE_INSTALL_INCLUDEDIR}/TickTock/HomeSearch"
)
