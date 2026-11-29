# SPDX-FileCopyrightText: Tick-Tock contributors
# SPDX-License-Identifier: GPL-2.0-or-later

# Milestone M0 placeholder test: the core reports the project version.
add_executable(homesearch_core_version_test core_version_test.cpp)
target_link_libraries(homesearch_core_version_test PRIVATE TickTock::HomeSearchCore)
target_compile_definitions(homesearch_core_version_test PRIVATE EXPECTED_VERSION="${PROJECT_VERSION}")
add_test(NAME tick-tock-home-search.core.version COMMAND homesearch_core_version_test)
