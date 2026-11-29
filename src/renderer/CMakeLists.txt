# SPDX-FileCopyrightText: Tick-Tock contributors
# SPDX-License-Identifier: GPL-2.0-or-later

# Renderer layer: QML module org.ticktock.homesearch. Depends on Qt Quick,
# KRunner (a KDE Framework) and the core, never on Plasma.
ecm_add_qml_module(TickTockHomeSearchQml URI "org.ticktock.homesearch" VERSION 0.1 GENERATE_PLUGIN_SOURCE)
target_sources(TickTockHomeSearchQml PRIVATE
    moduleinfo.cpp moduleinfo.h
    searchcontroller.cpp searchcontroller.h
)
ecm_target_qml_sources(TickTockHomeSearchQml SOURCES SearchOverlay.qml)
target_link_libraries(TickTockHomeSearchQml PRIVATE Qt6::Gui Qt6::Qml Qt6::Quick KF6::Runner TickTock::HomeSearchCore)
ecm_finalize_qml_module(TickTockHomeSearchQml DESTINATION ${KDE_INSTALL_QMLDIR})
