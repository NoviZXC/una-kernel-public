/**
 ******************************************************************************
 * @file    NotificationText_test.cpp
 * @brief   Typographic characters in notification text become plain ones.
 ******************************************************************************
 */

#include <gtest/gtest.h>

#include "NotificationText.hpp"

#include <string>

namespace NT = NotificationText;

TEST(NotificationText, LeavesPlainTextAlone)
{
    EXPECT_EQ(NT::simplified("Team sync, room 4 (A&B) - 50% done!"),
              "Team sync, room 4 (A&B) - 50% done!");
    EXPECT_EQ(NT::simplified(""), "");
    EXPECT_EQ(NT::simplified("line 1\nline 2"), "line 1\nline 2");
}

TEST(NotificationText, AndroidCalendarTimes)
{
    // Thin spaces around an en dash, narrow no-break space before AM/PM.
    EXPECT_EQ(NT::simplified("10:00 – 11:00 AM"), "10:00 - 11:00 AM");
    EXPECT_EQ(NT::simplified("Today · 9:30 PM"), "Today - 9:30 PM");
}

TEST(NotificationText, SpacesBecomePlainSpaces)
{
    for (const char* s : {" ", " ", " ", " ", " ", " ",
                          " ", " ", "　", " "}) {
        EXPECT_EQ(NT::simplified(std::string("a") + s + "b"), "a b") << s;
    }
}

TEST(NotificationText, DashesBecomeHyphens)
{
    for (const char* s : {"‐", "‑", "‒", "–", "—", "―", "−"}) {
        EXPECT_EQ(NT::simplified(std::string("a") + s + "b"), "a-b") << s;
    }
}

TEST(NotificationText, QuotesBecomeStraight)
{
    EXPECT_EQ(NT::simplified("don’t ‘this’"), "don't 'this'");
    EXPECT_EQ(NT::simplified("“Hi” „low‟ «fr»"),
              "\"Hi\" \"low\" \"fr\"");
    EXPECT_EQ(NT::simplified("5′ 11″"), "5' 11\"");
    EXPECT_EQ(NT::simplified("‹a›"), "<a>");
}

TEST(NotificationText, EllipsisAndBullets)
{
    EXPECT_EQ(NT::simplified("Wait…"), "Wait...");
    EXPECT_EQ(NT::simplified("• one ‧ two ∙ three"), "- one - two - three");
}

TEST(NotificationText, InvisibleMarksAreDropped)
{
    // Android often wraps names in direction isolates.
    EXPECT_EQ(NT::simplified("⁨Alex⁩: hi"), "Alex: hi");
    EXPECT_EQ(NT::simplified("﻿a​b‌c‍d‎e‏f⁠g­h"), "abcdefgh");
    EXPECT_EQ(NT::simplified("‪x‮y‬⁦⁧"), "xy");
    EXPECT_EQ(NT::simplified("❤️"), "❤");   // only the variation selector
}

TEST(NotificationText, SeparatorsBecomeNewlines)
{
    EXPECT_EQ(NT::simplified("a b c"), "a\nb\nc");
}

TEST(NotificationText, KeepsOtherCharactersAsTheyAre)
{
    // Accented letters, Cyrillic, symbols and emoji are left for the font
    // (which may still show them as "?").
    const std::string kept = "café Привет € \U0001F600";
    EXPECT_EQ(NT::simplified(kept), kept);
}

TEST(NotificationText, KeepsInvalidUtf8BytesAsTheyAre)
{
    const std::string bad = std::string("a\xE2\x80") + "b" + "\xC0\xA0" + "\xED\xA0\x80" + "\xFF";
    EXPECT_EQ(NT::simplified(bad), bad);
    // A cut-off sequence at the end, after a replaced one.
    EXPECT_EQ(NT::simplified(std::string("–\xE2\x80")), std::string("-\xE2\x80"));
}

TEST(NotificationText, NeverGrows)
{
    const std::string s = "……– ’“⁨x⁩";
    EXPECT_LE(NT::simplified(s).size(), s.size());
}

TEST(NotificationText, SimplifyChangesTheStringInPlace)
{
    std::string s = "10 AM";
    NT::simplify(s);
    EXPECT_EQ(s, "10 AM");
}
