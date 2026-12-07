// SPDX-FileCopyrightText: Tick-Tock contributors
// SPDX-License-Identifier: GPL-2.0-or-later

#include "textfold.h"

namespace ticktock::homesearch
{

namespace
{
// Reads one code point at `i` and moves past it; a byte that does not start a
// well-formed sequence is returned as itself (and never changed).
char32_t next(const std::string &s, std::size_t &i, bool &valid)
{
    const auto byte = [&](std::size_t k) {
        return static_cast<unsigned char>(s[k]);
    };
    const unsigned char b = byte(i);
    int extra = b < 0x80 ? 0 : (b & 0xE0) == 0xC0 ? 1 : (b & 0xF0) == 0xE0 ? 2 : (b & 0xF8) == 0xF0 ? 3 : -1;
    valid = extra >= 0 && i + std::size_t(extra) < s.size();
    for (int k = 1; valid && k <= extra; ++k) {
        valid = (byte(i + std::size_t(k)) & 0xC0) == 0x80;
    }
    if (!valid) {
        ++i;
        return b;
    }
    char32_t c = extra == 0 ? b : extra == 1 ? (b & 0x1F) : extra == 2 ? (b & 0x0F) : (b & 0x07);
    for (int k = 1; k <= extra; ++k) {
        c = (c << 6) | (byte(i + std::size_t(k)) & 0x3F);
    }
    i += std::size_t(extra) + 1;
    return c;
}

void append(std::string &out, char32_t c)
{
    if (c < 0x80) {
        out += char(c);
    } else if (c < 0x800) {
        out += char(0xC0 | (c >> 6));
        out += char(0x80 | (c & 0x3F));
    } else if (c < 0x10000) {
        out += char(0xE0 | (c >> 12));
        out += char(0x80 | ((c >> 6) & 0x3F));
        out += char(0x80 | (c & 0x3F));
    } else {
        out += char(0xF0 | (c >> 18));
        out += char(0x80 | ((c >> 12) & 0x3F));
        out += char(0x80 | ((c >> 6) & 0x3F));
        out += char(0x80 | (c & 0x3F));
    }
}

char32_t small(char32_t c)
{
    if ((c >= 'A' && c <= 'Z') || (c >= 0xC0 && c <= 0xDE && c != 0xD7)) {
        return c + 0x20;
    }
    if (c == 0x130) { // İ
        return 'i';
    }
    if (((c >= 0x100 && c <= 0x137) || (c >= 0x14A && c <= 0x177)) && c % 2 == 0) {
        return c + 1;
    }
    if (((c >= 0x139 && c <= 0x148) || (c >= 0x179 && c <= 0x17E)) && c % 2 == 1) {
        return c + 1;
    }
    if (c == 0x178) { // Ÿ
        return 0xFF;
    }
    return c;
}

// The base letters of U+00E0 to U+00FF and of U+0100 to U+017F (small and
// capital alike; the letters with no decomposition, such as ł and đ, by their
// look).
constexpr const char *latin1Base = "aaaaaaaceeeeiiiidnooooo/ouuuuyty";
constexpr const char *extendedABase =
    "aaaaaaccccccccddddeeeeeeeeeegggggggghhhhiiiiiiiiiiiijjkkkllllllllllnnnnnnnnnoooooooorrrrrrssssssssttttttuuuuuuuuuuuuwwyyyzzzzzzs";
} // namespace

std::string foldCase(const std::string &utf8)
{
    std::string out;
    out.reserve(utf8.size());
    for (std::size_t i = 0; i < utf8.size();) {
        bool valid = true;
        const char32_t c = next(utf8, i, valid);
        if (!valid) {
            out += char(c);
            continue;
        }
        append(out, small(c));
    }
    return out;
}

std::string sortKey(const std::string &utf8)
{
    std::string out;
    out.reserve(utf8.size());
    for (std::size_t i = 0; i < utf8.size();) {
        bool valid = true;
        const char32_t c = next(utf8, i, valid);
        if (!valid) {
            out += char(c);
            continue;
        }
        const char32_t s = small(c);
        if (s == 0xDF) { // ß
            out += "ss";
        } else if (s == 0xE6) { // æ
            out += "ae";
        } else if (s == 0xFE) { // þ
            out += "th";
        } else if (s == 0x153) { // œ
            out += "oe";
        } else if (s >= 0xE0 && s <= 0xFF && s != 0xF7) {
            out += latin1Base[s - 0xE0];
        } else if (s >= 0x100 && s <= 0x17F) {
            out += extendedABase[s - 0x100];
        } else {
            append(out, s);
        }
    }
    return out;
}

} // namespace ticktock::homesearch
