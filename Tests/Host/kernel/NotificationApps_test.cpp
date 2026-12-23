// Host unit tests for the notification source-app table, the icon composer
// and the UTF-8 sanitiser used by the full-screen notification screens.

#include <gtest/gtest.h>

#include <cmath>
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

    // WhatsApp green: white vanished on the reflective panel, so black.
    NotifApps::ComposeIcon({nullptr, NotifGlyph::Mail, {0, 3, 1}}, px);
    EXPECT_EQ(px[probe], 0xC0);
}

TEST(NotificationApps, SanitizeKeepsLatinAccents)
{
    EXPECT_EQ(Sanitize("¿Mañana a las 7? Sí, ánimo"), "¿Mañana a las 7? Sí, ánimo");
}

TEST(NotificationApps, SanitizeTurnsCommonEmojiIntoEmoticons)
{
    // U+1F602 (4 bytes), U+2764 + U+FE0F (heart with selector).
    EXPECT_EQ(Sanitize("Ok \xF0\x9F\x98\x82 nos vemos"), "Ok XD nos vemos");
    EXPECT_EQ(Sanitize("Te quiero \xE2\x9D\xA4\xEF\xB8\x8F"), "Te quiero <3");
    // Stuck to words on both sides: spaced out.
    EXPECT_EQ(Sanitize("Hola\xF0\x9F\x98\x80gracias"), "Hola :) gracias");
    // A run of the same one gives one emoticon; skin tones are dropped.
    EXPECT_EQ(Sanitize("\xF0\x9F\x98\x82\xF0\x9F\x98\x82\xF0\x9F\x98\x82"), "XD");
    EXPECT_EQ(Sanitize("Listo \xF0\x9F\x91\x8D\xF0\x9F\x8F\xBD"), "Listo (y)");
    // Two different ones stay two.
    EXPECT_EQ(Sanitize("\xF0\x9F\x98\x82\xE2\x9D\xA4\xEF\xB8\x8F"), "XD <3");
}

TEST(NotificationApps, SanitizeDropsEmojiItCannotName)
{
    // ZWJ family, a rocket.
    EXPECT_EQ(Sanitize("\xF0\x9F\x91\xA8\xE2\x80\x8D\xF0\x9F\x91\xA9 hola"), "hola");
    EXPECT_EQ(Sanitize("Vamos \xF0\x9F\x9A\x80"), "Vamos");
}

TEST(NotificationApps, SanitizeDropsInvisibleDirectionMarks)
{
    // iOS wraps WhatsApp sender names in U+2068 ... U+2069; U+200E too.
    EXPECT_EQ(Sanitize("\xE2\x81\xA8Hans Quiroz\xE2\x81\xA9"), "Hans Quiroz");
    EXPECT_EQ(Sanitize("\xE2\x80\x8EHola"), "Hola");
    // Characters the font lacks are dropped, not drawn as '?'.
    EXPECT_EQ(Sanitize("a\xE4\xBD\xA0" "b"), "ab");
    // Plain equivalents: no-break space, non-breaking hyphen, CRLF.
    EXPECT_EQ(Sanitize("1\xC2\xA0km e\xE2\x80\x91mail\r\nok"), "1 km e-mail\nok");
}

TEST(NotificationApps, MediaPlaceholderNamesTheAttachment)
{
    EXPECT_STREQ(NotifApps::MediaPlaceholder("\xF0\x9F\x93\xB7"), "Photo");
    EXPECT_STREQ(NotifApps::MediaPlaceholder("\xF0\x9F\x8E\xA4 0:12"), "Voice message");
    EXPECT_STREQ(NotifApps::MediaPlaceholder("\xF0\x9F\x8E\xA5"), "Video");
    EXPECT_STREQ(NotifApps::MediaPlaceholder(""), "Attachment");
    EXPECT_STREQ(NotifApps::MediaPlaceholder(nullptr), "Attachment");
}

namespace {
constexpr float kG = 9.81f;
// Face tilted by deg about X, as the accelerometer reads it (+Z out of face).
void tilt(float deg, float &y, float &z)
{
    const float r = deg * 3.14159265f / 180.0f;
    y = kG * std::sin(r);
    z = kG * std::cos(r);
}
}

TEST(NotificationApps, GlanceNeedsTheArmToTurnTheFaceUp)
{
    NotifApps::GlanceDetector d;
    d.reset();
    float y, z;
    uint32_t t = 0;
    // Arm down, face sideways: nothing.
    tilt(90, y, z);
    for (int i = 0; i < 10; ++i) {
        EXPECT_FALSE(d.feed(0, y, z, t += 50));
    }
    // Turned to look: fires once after the hold time.
    tilt(20, y, z);
    bool fired = false;
    int firedAt = -1;
    for (int i = 0; i < 20; ++i) {
        if (d.feed(0, y, z, t += 50)) {
            EXPECT_FALSE(fired);
            fired = true;
            firedAt = i;
        }
    }
    EXPECT_TRUE(fired);
    EXPECT_GE(firedAt, 5);      // 250 ms at 50 ms
    EXPECT_LE(firedAt, 6);
}

TEST(NotificationApps, GlanceIgnoresAWatchAlreadyFaceUp)
{
    NotifApps::GlanceDetector d;
    d.reset();
    float y, z;
    tilt(10, y, z);
    uint32_t t = 0;
    for (int i = 0; i < 40; ++i) {
        EXPECT_FALSE(d.feed(0, y, z, t += 50));
    }
    // ...but it is facing: the notification stays while it is read.
    EXPECT_TRUE(d.facing());
}

TEST(NotificationApps, FacingEndsWhenTheWristTurnsAway)
{
    NotifApps::GlanceDetector d;
    d.reset();
    float y, z;
    uint32_t t = 0;
    tilt(15, y, z);
    for (int i = 0; i < 10; ++i) {
        d.feed(0, y, z, t += 50);
    }
    EXPECT_TRUE(d.facing());
    tilt(50, y, z);     // between the thresholds: kept
    d.feed(0, y, z, t += 50);
    EXPECT_TRUE(d.facing());
    tilt(80, y, z);
    d.feed(0, y, z, t += 50);
    EXPECT_FALSE(d.facing());
}

TEST(NotificationApps, GlanceIgnoresSwingsAndAFaceDown)
{
    NotifApps::GlanceDetector d;
    d.reset();
    float y, z;
    uint32_t t = 0;
    tilt(90, y, z);
    d.feed(0, y, z, t += 50);
    // Face up but under strong acceleration (swing): no hold.
    tilt(10, y, z);
    for (int i = 0; i < 10; ++i) {
        EXPECT_FALSE(d.feed(0, 2 * y, 2 * z, t += 50));
    }
    // Face down: not a glance.
    tilt(170, y, z);
    for (int i = 0; i < 10; ++i) {
        EXPECT_FALSE(d.feed(0, y, z, t += 50));
    }
    // A short flick through face up does not hold long enough.
    tilt(10, y, z);
    EXPECT_FALSE(d.feed(0, y, z, t += 50));
    EXPECT_FALSE(d.feed(0, y, z, t += 50));
    tilt(90, y, z);
    EXPECT_FALSE(d.feed(0, y, z, t += 50));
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

// --- Alert styles (Settings > Notifications) ---

TEST(NotificationApps, VibStylesGoFromNothingToSequences)
{
    Interface::IVibro::Note notes[Interface::IVibro::skMaxNotes] {};
    EXPECT_EQ(NotifApps::VibNotes(NotifApps::VIB_OFF, notes), 0u);
    for (uint8_t s = NotifApps::VIB_SOFT; s < NotifApps::VIB_COUNT; ++s) {
        const uint8_t n = NotifApps::VibNotes(s, notes);
        EXPECT_GE(n, 1u) << NotifApps::VibName(s);
        EXPECT_LE(n, +Interface::IVibro::skMaxNotes);
        EXPECT_NE(notes[0].effect, 0u);     // starts with a buzz, not a pause
    }
    // Standard is what every alert played before.
    ASSERT_EQ(NotifApps::VibNotes(NotifApps::VIB_STANDARD, notes), 1u);
    EXPECT_EQ(notes[0].effect, Interface::IVibro::ALERT_1000MS_100);
    EXPECT_STREQ(NotifApps::VibName(NotifApps::VIB_HEARTBEAT), "Heartbeat");
    EXPECT_STREQ(NotifApps::VibName(99), "?");
}

TEST(NotificationApps, SoundStylesFollowTheLevel)
{
    Interface::IBuzzer::Note notes[Interface::IBuzzer::skMaxNotes] {};
    EXPECT_EQ(NotifApps::SndNotes(NotifApps::SND_OFF, 2, notes), 0u);
    ASSERT_EQ(NotifApps::SndNotes(NotifApps::SND_BEEP, 3, notes), 1u);
    EXPECT_EQ(notes[0].level, 3u);
    // Alert at level 3 is the old pattern: 3,1,3,1,3,1,3.
    ASSERT_EQ(NotifApps::SndNotes(NotifApps::SND_ALERT, 3, notes), 7u);
    EXPECT_EQ(notes[0].level, 3u);
    EXPECT_EQ(notes[1].level, 1u);
    // A level out of range falls back to 2.
    NotifApps::SndNotes(NotifApps::SND_BEEP, 9, notes);
    EXPECT_EQ(notes[0].level, 2u);
}

TEST(NotificationApps, KindsAndOldSwitchesStayInStep)
{
    using K = WatchSettingsLocal::NotifAlerts;
    EXPECT_EQ(NotifApps::KindOf(Cat::MESSAGE), K::MESSAGES);
    EXPECT_EQ(NotifApps::KindOf(Cat::INCOMING_CALL), K::CALLS);
    EXPECT_EQ(NotifApps::KindOf(Cat::MISSED_CALL), K::CALLS);
    EXPECT_EQ(NotifApps::KindOf(Cat::EMAIL), K::OTHER);

    WatchSettingsLocal s;
    s.notif.fromSwitches(true, false);
    EXPECT_EQ(s.notif.vib[K::CALLS], NotifApps::VIB_STANDARD);
    EXPECT_EQ(s.notif.snd[K::CALLS], NotifApps::SND_OFF);

    s.notif.vib[K::MESSAGES] = NotifApps::VIB_OFF;
    s.notif.vib[K::CALLS] = NotifApps::VIB_OFF;
    s.notif.vib[K::OTHER] = NotifApps::VIB_OFF;
    s.notif.snd[K::CALLS] = NotifApps::SND_BEEP;
    NotifApps::SyncSwitches(s);
    EXPECT_FALSE(s.vibro.msgCalls);
    EXPECT_TRUE(s.sound.msgCalls);
}
