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

#include <QDateTime>
#include <QString>

#include <set>
#include <string>
#include <utility>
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

/// What is installed, kept between summons: reading it took 8 of the 50 ms a
/// summon works before the pie shows. It is read again when KService's
/// database was written since (an app installed, removed or edited, or
/// kmenuedit's changes) or the icon theme is another.
class InstalledApps
{
public:
    struct Found {
        std::vector<App> apps; ///< Every app of KDE's menu; without a menu, every app KService knows.
        bool fromMenu = false; ///< They are the menu's.
        bool systemSettings = false; ///< System Settings itself.
        std::set<std::string> settingsModules; ///< Of the modules asked for, the installed ones (KCM ids).
    };

    /// `modules`: the System Settings modules to look for (KCM ids).
    explicit InstalledApps(std::set<std::string> modules = {});

    /// What is installed now. Checks KService's database first, as every
    /// look at it does.
    const Found &now();

    /// How often it was read in full (for tests).
    int reads() const
    {
        return m_reads;
    }

private:
    /// The database and the icon theme it was read with.
    struct Stamp {
        QString database;
        QDateTime written;
        QString iconTheme;
        bool operator==(const Stamp &) const = default;
    };

    std::set<std::string> m_modules;
    Found m_found;
    Stamp m_stamp;
    bool m_kept = false;
    int m_reads = 0;
    /// Apps whose icon was not there, with the icon's name: looked for again
    /// each time, since an installer may write the icon after the app.
    std::vector<std::pair<std::size_t, QString>> m_withoutIcon;
};

} // namespace ticktock::homesearch
