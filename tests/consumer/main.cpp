// SPDX-FileCopyrightText: Tick-Tock contributors
// SPDX-License-Identifier: GPL-2.0-or-later

#include <ticktock_homesearch.h>

#include <cstdio>

int main()
{
    const auto v = ticktock::homesearch::version();
    std::printf("found tick-tock-home-search %.*s\n", int(v.size()), v.data());
    return v.empty() ? 1 : 0;
}
