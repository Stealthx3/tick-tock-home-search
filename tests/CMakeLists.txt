# SPDX-FileCopyrightText: Tick-Tock contributors
# SPDX-License-Identifier: GPL-2.0-or-later

# Milestone M0 placeholder test: the core reports the project version.
add_executable(homesearch_core_version_test core_version_test.cpp)
target_link_libraries(homesearch_core_version_test PRIVATE TickTock::HomeSearchCore)
target_compile_definitions(homesearch_core_version_test PRIVATE EXPECTED_VERSION="${PROJECT_VERSION}")
add_test(NAME tick-tock-home-search.core.version COMMAND homesearch_core_version_test)

find_package(Qt6 ${QT_MIN_VERSION} REQUIRED COMPONENTS Test)
include(ECMAddTests)

# The core: the home pie from every input row, and the search overlay's model.
foreach(_test homemenu search clipboardhistory)
    ecm_add_test(${_test}_test.cpp
        TEST_NAME tick-tock-home-search.core.${_test}
        LINK_LIBRARIES TickTock::HomeSearchCore TickTock::PieEngineCore Qt6::Test)
endforeach()

# The host's settings: ticktockrc [Home], and the move from tick-tock-homerc.
if(TARGET tick-tock-home-settings)
    ecm_add_test(settings_test.cpp
        TEST_NAME tick-tock-home-search.host.settings
        LINK_LIBRARIES tick-tock-home-settings Qt6::Test)
endif()

# The clipboard history's host, on the offscreen platform's own clipboard
# (src/host/homeapp/clipboardservice.h). Made-up text only.
if(TARGET tick-tock-home-clipboard)
    ecm_add_test(clipboardservice_test.cpp
        TEST_NAME tick-tock-home-search.host.clipboardservice
        LINK_LIBRARIES tick-tock-home-clipboard KF6::ConfigCore Qt6::Test)
endif()

# Apps from KDE's application menu, in an isolated XDG tree.
if(TARGET tick-tock-home-apps)
    ecm_add_test(kdemenu_test.cpp
        TEST_NAME tick-tock-home-search.host.kdemenu
        LINK_LIBRARIES tick-tock-home-apps Qt6::Test)
endif()

# The Favorites ring follows Plasma's launcher favorites, read from a fixture
# activity database and statsrc (src/host/homeapp/plasmafavorites.h).
if(TARGET tick-tock-home-favorites)
    find_package(Qt6 ${QT_MIN_VERSION} QUIET COMPONENTS Sql)
    ecm_add_test(plasmafavorites_test.cpp
        TEST_NAME tick-tock-home-search.host.plasmafavorites
        LINK_LIBRARIES tick-tock-home-favorites Qt6::Test)
    if(TARGET Qt6::Sql)
        target_link_libraries(tick-tock-home-search.host.plasmafavorites Qt6::Sql)
        target_compile_definitions(tick-tock-home-search.host.plasmafavorites PRIVATE TICKTOCK_TEST_HAS_SQL)
    endif()
endif()

# The renderer: the search controller on KRunner, offscreen.
if(TICKTOCK_BUILD_RENDERER)
    find_package(Qt6 ${QT_MIN_VERSION} REQUIRED COMPONENTS Quick)
    ecm_add_test(renderer_test.cpp
        TEST_NAME tick-tock-home-search.renderer.overlay
        LINK_LIBRARIES Qt6::Quick Qt6::Test TickTock::HomeSearchCore)
    target_compile_definitions(tick-tock-home-search.renderer.overlay PRIVATE QML_IMPORT_DIR="${CMAKE_BINARY_DIR}/bin")
    find_package(KF6Service ${KF_MIN_VERSION} QUIET)
    if(TARGET KF6::Service)
        target_link_libraries(tick-tock-home-search.renderer.overlay KF6::Service)
        target_compile_definitions(tick-tock-home-search.renderer.overlay PRIVATE TICKTOCK_HOMESEARCH_HAS_KSERVICE)
    endif()
    set_tests_properties(tick-tock-home-search.renderer.overlay PROPERTIES ENVIRONMENT "QT_QPA_PLATFORM=offscreen")
    add_dependencies(tick-tock-home-search.renderer.overlay TickTockHomeSearchQml)
    # The caret on the text's end on a 1.25 output too (the maintainer's DP-2).
    add_test(NAME tick-tock-home-search.renderer.caret-1.25
        COMMAND tick-tock-home-search.renderer.overlay caretAtTheEndOfTheText)
    set_tests_properties(tick-tock-home-search.renderer.caret-1.25 PROPERTIES
        ENVIRONMENT "QT_QPA_PLATFORM=offscreen;QT_SCALE_FACTOR=1.25")
    # A runner that answers in two bursts (HS-02), loaded by its file, never installed.
    add_library(ticktock_fakerunner MODULE fakerunner/fakerunner.cpp)
    target_link_libraries(ticktock_fakerunner PRIVATE KF6::Runner)
    target_link_libraries(tick-tock-home-search.renderer.overlay KF6::Runner)
    target_compile_definitions(tick-tock-home-search.renderer.overlay PRIVATE FAKE_RUNNER="$<TARGET_FILE:ticktock_fakerunner>")
    add_dependencies(tick-tock-home-search.renderer.overlay ticktock_fakerunner)

    # The check-first probe (tests/probe): what KRunner's own model returns.
    add_executable(ticktock-krunner-probe probe/krunner-probe.cpp)
    target_link_libraries(ticktock-krunner-probe PRIVATE Qt6::Gui KF6::Runner)
    # KRunner is a QApplication: a runner may show a widget (KIO's error
    # dialog when a worker cannot start), which aborts a QGuiApplication.
    find_package(Qt6 ${QT_MIN_VERSION} QUIET COMPONENTS Widgets)
    if(TARGET Qt6::Widgets)
        target_link_libraries(ticktock-krunner-probe PRIVATE Qt6::Widgets)
        target_compile_definitions(ticktock-krunner-probe PRIVATE TICKTOCK_PROBE_WIDGETS)
    endif()
endif()

# Milestone M3's exit check, end to end (tests/e2e/test-home-search.sh). Needs
# the host layer, KWin, and the engine's and the input layer's QML modules in
# the same build (the tick-tock-shell integration build) or at the folders
# below, with the input layer's matrix.
set(TICKTOCK_PIEENGINE_QML_DIR "" CACHE PATH "Folder holding the org.ticktock.pieengine QML module, for the end-to-end test")
set(TICKTOCK_INPUT_QML_DIR "" CACHE PATH "Folder holding the org.ticktock.input QML module, for the end-to-end test")
# org.ticktock.controls (the A to Z reel in the home pie): in the integration
# build it is in this build's bin folder; otherwise give its folder here.
set(TICKTOCK_CONTROLS_QML_DIR "" CACHE PATH "Folder holding the org.ticktock.controls QML module, for the end-to-end test")
set(TICKTOCK_INPUT_MATRIX "" CACHE FILEPATH "tick-tock-input's data/desktop-release1.json, for the end-to-end test")
if(NOT TICKTOCK_INPUT_MATRIX AND ticktockinput_SOURCE_DIR)
    set(TICKTOCK_INPUT_MATRIX "${ticktockinput_SOURCE_DIR}/data/desktop-release1.json")
endif()
find_program(KWIN_WAYLAND_EXECUTABLE kwin_wayland)
if(TICKTOCK_HOME_HAS_HOST AND KWIN_WAYLAND_EXECUTABLE AND TICKTOCK_INPUT_MATRIX
   AND (TARGET TickTockPieEngineQml OR TICKTOCK_PIEENGINE_QML_DIR) AND (TARGET TickTockInputQml OR TICKTOCK_INPUT_QML_DIR))
    enable_language(C)
    find_package(PlasmaWaylandProtocols REQUIRED)
    find_package(Wayland REQUIRED COMPONENTS Client)
    find_package(WaylandScanner REQUIRED)

    set(_fake_sources e2e/fakeinput.c)
    ecm_add_wayland_client_protocol(_fake_sources
        PROTOCOL ${PLASMA_WAYLAND_PROTOCOLS_DIR}/fake-input.xml
        BASENAME fake-input)
    add_executable(ticktock-home-fake-input ${_fake_sources})
    set_target_properties(ticktock-home-fake-input PROPERTIES AUTOMOC OFF LINKER_LANGUAGE C)
    target_link_libraries(ticktock-home-fake-input PRIVATE Wayland::Client m)

    add_executable(ticktock-home-test-window e2e/testwindow.cpp)
    target_link_libraries(ticktock-home-test-window PRIVATE Qt6::Gui)
    add_executable(ticktock-home-test-copier e2e/copywindow.cpp)
    target_link_libraries(ticktock-home-test-copier PRIVATE Qt6::Gui)
    add_executable(ticktock-home-fake-windows e2e/fakewindows.cpp)
    target_link_libraries(ticktock-home-fake-windows PRIVATE Qt6::DBus)
    # Preloaded into the run the test crashes on purpose (CrashForTest, and
    # KCrash's restarts of it): no core, no systemd-coredump entry, no DrKonqi.
    add_library(ticktock-home-no-core MODULE e2e/no-core.c)
    set_target_properties(ticktock-home-no-core PROPERTIES AUTOMOC OFF LINKER_LANGUAGE C PREFIX "")

    set(_qml_path "${CMAKE_BINARY_DIR}/bin")
    foreach(_dir IN ITEMS ${TICKTOCK_PIEENGINE_QML_DIR} ${TICKTOCK_INPUT_QML_DIR} ${TICKTOCK_CONTROLS_QML_DIR})
        set(_qml_path "${_qml_path}:${_dir}")
    endforeach()
    add_test(NAME tick-tock-home-search.e2e.home-search
        COMMAND sh "${CMAKE_CURRENT_SOURCE_DIR}/e2e/test-home-search.sh"
            $<TARGET_FILE:tick-tock-home> "${_qml_path}" "${TICKTOCK_INPUT_MATRIX}"
            $<TARGET_FILE:ticktock-home-fake-input> $<TARGET_FILE:ticktock-home-test-window>
            "${PROJECT_SOURCE_DIR}/src/host/homeapp/kwinscript" $<TARGET_FILE:ticktock-krunner-probe>
            $<TARGET_FILE:ticktock-home-fake-windows> $<TARGET_FILE:ticktock-home-no-core>)
    set_tests_properties(tick-tock-home-search.e2e.home-search PROPERTIES LABELS e2e TIMEOUT 900)
    if(TARGET Plasma::ActivitiesStats)
        set_property(TEST tick-tock-home-search.e2e.home-search APPEND PROPERTY ENVIRONMENT TICKTOCK_EXPECT_RECENT=1)
    endif()
    if(TARGET KF6::Crash)
        set_property(TEST tick-tock-home-search.e2e.home-search APPEND PROPERTY ENVIRONMENT TICKTOCK_EXPECT_KCRASH=1)
    endif()
    # The warm-up at start goes unnoticed (tests/e2e/test-warmup.sh).
    add_test(NAME tick-tock-home-search.e2e.warmup
        COMMAND sh "${CMAKE_CURRENT_SOURCE_DIR}/e2e/test-warmup.sh"
            $<TARGET_FILE:tick-tock-home> "${_qml_path}" "${TICKTOCK_INPUT_MATRIX}"
            $<TARGET_FILE:ticktock-home-fake-input> $<TARGET_FILE:ticktock-home-test-window> $<TARGET_FILE:ticktock-home-no-core>)
    set_tests_properties(tick-tock-home-search.e2e.warmup PROPERTIES LABELS e2e TIMEOUT 200)
    # The first search of a login: KRunner's plugins are there, and KDE's unit
    # converter comes with the first number and unit (tests/e2e/test-first-search.sh).
    add_test(NAME tick-tock-home-search.e2e.first-search
        COMMAND sh "${CMAKE_CURRENT_SOURCE_DIR}/e2e/test-first-search.sh"
            $<TARGET_FILE:tick-tock-home> "${_qml_path}" "${TICKTOCK_INPUT_MATRIX}"
            $<TARGET_FILE:ticktock-home-fake-input> $<TARGET_FILE:ticktock-home-no-core>)
    set_tests_properties(tick-tock-home-search.e2e.first-search PROPERTIES LABELS e2e TIMEOUT 240)
    # The pie opens with only its theme's motion: KWin's "Scale" effect leaves
    # its surface alone (tests/e2e/test-no-kwin-effect.sh).
    add_test(NAME tick-tock-home-search.e2e.no-kwin-effect
        COMMAND sh "${CMAKE_CURRENT_SOURCE_DIR}/e2e/test-no-kwin-effect.sh"
            $<TARGET_FILE:tick-tock-home> "${_qml_path}" "${TICKTOCK_INPUT_MATRIX}"
            $<TARGET_FILE:ticktock-home-fake-input> $<TARGET_FILE:ticktock-home-test-window> $<TARGET_FILE:ticktock-home-no-core>)
    set_tests_properties(tick-tock-home-search.e2e.no-kwin-effect PROPERTIES LABELS e2e TIMEOUT 180)
    # A window that opens while the pie is up takes the keyboard; the pie
    # takes it back, and the window is active again after it
    # (tests/e2e/test-new-window.sh).
    add_test(NAME tick-tock-home-search.e2e.new-window
        COMMAND sh "${CMAKE_CURRENT_SOURCE_DIR}/e2e/test-new-window.sh"
            $<TARGET_FILE:tick-tock-home> "${_qml_path}" "${TICKTOCK_INPUT_MATRIX}"
            $<TARGET_FILE:ticktock-home-fake-input> $<TARGET_FILE:ticktock-home-test-window> $<TARGET_FILE:ticktock-home-no-core>)
    set_tests_properties(tick-tock-home-search.e2e.new-window PROPERTIES LABELS e2e TIMEOUT 180 SKIP_RETURN_CODE 77)
    # A finger's submenus are child rings with a PC handheld's rows of the input
    # matrix, and with the desktop's no input's are (tests/e2e/test-handheld.sh).
    foreach(_rows handheld desktop)
        add_test(NAME tick-tock-home-search.e2e.rows-${_rows}
            COMMAND sh "${CMAKE_CURRENT_SOURCE_DIR}/e2e/test-handheld.sh" ${_rows}
                $<TARGET_FILE:tick-tock-home> "${_qml_path}" "${TICKTOCK_INPUT_MATRIX}"
                $<TARGET_FILE:ticktock-home-fake-input> $<TARGET_FILE:ticktock-home-no-core>)
        set_tests_properties(tick-tock-home-search.e2e.rows-${_rows} PROPERTIES LABELS e2e TIMEOUT 240 SKIP_RETURN_CODE 77)
    endforeach()
    # The Music slice in its three states, changing under an open pie, and the
    # music control from every key (tests/e2e/test-music.sh).
    add_test(NAME tick-tock-home-search.e2e.music
        COMMAND sh "${CMAKE_CURRENT_SOURCE_DIR}/e2e/test-music.sh"
            $<TARGET_FILE:tick-tock-home> "${_qml_path}" "${TICKTOCK_INPUT_MATRIX}"
            $<TARGET_FILE:ticktock-home-fake-input> $<TARGET_FILE:ticktock-home-test-window> $<TARGET_FILE:ticktock-home-fake-windows>)
    set_tests_properties(tick-tock-home-search.e2e.music PROPERTIES LABELS e2e TIMEOUT 200 SKIP_RETURN_CODE 77)
    # The clipboard history and the Meta+V reel: kept through data-control,
    # no secret, newest first, pasted with Shift+Insert (tests/e2e/test-clipboard.sh).
    add_test(NAME tick-tock-home-search.e2e.clipboard
        COMMAND sh "${CMAKE_CURRENT_SOURCE_DIR}/e2e/test-clipboard.sh"
            $<TARGET_FILE:tick-tock-home> "${_qml_path}" "${TICKTOCK_INPUT_MATRIX}"
            $<TARGET_FILE:ticktock-home-fake-input> $<TARGET_FILE:ticktock-home-test-copier> $<TARGET_FILE:ticktock-home-no-core>)
    set_tests_properties(tick-tock-home-search.e2e.clipboard PROPERTIES LABELS e2e TIMEOUT 200)
    # The pie on two outputs of different scale (1.0 and 1.25): on the
    # output under the point, at its scale (tests/e2e/test-outputs.sh).
    add_test(NAME tick-tock-home-search.e2e.outputs
        COMMAND sh "${CMAKE_CURRENT_SOURCE_DIR}/e2e/test-outputs.sh"
            $<TARGET_FILE:tick-tock-home> "${_qml_path}" "${TICKTOCK_INPUT_MATRIX}" $<TARGET_FILE:ticktock-home-no-core>
            $<TARGET_FILE:ticktock-home-fake-windows> $<TARGET_FILE:ticktock-home-fake-input>)
    set_tests_properties(tick-tock-home-search.e2e.outputs PROPERTIES LABELS e2e TIMEOUT 240 SKIP_RETURN_CODE 77)
else()
    message(STATUS "tick-tock-home-search: the end-to-end test needs the host layer, kwin_wayland, the org.ticktock.pieengine and org.ticktock.input QML modules and the input matrix; skipped")
endif()
