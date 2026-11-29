// SPDX-FileCopyrightText: Tick-Tock contributors
// SPDX-License-Identifier: GPL-2.0-or-later

#include "ticktock_homesearch.h"
#include "ticktock_homesearch_version.h"

namespace ticktock::homesearch
{
std::string_view version() noexcept
{
    return TICKTOCK_HOMESEARCH_VERSION_STRING;
}
}
