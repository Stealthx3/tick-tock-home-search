# SPDX-FileCopyrightText: Tick-Tock contributors
# SPDX-License-Identifier: GPL-2.0-or-later

# tick-tock-home: the home pie and its search overlay, opened by Meta (see
# main.cpp). It loads the QML modules org.ticktock.pieengine, org.ticktock.input,
# org.ticktock.controls (the A to Z reel), org.ticktock.themes and
# org.ticktock.homesearch at run time.
# Its settings: ticktockrc [Home] through a KConfigXT class (homesettings.kcfg),
# and the one-time move of the old tick-tock-homerc (settingsmigration.h). A
# library of its own so tests/settings_test.cpp can use it.
add_library(tick-tock-home-settings STATIC settingsmigration.cpp)
kconfig_add_kcfg_files(tick-tock-home-settings homesettings.kcfgc)
target_include_directories(tick-tock-home-settings PUBLIC
    ${CMAKE_CURRENT_SOURCE_DIR} ${CMAKE_CURRENT_BINARY_DIR})
target_link_libraries(tick-tock-home-settings PUBLIC KF6::ConfigCore KF6::ConfigGui)

# The apps of KDE's application menu (kdemenu.h), apart so a test can read
# them from an isolated XDG tree.
add_library(tick-tock-home-apps STATIC kdemenu.cpp)
target_include_directories(tick-tock-home-apps PUBLIC ${CMAKE_CURRENT_SOURCE_DIR})
target_link_libraries(tick-tock-home-apps PUBLIC KF6::Service Qt6::Gui TickTock::HomeSearchCore PRIVATE KF6::CoreAddons)

# Plasma's launcher favorites (plasmafavorites.h), apart so a test can read
# them from a fixture activity database and statsrc.
add_library(tick-tock-home-favorites STATIC plasmafavorites.cpp)
target_include_directories(tick-tock-home-favorites PUBLIC ${CMAKE_CURRENT_SOURCE_DIR})
target_link_libraries(tick-tock-home-favorites PUBLIC KF6::ConfigCore KF6::Service Qt6::DBus PRIVATE tick-tock-home-apps)
if(TARGET Plasma::ActivitiesStats)
    target_link_libraries(tick-tock-home-favorites PRIVATE Plasma::ActivitiesStats)
    target_compile_definitions(tick-tock-home-favorites PRIVATE TICKTOCK_HOME_HAS_ACTIVITIES_STATS)
endif()

# The clipboard history and the Meta+V reel's paste (clipboardservice.h),
# apart so tests/clipboardservice_test.cpp can use it.
set(_clipboard_sources clipboardservice.cpp fakekeys.cpp)
if(PlasmaWaylandProtocols_FOUND AND Wayland_FOUND AND WaylandScanner_FOUND)
    enable_language(C) # the protocol's generated code
    ecm_add_wayland_client_protocol(_clipboard_sources
        PROTOCOL ${PLASMA_WAYLAND_PROTOCOLS_DIR}/fake-input.xml
        BASENAME fake-input)
    set(_clipboard_fake_input ON)
endif()
add_library(tick-tock-home-clipboard STATIC ${_clipboard_sources})
target_include_directories(tick-tock-home-clipboard PUBLIC ${CMAKE_CURRENT_SOURCE_DIR} ${CMAKE_CURRENT_BINARY_DIR})
target_link_libraries(tick-tock-home-clipboard PUBLIC Qt6::Gui Qt6::Quick TickTock::HomeSearchCore tick-tock-home-settings PRIVATE KF6::GuiAddons)
if(_clipboard_fake_input)
    target_link_libraries(tick-tock-home-clipboard PRIVATE Wayland::Client)
    target_compile_definitions(tick-tock-home-clipboard PRIVATE TICKTOCK_HOME_HAS_FAKE_INPUT)
endif()

add_executable(tick-tock-home main.cpp shortcutowner.cpp)
qt_add_resources(tick-tock-home home_qml
    PREFIX "/qt/qml/org/ticktock/homeapp"
    FILES Home.qml Media.qml)
target_link_libraries(tick-tock-home PRIVATE
    Qt6::Widgets Qt6::Quick Qt6::Qml Qt6::DBus
    KF6::ConfigCore KF6::Service KF6::KIOGui KF6::WindowSystem
    PW::KWorkspace LayerShellQt::Interface
    TickTock::HomeSearchCore TickTock::CrashGuard tick-tock-home-settings tick-tock-home-apps tick-tock-home-favorites tick-tock-home-clipboard)
# LayerShellQt 6.6 and later take the layer surface's output directly
# (moveTo in main.cpp); before, it follows the window's screen.
if(LayerShellQt_VERSION VERSION_GREATER_EQUAL 6.6)
    target_compile_definitions(tick-tock-home PRIVATE TICKTOCK_HOME_LAYERSHELL_SCREEN)
endif()
if(TARGET KF6::Crash)
    target_link_libraries(tick-tock-home PRIVATE KF6::Crash)
    target_compile_definitions(tick-tock-home PRIVATE TICKTOCK_HOME_HAS_KCRASH)
endif()
if(TARGET Plasma::ActivitiesStats)
    target_link_libraries(tick-tock-home PRIVATE Plasma::ActivitiesStats)
    target_compile_definitions(tick-tock-home PRIVATE TICKTOCK_HOME_HAS_ACTIVITIES_STATS)
endif()
install(TARGETS tick-tock-home ${KDE_INSTALL_TARGETS_DEFAULT_ARGS})
# The settings' schema, for the settings pages that edit them.
install(FILES homesettings.kcfg DESTINATION ${KDE_INSTALL_KCFGDIR})
# What the home pie can show, for the settings page that arranges it
# (tick-tock-themes, docs/pie-layouts.md).
install(FILES home.json DESTINATION ${KDE_INSTALL_DATADIR}/tick-tock/pies)
install(FILES org.ticktock.Home.desktop DESTINATION ${KDE_INSTALL_APPDIR})
# Gives Meta back to Plasma's launcher at the start of a plain Plasma session
# when a Tick-Tock session could not (shortcutowner.h).
install(FILES org.ticktock.Home.GiveBackShortcuts.desktop DESTINATION ${KDE_INSTALL_AUTOSTARTDIR})
# The KWin script that gives Meta and the pointer position (see main.cpp).
install(DIRECTORY kwinscript/ DESTINATION ${KDE_INSTALL_DATADIR}/kwin/scripts/tick-tock-home)
