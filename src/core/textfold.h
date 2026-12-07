// SPDX-FileCopyrightText: Tick-Tock contributors
// SPDX-License-Identifier: GPL-2.0-or-later
//
// Text folding for matching and sorting, with the standard library only (the
// core has no Qt; HS-11). It covers what the Latin script needs most: ASCII,
// Latin-1 and Latin Extended-A. Other scripts pass through unchanged, so they
// match exactly as typed and sort by code point.

#pragma once

#include <string>

namespace ticktock::homesearch
{

/// `utf8` with capitals made small: "Écran" gives "écran", "ŁÓDŹ" "łódź".
std::string foldCase(const std::string &utf8);

/// A key to sort names by: case folded, and each accented letter as its base
/// letter ("Écran" gives "ecran", "Straße" "strasse"), so "Écran" sorts among
/// the e's, between "apple" and "Zed".
std::string sortKey(const std::string &utf8);

} // namespace ticktock::homesearch
