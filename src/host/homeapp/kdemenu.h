// SPDX-FileCopyrightText: Tick-Tock contributors
// SPDX-License-Identifier: GPL-2.0-or-later
//
// The apps of KDE's application menu, as Plasma's launcher (Kickoff) shows
// them: KServiceGroup's tree, built by kbuildsycoca from
// $XDG_MENU_PREFIX applications.menu (plasma-applications.menu in Plasma),
// with kmenuedit's applications-kmenuedit.menu merged in. So hidden entries,
// OnlyShowIn and NotShowIn, kmenuedit's edits and the menu's own filing are
// the launcher's.
#pragma once

#include <homemenu.h>

#include <KService>

#include <QString>

#include <vector>

namespace ticktock::homesearch
{

/// A desktop file's id without ".desktop" ("org.kde.konsole").
QString appIdOf(const KService::Ptr &service);

/// The home pie's App for a service: its name, its icon if the theme or the
/// file has it (empty otherwise, for the generic one), and its categories.
App appOf(const KService::Ptr &service);

/// Every app in KDE's menu, once each (where it first appears, the menu's
/// order), with the top-level folder it is filed under (App::menuFolder).
std::vector<App> appsFromKdeMenu();

} // namespace ticktock::homesearch
