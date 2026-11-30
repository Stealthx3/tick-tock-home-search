# SPDX-FileCopyrightText: Tick-Tock contributors
# SPDX-License-Identifier: GPL-2.0-or-later
cmake_minimum_required(VERSION 3.24)
project(KRunnerProbe LANGUAGES CXX)
find_package(Qt6 REQUIRED COMPONENTS Gui)
find_package(KF6Runner REQUIRED)
add_executable(ticktock-krunner-probe krunner-probe.cpp)
target_link_libraries(ticktock-krunner-probe PRIVATE Qt6::Gui KF6::Runner)
# KRunner is a QApplication: a runner may show a widget (KIO's error
# dialog when a worker cannot start), which aborts a QGuiApplication.
find_package(Qt6 QUIET COMPONENTS Widgets)
if(TARGET Qt6::Widgets)
    target_link_libraries(ticktock-krunner-probe PRIVATE Qt6::Widgets)
    target_compile_definitions(ticktock-krunner-probe PRIVATE TICKTOCK_PROBE_WIDGETS)
endif()
add_executable(ticktock-home-test-window ../e2e/testwindow.cpp)
target_link_libraries(ticktock-home-test-window PRIVATE Qt6::Gui)
