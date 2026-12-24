// SPDX-FileCopyrightText: Tick-Tock contributors
// SPDX-License-Identifier: GPL-2.0-or-later
//
// The clipboard history's core: bounds, an equal copy moving up, the caps,
// removing and clearing, the names on the reel and its menus. Made-up text
// only: the tests never hold anything copied, and never print an entry.

#include "clipboardhistory.h"

#include <QTest>

using namespace ticktock::homesearch;

namespace
{
ClipboardEntry text(const std::string &t, std::int64_t at = 0, const std::string &html = {})
{
    ClipboardEntry e;
    e.text = t;
    e.html = html;
    e.copiedAt = at;
    return e;
}

ClipboardEntry image(std::size_t bytes, int w = 640, int h = 480, char fill = 'x')
{
    ClipboardEntry e;
    e.kind = ClipboardEntry::Kind::Image;
    e.image.assign(bytes, fill);
    e.imageType = "image/png";
    e.width = w;
    e.height = h;
    return e;
}

std::vector<std::string> texts(const ClipboardHistory &h)
{
    std::vector<std::string> out;
    for (const ClipboardEntry &e : h.entries()) {
        out.push_back(e.text);
    }
    return out;
}
} // namespace

class ClipboardHistoryTest : public QObject
{
    Q_OBJECT

private Q_SLOTS:
    void newestFirstAndBounded()
    {
        ClipboardLimits limits;
        limits.maxEntries = 3;
        ClipboardHistory h(limits);
        for (const char *t : {"one", "two", "three", "four"}) {
            QVERIFY(h.add(text(t)) == ClipboardHistory::Added::Kept);
        }
        QCOMPARE(texts(h), (std::vector<std::string>{"four", "three", "two"}));
        // Ids are never reused.
        QCOMPARE(h.entries()[0].id, std::uint64_t(4));
        QVERIFY(!h.find(1));
    }

    void anEqualCopyMovesUp()
    {
        ClipboardHistory h;
        h.add(text("alpha", 1));
        h.add(text("beta", 2));
        const std::uint64_t alpha = h.entries()[1].id;
        QVERIFY(h.add(text("alpha", 3)) == ClipboardHistory::Added::MovedUp);
        QCOMPARE(texts(h), (std::vector<std::string>{"alpha", "beta"}));
        QCOMPARE(h.entries()[0].id, alpha); // the same entry, so its place in a reel is known
        QCOMPARE(h.entries()[0].copiedAt, std::int64_t(3));
        // The same words with other HTML are another copy.
        QVERIFY(h.add(text("alpha", 4, "<b>alpha</b>")) == ClipboardHistory::Added::Kept);
        QCOMPARE(h.size(), std::size_t(3));
    }

    void capsAndRefusals()
    {
        ClipboardLimits limits;
        limits.maxTextBytes = 10;
        limits.maxImageBytes = 100;
        limits.maxImageSide = 1000;
        ClipboardHistory h(limits);
        QVERIFY(h.add(text("")) == ClipboardHistory::Added::Refused);
        QVERIFY(h.add(text("0123456789A")) == ClipboardHistory::Added::TooLarge);
        QVERIFY(h.add(text("0123456789")) == ClipboardHistory::Added::Kept);
        QVERIFY(h.add(image(101)) == ClipboardHistory::Added::TooLarge);
        QVERIFY(h.add(image(50, 1001, 10)) == ClipboardHistory::Added::TooLarge);
        QVERIFY(h.add(image(50)) == ClipboardHistory::Added::Kept);
        limits.keepImages = false;
        h.setLimits(limits); // images go at once
        QCOMPARE(h.size(), std::size_t(1));
        QVERIFY(h.add(image(50)) == ClipboardHistory::Added::Refused);
    }

    void theTotalDropsTheOldestImagesFirst()
    {
        ClipboardLimits limits;
        limits.maxTotalBytes = 250;
        ClipboardHistory h(limits);
        h.add(image(100, 10, 10, 'a'));
        h.add(text("old text"));
        h.add(image(100, 10, 10, 'b'));
        QCOMPARE(h.size(), std::size_t(3));
        h.add(image(100, 10, 10, 'c')); // 308 bytes: the oldest image goes, the text stays
        QCOMPARE(h.size(), std::size_t(3));
        QCOMPARE(h.entries()[2].text, std::string("old text"));
        QVERIFY(h.bytes() <= 250);
    }

    void removeAndClear()
    {
        ClipboardHistory h;
        h.add(text("a"));
        h.add(text("b"));
        h.add(text("c"));
        QVERIFY(h.remove(h.entries()[1].id));
        QCOMPARE(texts(h), (std::vector<std::string>{"c", "a"}));
        QVERIFY(!h.remove(999));
        QVERIFY(h.moveToTop(h.entries()[1].id, 9));
        QCOMPARE(texts(h), (std::vector<std::string>{"a", "c"}));
        h.clear();
        QCOMPARE(h.size(), std::size_t(0));
        QCOMPARE(h.bytes(), std::size_t(0));
    }

    void wipeEmptiesTheEntry()
    {
        ClipboardEntry e = text("not for keeping", 0, "<i>x</i>");
        wipe(e);
        QVERIFY(e.text.empty());
        QVERIFY(e.html.empty());
        QCOMPARE(e.bytes(), std::size_t(0));
    }

    void rimAndHubNames()
    {
        QCOMPARE(clipboardRimName(text("\n  \n  Meeting   moved\tto 3 pm\nsecond line")), std::string("Meeting moved to 3 pm"));
        QCOMPARE(clipboardRimName(text("abcdefghijklmnopqrstuvwxyz"), 10), std::string("abcdefghij\xe2\x80\xa6"));
        // Cut by characters, not bytes: "é" is two bytes.
        QCOMPARE(clipboardRimName(text("\xc3\xa9\xc3\xa9\xc3\xa9\xc3\xa9"), 3), std::string("\xc3\xa9\xc3\xa9\xc3\xa9\xe2\x80\xa6"));
        QCOMPARE(clipboardRimName(image(10)), std::string());
        QCOMPARE(clipboardHubText(text("one\ntwo\n\nthree")), std::string("one two three"));
        QCOMPARE(clipboardHubText(text("word word word"), 9), std::string("word word\xe2\x80\xa6"));
    }

    void theReelKeepsTheOrderAndSaysNoWords()
    {
        ClipboardHistory h;
        h.add(text("older entry"));
        h.add(image(10, 1280, 720));
        h.add(text("newest entry"));
        ClipboardWords words;
        words.describe = [](const ClipboardEntry &e) {
            return e.kind == ClipboardEntry::Kind::Image ? std::string("an image") : std::string("a text");
        };
        const auto reel = clipboardReel(h, words, [](std::uint64_t id) {
            return "image://ticktock-clipboard/" + std::to_string(id);
        });
        QVERIFY(reel.control.type == ticktock::pieengine::ControlType::Reel);
        QCOMPARE(reel.control.args.at("order"), std::string("kept"));
        QCOMPARE(reel.items.size(), std::size_t(3));
        QCOMPARE(reel.items[0].label, std::string("newest entry"));
        QCOMPARE(reel.items[0].description, std::string("a text"));
        QCOMPARE(reel.items[1].label, std::string("Image 1280\xc3\x97" "720"));
        QCOMPARE(reel.items[1].icon, std::string("image://ticktock-clipboard/2"));
        // Ids and actions carry no words of the entry.
        for (const auto &item : reel.items) {
            QCOMPARE(item.action.type, std::string(clipboardactions::Paste));
            QVERIFY(clipboardEntryId(item.id));
            QCOMPARE(std::to_string(*clipboardEntryId(item.id)), item.action.args.at("entry"));
        }
        QVERIFY(!clipboardEntryId("paste"));
        QVERIFY(!clipboardEntryId("e1x"));
    }

    void anEmptyHistoryIsTheHubAlone()
    {
        ClipboardHistory h;
        const auto reel = clipboardReel(h, ClipboardWords{}, {});
        QVERIFY(reel.control.type == ticktock::pieengine::ControlType::None);
        QCOMPARE(reel.label, std::string("Nothing copied yet"));
        QCOMPARE(reel.items.size(), std::size_t(1));
        QVERIFY(reel.items[0].gap);
    }

    void theEntryPie()
    {
        ClipboardHistory h;
        h.add(text("plain"));
        h.add(text("rich", 0, "<b>rich</b>"));
        const ClipboardWords words;
        const auto rich = clipboardEntryPie(h.entries()[0], words);
        QCOMPARE(rich.label, std::string("rich"));
        QCOMPARE(rich.items.size(), std::size_t(4));
        QCOMPARE(rich.items[0].action.type, std::string(clipboardactions::Paste));
        QVERIFY(rich.items[1].enabled);
        QCOMPARE(rich.items[2].action.type, std::string(clipboardactions::Remove));
        QVERIFY(rich.items[3].control.type == ticktock::pieengine::ControlType::Pull);
        QCOMPARE(rich.items[3].action.type, std::string(clipboardactions::ClearAll));
        // Plain text has nothing to strip: dimmed in place (rule 2.28).
        const auto plain = clipboardEntryPie(h.entries()[1], words);
        QVERIFY(!plain.items[1].enabled);
        QCOMPARE(plain.items.size(), std::size_t(4));
    }
};

QTEST_GUILESS_MAIN(ClipboardHistoryTest)
#include "clipboardhistory_test.moc"
