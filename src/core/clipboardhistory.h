// SPDX-FileCopyrightText: Tick-Tock contributors
// SPDX-License-Identifier: GPL-2.0-or-later
//
// Tick-Tock's own clipboard history (the maintainer, 2026-12-23: not
// Klipper's), with the standard library only. The host reads the clipboard
// (KSystemClipboard, Wayland's data-control) and hands each copy here; the
// core keeps a bounded list, newest first, and builds the Meta+V reel's
// menus from it (rule 2.15).
//
// In memory only (the maintainer, 2026-12-24): nothing is written to disk, so
// nothing copied outlives the session. Removing or clearing an entry
// overwrites its bytes before they are freed (best effort: copies the host's
// libraries made on the way are not reachable from here).
//
// Never log or print an entry's contents: only kinds, counts and sizes.

#pragma once

#include <menu.h>

#include <cstddef>
#include <cstdint>
#include <deque>
#include <functional>
#include <optional>
#include <string>

namespace ticktock::homesearch
{

/// One copy kept.
struct ClipboardEntry {
    enum class Kind { Text, Image };
    std::uint64_t id = 0; ///< Given by the history; never reused in a session.
    Kind kind = Kind::Text;
    std::string text; ///< UTF-8 (text entries).
    std::string html; ///< text/html as copied, or empty (text entries).
    std::string image; ///< The encoded image as offered (image entries).
    std::string imageType; ///< Its MIME type, e.g. "image/png".
    int width = 0, height = 0; ///< The image's size in pixels.
    std::int64_t copiedAt = 0; ///< Milliseconds on any clock the host uses.

    /// What the entry holds, in bytes.
    std::size_t bytes() const
    {
        return text.size() + html.size() + image.size();
    }
    /// The same copy: same kind and the same bytes.
    bool sameContent(const ClipboardEntry &other) const;
};

/// The bounds (ticktockrc [Clipboard], homesettings.kcfg). PLACEHOLDER
/// numbers, decided with the design note of 2026-12-23.
struct ClipboardLimits {
    std::size_t maxEntries = 20; ///< As Klipper's default.
    std::size_t maxTextBytes = 256 * 1024; ///< A longer text is not kept.
    std::size_t maxImageBytes = 4 * 1024 * 1024; ///< Encoded; a larger image is not kept.
    int maxImageSide = 4096; ///< Pixels; a larger image is not kept.
    std::size_t maxTotalBytes = 32 * 1024 * 1024; ///< In all: the oldest images go first, then the oldest texts.
    bool keepImages = true;
};

class ClipboardHistory
{
public:
    explicit ClipboardHistory(ClipboardLimits limits = {});
    ~ClipboardHistory();
    ClipboardHistory(const ClipboardHistory &) = delete;
    ClipboardHistory &operator=(const ClipboardHistory &) = delete;

    enum class Added {
        Kept, ///< A new entry, now the newest.
        MovedUp, ///< The same copy was kept already: it is the newest again.
        TooLarge, ///< Over a cap: not kept.
        Refused, ///< Empty, or an image while images are not kept.
    };
    /// Keeps `entry` as the newest (its id is set here). Drops the oldest
    /// past the bounds.
    Added add(ClipboardEntry entry);

    /// Newest first.
    const std::deque<ClipboardEntry> &entries() const
    {
        return m_entries;
    }
    std::size_t size() const
    {
        return m_entries.size();
    }
    std::size_t bytes() const;
    const ClipboardEntry *find(std::uint64_t id) const;
    const ClipboardEntry *newest() const
    {
        return m_entries.empty() ? nullptr : &m_entries.front();
    }
    /// Makes an entry the newest (it was pasted), with a new time.
    bool moveToTop(std::uint64_t id, std::int64_t now);
    bool remove(std::uint64_t id);
    void clear();

    const ClipboardLimits &limits() const
    {
        return m_limits;
    }
    /// New bounds: entries past them go at once.
    void setLimits(ClipboardLimits limits);

private:
    void trim();
    std::deque<ClipboardEntry> m_entries;
    ClipboardLimits m_limits;
    std::uint64_t m_nextId = 1;
};

/// Overwrites an entry's bytes, then empties it.
void wipe(ClipboardEntry &entry);

/// The name on the reel's rim: the first line with words, its spaces folded
/// to one, cut to `maxChars` characters (UTF-8 code points) with "…".
/// Images are the host's to name (they have no words): empty here.
std::string clipboardRimName(const ClipboardEntry &entry, std::size_t maxChars = 22);

/// The hub's text: the start of the whole text, every run of white space
/// folded to one space, cut to `maxChars` characters with "…".
std::string clipboardHubText(const ClipboardEntry &entry, std::size_t maxChars = 90);

/// Words the host translates.
struct ClipboardWords {
    std::string title = "Clipboard"; ///< The reel's name.
    std::string image = "Image %1×%2"; ///< An image's name: width, height.
    std::string paste = "Paste";
    std::string pastePlain = "Paste as plain text";
    std::string remove = "Remove";
    std::string clearAll = "Clear all";
    std::string empty = "Nothing copied yet";
    /// The hub's second line: the kind and the age, e.g. "Text · 2 min ago".
    /// Filled in by the host for each entry (its words for ages).
    std::function<std::string(const ClipboardEntry &)> describe;
};

/// Action types the reel's menus carry; args: "entry" (the entry's id).
namespace clipboardactions
{
inline constexpr const char *Paste = "clipboard.paste";
inline constexpr const char *PastePlain = "clipboard.paste-plain";
inline constexpr const char *Remove = "clipboard.remove";
inline constexpr const char *ClearAll = "clipboard.clear";
}

/// The Meta+V reel: a root reel in kept order (tick-tock-controls'
/// `order: "kept"`), newest first. Each entry picks Paste. Ids are "e<id>",
/// so no entry's words are in a path or a log. `thumbnail(id)` gives an
/// image entry's icon (the host's image provider URL).
pieengine::MenuItem clipboardReel(const ClipboardHistory &history, const ClipboardWords &words,
                                  const std::function<std::string(std::uint64_t)> &thumbnail);

/// The marked entry's own pie (the reel's More orbit): Paste, Paste as plain
/// text (dimmed when it has no HTML, rule 2.28), Remove, and Clear all as a
/// pull past the rim (rule 2.14). Its hub names the entry.
pieengine::MenuItem clipboardEntryPie(const ClipboardEntry &entry, const ClipboardWords &words);

/// The reel's entry id ("e<id>") read back, if it is one.
std::optional<std::uint64_t> clipboardEntryId(const std::string &menuId);

} // namespace ticktock::homesearch
