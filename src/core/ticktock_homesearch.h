// SPDX-FileCopyrightText: Tick-Tock contributors
// SPDX-License-Identifier: GPL-2.0-or-later

// Core layer of tick-tock-home-search: the C++ standard library and the pie
// engine's menu model (KDE foundations p. 10). The home pie is homemenu.h, the
// search overlay's model search.h.

#pragma once

#include <string_view>

namespace ticktock::homesearch
{
/// Version of this component's core library, for example "0.1.0".
std::string_view version() noexcept;
}
