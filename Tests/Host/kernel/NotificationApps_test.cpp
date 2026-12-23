// Host unit tests for the notification source-app table, the icon composer
// and the UTF-8 sanitiser used by the full-screen notification screens.

#include <gtest/gtest.h>

#include <cstring>
#include <string>
#include <vector>

#include "Components/Shared/NotificationApps.hpp"

using NotifApps::Find;
using NotifApps::NotifGlyph;
using Cat = PhoneNotification::Category;

namespace {

std::string Sanitize(const char *in, size_t outLen = 256)
{
    std::string buf(outLen, '\xAA');
    const size_t n = NotifApps::SanitizeUtf8(in, buf.data(), outLen);
    EXPECT_EQ(buf[n], '\0');
    return std::string(buf.c_str());
}

} // namespace

TEST(NotificationApps, FindsIosAndAndroidIdsOfTheSameApp)
{
    const auto *ios = Find("net.whatsapp.WhatsApp");
    const auto *android = Find("com.whatsapp");
    ASSERT_NE(ios, nullptr);
    ASSERT_NE(android, nullptr);
    EXPECT_STREQ(ios->name, "WhatsApp");
    EXPECT_STREQ(android->name, "WhatsApp");
    EXPECT_EQ(ios->glyph, NotifGlyph::Chat);
}

TEST(NotificationApps, MatchIsCaseInsensitive)
{
    const auto *app = Find("COM.BURBN.INSTAGRAM");
    ASSERT_NE(app, nullptr);
    EXPECT_STREQ(app->name, "Instagram");
}

TEST(NotificationApps, BusinessVariantIsNotTakenForTheMainApp)
{
    const auto *app = Find("com.whatsapp.w4b");
    ASSERT_NE(app, nullptr);
    EXPECT_STREQ(app->name, "WA Business");
}

TEST(NotificationApps, IdCutAtTheRequestedLengthStillMatches)
{
    // "com.google.android.apps.messaging" is 33 bytes; the kernel asks for 32.
    const std::string full = "com.google.android.apps.messaging";
    ASSERT_GT(full.size(), NotifApps::kMaxAppIdLen);
    const auto *app = Find(full.substr(0, NotifApps::kMaxAppIdLen));
    ASSERT_NE(app, nullptr);
    EXPECT_STREQ(app->name, "Messages");
}

TEST(NotificationApps, ShorterPrefixDoesNotMatch)
{
    EXPECT_EQ(Find("com.google.android"), nullptr);
    EXPECT_EQ(Find("net.whatsapp"), nullptr);
}

TEST(NotificationApps, UnknownOrEmptyIdIsNotFound)
{
    EXPECT_EQ(Find(""), nullptr);
    EXPECT_EQ(Find("com.example.unknown"), nullptr);
}

TEST(NotificationApps, CommonAppsAreKnown)
{
    const char *ids[] = {"net.whatsapp.WhatsApp", "com.linkedin.LinkedIn",
            "com.burbn.instagram", "com.google.Gmail", "com.Slack"};
    for (const char *id : ids) {
        EXPECT_NE(Find(id), nullptr) << id;
    }
}

TEST(NotificationApps, ResolveFallsBackOnTheCategory)
{
    auto mail = NotifApps::Resolve("com.example.mail", Cat::EMAIL);
    EXPECT_EQ(mail.name, nullptr);
    EXPECT_EQ(mail.glyph, NotifGlyph::Mail);

    auto call = NotifApps::Resolve("", Cat::MISSED_CALL);
    EXPECT_EQ(call.glyph, NotifGlyph::Phone);

    auto other = NotifApps::Resolve("com.example.x", Cat::MESSAGE);
    EXPECT_EQ(other.glyph, NotifGlyph::Generic);

    auto known = NotifApps::Resolve("com.linkedin.android", Cat::MESSAGE);
    EXPECT_STREQ(known.name, "LinkedIn");
    EXPECT_EQ(known.glyph, NotifGlyph::Work);
}

TEST(NotificationApps, IconIsADiscWithTransparentCorners)
{
    uint8_t px[NotifApps::kIconWH * NotifApps::kIconWH];
    std::memset(px, 0x55, sizeof(px));
    NotifApps::ComposeIcon({nullptr, NotifGlyph::Chat, {0, 3, 1}}, px);

    constexpr uint32_t W = NotifApps::kIconWH;
    // Corners: alpha 0.
    EXPECT_EQ(px[0] >> 6, 0);
    EXPECT_EQ(px[W - 1] >> 6, 0);
    EXPECT_EQ(px[(W - 1) * W] >> 6, 0);
    // Edge midpoint inside the disc, outside the glyph: opaque accent.
    const uint8_t edge = px[(W / 2) * W + 3];
    EXPECT_EQ(edge >> 6, 3);
    EXPECT_EQ(edge & 0x3F, (1 << 4) | (3 << 2) | 0);
}

TEST(NotificationApps, GlyphIsWhiteOnDarkAndBlackOnLightAccents)
{
    constexpr uint32_t W = NotifApps::kIconWH;
    uint8_t px[W * W];

    // Mail glyph: body of the envelope near its lower middle is solid.
    const uint32_t probe = 22 * W + 18;

    NotifApps::ComposeIcon({nullptr, NotifGlyph::Mail, {0, 0, 2}}, px);
    EXPECT_EQ(px[probe], 0xFF);         // opaque white

    NotifApps::ComposeIcon({nullptr, NotifGlyph::Mail, {3, 3, 0}}, px);
    EXPECT_EQ(px[probe], 0xC0);         // opaque black
}

TEST(NotificationApps, SanitizeKeepsLatinAccents)
{
    EXPECT_EQ(Sanitize("¿Mañana a las 7? Sí, ánimo"), "¿Mañana a las 7? Sí, ánimo");
}

TEST(NotificationApps, SanitizeDropsEmojiAndCollapsesSpaces)
{
    // U+1F602 (4 bytes), U+2764 + U+FE0F (heart with selector), ZWJ family.
    EXPECT_EQ(Sanitize("Ok \xF0\x9F\x98\x82 nos vemos"), "Ok nos vemos");
    EXPECT_EQ(Sanitize("Te quiero \xE2\x9D\xA4\xEF\xB8\x8F"), "Te quiero");
    EXPECT_EQ(Sanitize("\xF0\x9F\x91\xA8\xE2\x80\x8D\xF0\x9F\x91\xA9 hola"), "hola");
}

TEST(NotificationApps, SanitizeKeepsNewlines)
{
    EXPECT_EQ(Sanitize("Asunto\nCuerpo"), "Asunto\nCuerpo");
}

TEST(NotificationApps, SanitizeDropsMalformedBytes)
{
    EXPECT_EQ(Sanitize("a\x80" "b\xC3"), "ab");
    EXPECT_EQ(Sanitize("x\xE2\x28\xA1y"), "x(y");
}

TEST(NotificationApps, SanitizeNeverSplitsACharacterWhenTruncating)
{
    // "ñ" is 2 bytes; a 3-byte buffer holds "a" + NUL after the 2-byte ñ
    // would not fit with its terminator.
    EXPECT_EQ(Sanitize("añb", 3), "a");
    EXPECT_EQ(Sanitize("añb", 4), "añ");
}

TEST(NotificationApps, SanitizeHandlesNullAndEmpty)
{
    char out[4] = {'x', 'x', 'x', 'x'};
    EXPECT_EQ(NotifApps::SanitizeUtf8(nullptr, out, sizeof(out)), 0u);
    EXPECT_EQ(out[0], '\0');
    EXPECT_EQ(Sanitize(""), "");
    EXPECT_EQ(NotifApps::SanitizeUtf8("abc", nullptr, 0), 0u);
}

TEST(NotificationApps, SmallIconIsADiscWithAGlyph)
{
    constexpr uint32_t W = NotifApps::kIconSmallWH;
    uint8_t px[W * W];
    NotifApps::ComposeIcon({nullptr, NotifGlyph::Mail, {0, 0, 2}}, px, W);
    EXPECT_EQ(px[0] >> 6, 0);                       // transparent corner
    EXPECT_EQ(px[(W / 2) * W + 1] >> 6, 3);         // opaque edge
    int white = 0;
    for (uint8_t p : px) {
        white += (p == 0xFF);
    }
    EXPECT_GT(white, 40);                           // the glyph is there
}

TEST(NotificationApps, ComposeRejectsOutOfRangeSizes)
{
    uint8_t px[4] = {1, 2, 3, 4};
    NotifApps::ComposeIcon({nullptr, NotifGlyph::Chat, {0, 3, 1}}, px, 2);
    EXPECT_EQ(px[0], 1);
}

namespace {
std::vector<int> Burst(std::vector<uint32_t> rx, size_t maxItems = NotifApps::kBurstMax)
{
    uint8_t idx[NotifApps::kBurstMax] {};
    const size_t n = NotifApps::SelectBurst(rx.data(), rx.size(),
            NotifApps::kBurstGapMs, maxItems, idx);
    return std::vector<int>(idx, idx + n);
}
} // namespace

TEST(NotificationApps, LoneNotificationIsABurstOfOne)
{
    EXPECT_EQ(Burst({100000}), (std::vector<int>{0}));
    // An older one 31 s before does not join.
    EXPECT_EQ(Burst({100000, 131001}), (std::vector<int>{1}));
}

TEST(NotificationApps, NotificationsWithin30sGroupOldestFirst)
{
    // Unordered input: 0 s, 50 s, 25 s.
    EXPECT_EQ(Burst({100000, 150000, 125000}), (std::vector<int>{0, 2, 1}));
}

TEST(NotificationApps, BurstStopsAtTheFirstGapOver30s)
{
    // 0 s, 10 s | 60 s, 80 s: only the last two.
    EXPECT_EQ(Burst({0, 10000, 60000, 80000}), (std::vector<int>{2, 3}));
}

TEST(NotificationApps, BurstKeepsTheNewestWhenCapped)
{
    EXPECT_EQ(Burst({1000, 2000, 3000, 4000}, 2), (std::vector<int>{2, 3}));
}

TEST(NotificationApps, EqualArrivalTimesAreBothKept)
{
    EXPECT_EQ(Burst({5000, 5000}).size(), 2u);
}

TEST(NotificationApps, EmptyBurst)
{
    EXPECT_TRUE(Burst({}).empty());
}
