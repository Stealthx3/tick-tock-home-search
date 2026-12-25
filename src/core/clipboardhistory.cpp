// SPDX-FileCopyrightText: Tick-Tock contributors
// SPDX-License-Identifier: GPL-2.0-or-later

#include "clipboardhistory.h"

#include <algorithm>
#include <utility>

namespace ticktock::homesearch
{

namespace
{
/// Overwrites a string's bytes in place, then empties it. A volatile write,
/// so the compiler keeps it although the string is freed right after.
void scrub(std::string &s)
{
    volatile char *p = s.data();
    for (std::size_t i = 0; i < s.size(); ++i) {
        p[i] = 0;
    }
    s.clear();
    s.shrink_to_fit();
}

bool isSpace(unsigned char c)
{
    return c == ' ' || c == '\t' || c == '\n' || c == '\r' || c == '\f' || c == '\v';
}

/// `s` with every run of white space as one space, trimmed at both ends.
std::string folded(const std::string &s, std::size_t limitBytes)
{
    std::string out;
    out.reserve(std::min(s.size(), limitBytes));
    bool space = false;
    for (const unsigned char c : s) {
        if (out.size() >= limitBytes) {
            break;
        }
        if (isSpace(c)) {
            space = !out.empty();
            continue;
        }
        if (space) {
            out += ' ';
            space = false;
        }
        out += char(c);
    }
    return out;
}

/// `s` cut to `maxChars` code points, "…" in place of the rest.
std::string cut(const std::string &s, std::size_t maxChars)
{
    std::size_t chars = 0;
    for (std::size_t i = 0; i < s.size(); ++i) {
        if ((static_cast<unsigned char>(s[i]) & 0xC0) == 0x80) {
            continue; // a continuation byte
        }
        if (chars == maxChars) {
            std::string out = s.substr(0, i);
            while (!out.empty() && out.back() == ' ') {
                out.pop_back();
            }
            return out + "\xe2\x80\xa6";
        }
        ++chars;
    }
    return s;
}

std::string replaced(std::string text, const std::string &marker, const std::string &value)
{
    if (const std::size_t at = text.find(marker); at != std::string::npos) {
        text.replace(at, marker.size(), value);
    }
    return text;
}

std::string entryName(const ClipboardEntry &e, const ClipboardWords &words)
{
    if (e.kind == ClipboardEntry::Kind::Image) {
        return replaced(replaced(words.image, "%1", std::to_string(e.width)), "%2", std::to_string(e.height));
    }
    return clipboardRimName(e);
}

pieengine::MenuItem leaf(const std::string &id, const std::string &label, const std::string &icon, const char *action, std::uint64_t entry)
{
    pieengine::MenuItem item;
    item.id = id;
    item.label = label;
    item.icon = icon;
    item.action.type = action;
    item.action.args["entry"] = std::to_string(entry);
    return item;
}
} // namespace

bool ClipboardEntry::sameContent(const ClipboardEntry &other) const
{
    return kind == other.kind && text == other.text && html == other.html && image == other.image;
}

void wipe(ClipboardEntry &entry)
{
    scrub(entry.text);
    scrub(entry.html);
    scrub(entry.image);
    entry.width = entry.height = 0;
}

ClipboardHistory::ClipboardHistory(ClipboardLimits limits)
    : m_limits(limits)
{
}

ClipboardHistory::~ClipboardHistory()
{
    clear();
}

ClipboardHistory::Added ClipboardHistory::add(ClipboardEntry entry)
{
    const bool image = entry.kind == ClipboardEntry::Kind::Image;
    if (image ? entry.image.empty() || !m_limits.keepImages : entry.text.empty()) {
        wipe(entry);
        return Added::Refused;
    }
    const bool tooLarge = image ? entry.image.size() > m_limits.maxImageBytes || entry.width > m_limits.maxImageSide || entry.height > m_limits.maxImageSide
                                : entry.text.size() + entry.html.size() > m_limits.maxTextBytes;
    if (tooLarge || entry.bytes() > m_limits.maxTotalBytes) {
        wipe(entry);
        return Added::TooLarge;
    }
    const auto same = std::find_if(m_entries.begin(), m_entries.end(), [&](const ClipboardEntry &e) {
        return e.sameContent(entry);
    });
    if (same != m_entries.end()) {
        ClipboardEntry kept = std::move(*same);
        m_entries.erase(same);
        kept.copiedAt = entry.copiedAt;
        wipe(entry);
        m_entries.push_front(std::move(kept));
        return Added::MovedUp;
    }
    entry.id = m_nextId++;
    m_entries.push_front(std::move(entry));
    trim();
    return Added::Kept;
}

std::size_t ClipboardHistory::bytes() const
{
    std::size_t n = 0;
    for (const ClipboardEntry &e : m_entries) {
        n += e.bytes();
    }
    return n;
}

const ClipboardEntry *ClipboardHistory::find(std::uint64_t id) const
{
    const auto it = std::find_if(m_entries.begin(), m_entries.end(), [id](const ClipboardEntry &e) {
        return e.id == id;
    });
    return it == m_entries.end() ? nullptr : &*it;
}

bool ClipboardHistory::moveToTop(std::uint64_t id, std::int64_t now)
{
    const auto it = std::find_if(m_entries.begin(), m_entries.end(), [id](const ClipboardEntry &e) {
        return e.id == id;
    });
    if (it == m_entries.end()) {
        return false;
    }
    ClipboardEntry e = std::move(*it);
    m_entries.erase(it);
    e.copiedAt = now;
    m_entries.push_front(std::move(e));
    return true;
}

bool ClipboardHistory::remove(std::uint64_t id)
{
    const auto it = std::find_if(m_entries.begin(), m_entries.end(), [id](const ClipboardEntry &e) {
        return e.id == id;
    });
    if (it == m_entries.end()) {
        return false;
    }
    wipe(*it);
    m_entries.erase(it);
    return true;
}

void ClipboardHistory::clear()
{
    for (ClipboardEntry &e : m_entries) {
        wipe(e);
    }
    m_entries.clear();
}

void ClipboardHistory::setLimits(ClipboardLimits limits)
{
    m_limits = limits;
    if (!m_limits.keepImages) {
        for (auto it = m_entries.begin(); it != m_entries.end();) {
            if (it->kind == ClipboardEntry::Kind::Image) {
                wipe(*it);
                it = m_entries.erase(it);
            } else {
                ++it;
            }
        }
    }
    trim();
}

void ClipboardHistory::trim()
{
    while (m_entries.size() > std::max<std::size_t>(1, m_limits.maxEntries)) {
        wipe(m_entries.back());
        m_entries.pop_back();
    }
    // Over the total: the oldest image first (they are the large ones), then
    // the oldest text. The newest always stays.
    while (bytes() > m_limits.maxTotalBytes && m_entries.size() > 1) {
        auto victim = std::find_if(m_entries.rbegin(), std::prev(m_entries.rend()), [](const ClipboardEntry &e) {
            return e.kind == ClipboardEntry::Kind::Image;
        });
        if (victim == std::prev(m_entries.rend())) {
            victim = m_entries.rbegin();
        }
        wipe(*victim);
        m_entries.erase(std::next(victim).base());
    }
}

std::string clipboardRimName(const ClipboardEntry &entry, std::size_t maxChars)
{
    if (entry.kind != ClipboardEntry::Kind::Text) {
        return {};
    }
    // The first line with words in it.
    std::size_t start = 0;
    while (start < entry.text.size()) {
        std::size_t end = entry.text.find('\n', start);
        if (end == std::string::npos) {
            end = entry.text.size();
        }
        std::string line = folded(entry.text.substr(start, std::min<std::size_t>(end - start, maxChars * 8)), maxChars * 4 + 4);
        if (!line.empty()) {
            return cut(line, maxChars);
        }
        start = end + 1;
    }
    return {};
}

std::string clipboardHubText(const ClipboardEntry &entry, std::size_t maxChars)
{
    if (entry.kind != ClipboardEntry::Kind::Text) {
        return {};
    }
    return cut(folded(entry.text, maxChars * 4 + 4), maxChars);
}

pieengine::MenuItem clipboardReel(const ClipboardHistory &history, const ClipboardWords &words, const std::function<std::string(std::uint64_t)> &thumbnail)
{
    pieengine::MenuItem root;
    root.id = "clipboard";
    root.label = words.title;
    if (history.size() == 0) {
        // Nothing kept: the hub alone says so (a pie of one empty slot).
        root.label = words.empty;
        root.description = words.title;
        pieengine::MenuItem gap;
        gap.gap = true;
        root.items.push_back(gap);
        return root;
    }
    root.control.type = pieengine::ControlType::Reel;
    root.control.args["order"] = "kept"; // newest first, no letters
    for (const ClipboardEntry &e : history.entries()) {
        pieengine::MenuItem item = leaf("e" + std::to_string(e.id), e.kind == ClipboardEntry::Kind::Image ? entryName(e, words) : clipboardHubText(e),
                                        e.kind == ClipboardEntry::Kind::Image && thumbnail ? thumbnail(e.id) : std::string(), clipboardactions::Paste, e.id);
        if (words.describe) {
            item.description = words.describe(e);
        }
        root.items.push_back(std::move(item));
    }
    return root;
}

pieengine::MenuItem clipboardEntryPie(const ClipboardEntry &entry, const ClipboardWords &words)
{
    pieengine::MenuItem root;
    root.id = "clipboard-entry";
    root.label = entryName(entry, words);
    if (words.describe) {
        root.description = words.describe(entry);
    }
    root.items.push_back(leaf("paste", words.paste, "edit-paste", clipboardactions::Paste, entry.id));
    pieengine::MenuItem plain = leaf("paste-plain", words.pastePlain, "edit-paste-style", clipboardactions::PastePlain, entry.id);
    plain.enabled = entry.kind == ClipboardEntry::Kind::Text && !entry.html.empty();
    root.items.push_back(std::move(plain));
    root.items.push_back(leaf("remove", words.remove, "list-remove", clipboardactions::Remove, entry.id));
    pieengine::MenuItem clear = leaf("clear", words.clearAll, "edit-clear-history", clipboardactions::ClearAll, entry.id);
    clear.control.type = pieengine::ControlType::Pull; // destructive: pulled past the rim (rule 2.14)
    root.items.push_back(std::move(clear));
    return root;
}

std::optional<std::uint64_t> clipboardEntryId(const std::string &menuId)
{
    if (menuId.size() < 2 || menuId[0] != 'e') {
        return std::nullopt;
    }
    std::uint64_t id = 0;
    for (std::size_t i = 1; i < menuId.size(); ++i) {
        if (menuId[i] < '0' || menuId[i] > '9') {
            return std::nullopt;
        }
        id = id * 10 + std::uint64_t(menuId[i] - '0');
    }
    return id;
}

} // namespace ticktock::homesearch
