# SPDX-FileCopyrightText: Tick-Tock contributors
# SPDX-License-Identifier: GPL-2.0-or-later

# Renderer layer: QML module org.ticktock.homesearch. Depends on Qt and the core, never on Plasma.
ecm_add_qml_module(TickTockHomeSearchQml URI "org.ticktock.homesearch" VERSION 0.1 GENERATE_PLUGIN_SOURCE)
target_sources(TickTockHomeSearchQml PRIVATE moduleinfo.cpp moduleinfo.h)
target_link_libraries(TickTockHomeSearchQml PRIVATE Qt6::Qml Qt6::Quick TickTock::HomeSearchCore)
ecm_finalize_qml_module(TickTockHomeSearchQml DESTINATION ${KDE_INSTALL_QMLDIR})
