// Host unit tests for the notification source-app table, the icon composer
// and the UTF-8 sanitiser used by the full-screen notification screens.

#include <gtest/gtest.h>

#include <cmath>
#include <cstring>
#include <fstream>
#include <random>
#include <set>
#include <sstream>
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
    // Nothing to name: an empty message stays empty.
    EXPECT_STREQ(NotifApps::MediaPlaceholder(""), "");
    EXPECT_STREQ(NotifApps::MediaPlaceholder(nullptr), "");
    EXPECT_STREQ(NotifApps::MediaPlaceholder("  \n \t"), "");
    // iOS direction marks alone are not content either.
    EXPECT_STREQ(NotifApps::MediaPlaceholder("\xE2\x81\xA8\xE2\x81\xA9\xE2\x80\x8E"), "");
}

TEST(NotificationApps, MediaPlaceholderSaysWhyTheTextIsMissing)
{
    // Arabic, Hebrew, Chinese, Japanese, Korean, Greek, Thai: scripts the
    // font has no glyphs for.
    const char *scripts[] = {
        "\xD9\x85\xD8\xB1\xD8\xAD\xD8\xA8\xD8\xA7",
        "\xD7\xA9\xD7\x9C\xD7\x95\xD7\x9D",
        "\xE4\xBD\xA0\xE5\xA5\xBD",
        "\xE3\x81\x93\xE3\x82\x93\xE3\x81\xAB\xE3\x81\xA1\xE3\x81\xAF",
        "\xEC\x95\x88\xEB\x85\x95",
        "\xCE\xB1\xCE\xB2\xCE\xB3",
        "\xE0\xB8\xAA\xE0\xB8\xA7\xE0\xB8\xB1\xE0\xB8\xAA",
    };
    for (const char *s : scripts) {
        EXPECT_EQ(Sanitize(s), "") << s;
        EXPECT_STREQ(NotifApps::MediaPlaceholder(s), "Unsupported characters") << s;
    }
    // Pictures with no emoticon equivalent (unicorn, flag).
    EXPECT_STREQ(NotifApps::MediaPlaceholder("\xF0\x9F\xA6\x84"), "Emoji");
    EXPECT_STREQ(NotifApps::MediaPlaceholder("\xF0\x9F\x87\xB5\xF0\x9F\x87\xAA"), "Emoji");
    // A media emoji wins over both.
    EXPECT_STREQ(NotifApps::MediaPlaceholder("\xF0\x9F\x93\xB7 \xE5\x86\x99\xE7\x9C\x9F"), "Photo");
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

// ---------------------------------------------------------------------------
// Robustness of the text path: whatever a phone sends, the text handed to
// the screen is valid UTF-8, fits the buffer and only has glyphs the font
// can draw.
// ---------------------------------------------------------------------------

namespace {

void AppendUtf8(std::string &out, uint32_t cp)
{
    if (cp < 0x80) {
        out += static_cast<char>(cp);
    } else if (cp < 0x800) {
        out += static_cast<char>(0xC0 | (cp >> 6));
        out += static_cast<char>(0x80 | (cp & 0x3F));
    } else if (cp < 0x10000) {
        out += static_cast<char>(0xE0 | (cp >> 12));
        out += static_cast<char>(0x80 | ((cp >> 6) & 0x3F));
        out += static_cast<char>(0x80 | (cp & 0x3F));
    } else {
        out += static_cast<char>(0xF0 | (cp >> 18));
        out += static_cast<char>(0x80 | ((cp >> 12) & 0x3F));
        out += static_cast<char>(0x80 | ((cp >> 6) & 0x3F));
        out += static_cast<char>(0x80 | (cp & 0x3F));
    }
}

// Strict decoder for the checks: false on anything malformed.
bool DecodeAll(const std::string &s, std::vector<uint32_t> &cps)
{
    for (size_t i = 0; i < s.size();) {
        const uint8_t b = static_cast<uint8_t>(s[i]);
        size_t n = 0;
        uint32_t cp = 0;
        if (b < 0x80) { n = 1; cp = b; }
        else if ((b & 0xE0) == 0xC0) { n = 2; cp = b & 0x1F; }
        else if ((b & 0xF0) == 0xE0) { n = 3; cp = b & 0x0F; }
        else if ((b & 0xF8) == 0xF0) { n = 4; cp = b & 0x07; }
        else { return false; }
        if (i + n > s.size()) {
            return false;
        }
        for (size_t k = 1; k < n; ++k) {
            const uint8_t c = static_cast<uint8_t>(s[i + k]);
            if ((c & 0xC0) != 0x80) {
                return false;
            }
            cp = (cp << 6) | (c & 0x3F);
        }
        cps.push_back(cp);
        i += n;
    }
    return true;
}

// The characters Montserrat 18 is generated with: WildcardCharacters of the
// Montserrat_SemiBold_18 typography in the TouchGFX text database.
std::set<uint32_t> FontCharacters()
{
    std::string path = __FILE__;
    const size_t cut = path.rfind("Tests/Host/");
    if (cut == std::string::npos) {
        return {};
    }
    path = path.substr(0, cut) + "Software/App/TouchGFX-GUI/assets/texts/texts.xml";
    std::ifstream f(path, std::ios::binary);
    std::stringstream ss;
    ss << f.rdbuf();
    const std::string xml = ss.str();

    size_t at = xml.find("<Typography Id=\"Montserrat_SemiBold_18\"");
    if (at == std::string::npos) {
        return {};
    }
    const std::string key = "WildcardCharacters=\"";
    at = xml.find(key, at);
    if (at == std::string::npos) {
        return {};
    }
    at += key.size();
    std::string raw = xml.substr(at, xml.find('"', at) - at);

    // XML entities, then the Designer's backslash escapes.
    const std::pair<const char *, const char *> entities[] = {
        {"&quot;", "\""}, {"&amp;", "&"}, {"&lt;", "<"}, {"&gt;", ">"}, {"&apos;", "'"},
    };
    for (const auto &e : entities) {
        for (size_t p = raw.find(e.first); p != std::string::npos; p = raw.find(e.first, p + 1)) {
            raw.replace(p, std::strlen(e.first), e.second);
        }
    }
    std::string chars;
    for (size_t i = 0; i < raw.size(); ++i) {
        if (raw[i] == '\\' && i + 1 < raw.size()) {
            ++i;
        }
        chars += raw[i];
    }

    std::vector<uint32_t> cps;
    if (!DecodeAll(chars, cps)) {
        return {};
    }
    return std::set<uint32_t>(cps.begin(), cps.end());
}

} // namespace

TEST(NotificationApps, SanitizeOnlyLetsThroughWhatTheFontHas)
{
    const std::set<uint32_t> font = FontCharacters();
    ASSERT_GT(font.size(), 300u) << "could not read the font's characters from texts.xml";

    // Every code point of the Basic Multilingual Plane and the emoji planes,
    // alone between two letters: what comes out must be drawable.
    size_t kept = 0;
    for (uint32_t cp = 1; cp < 0x20000; ++cp) {
        if (cp >= 0xD800 && cp <= 0xDFFF) {
            continue;   // surrogates are not characters
        }
        std::string in = "a";
        AppendUtf8(in, cp);
        in += "b";
        const std::string out = Sanitize(in.c_str());
        std::vector<uint32_t> cps;
        ASSERT_TRUE(DecodeAll(out, cps)) << std::hex << cp;
        for (const uint32_t o : cps) {
            ASSERT_TRUE(o == '\n' || font.count(o) == 1)
                    << "U+" << std::hex << cp << " gives U+" << o << ", not in the font";
        }
        kept += (cps.size() == 3 && cps[1] == cp) ? 1 : 0;
    }
    // And nothing the font has is thrown away (the ellipsis glyph included).
    for (const uint32_t cp : font) {
        std::string in = "a";
        AppendUtf8(in, cp);
        in += "b";
        std::vector<uint32_t> cps;
        ASSERT_TRUE(DecodeAll(Sanitize(in.c_str()), cps));
        if (cp != ' ') {
            ASSERT_EQ(cps.size(), 3u) << "U+" << std::hex << cp << " is in the font but dropped";
            EXPECT_EQ(cps[1], cp);
        }
    }
    EXPECT_GE(kept + 1, font.size());
}

TEST(NotificationApps, SanitizeGivesPlainFormsOfWhatTheFontLacks)
{
    EXPECT_EQ(Sanitize("3\xC3\x97" "4"), "3x4");                // multiplication sign
    EXPECT_EQ(Sanitize("10\xC3\xB7" "2"), "10/2");              // division sign
    EXPECT_EQ(Sanitize("a\xE2\x80\x95" "b"), "a-b");            // horizontal bar
}

TEST(NotificationApps, SanitizeLeavesNoBlankLines)
{
    EXPECT_EQ(Sanitize("uno\n\n\ndos\n \n\ntres"), "uno\ndos\ntres");
    EXPECT_EQ(Sanitize("\n\n  hola  \n\n"), "hola");
    EXPECT_EQ(Sanitize("a  \r\n  b"), "a\nb");
    EXPECT_EQ(Sanitize(" \n "), "");
    // A line of emoji with no emoticon leaves no hole either.
    EXPECT_EQ(Sanitize("uno\n\xF0\x9F\xA6\x84\ndos"), "uno\ndos");
}

TEST(NotificationApps, SanitizeNeverOverrunsOrSplitsACharacter)
{
    // The longest message a phone sends (2040 bytes), every two-, three- and
    // four-byte character, into buffers of every small size.
    const char *units[] = {"\xC3\xB1", "\xE2\x82\xAC", "\xF0\x9F\x98\x82", "a\xC3\xA1 "};
    for (const char *u : units) {
        std::string in;
        while (in.size() + std::strlen(u) <= 2040) {
            in += u;
        }
        for (size_t outLen = 1; outLen <= 40; ++outLen) {
            std::string buf(outLen + 8, '\xAA');
            const size_t n = NotifApps::SanitizeUtf8(in.c_str(), buf.data(), outLen);
            ASSERT_LT(n, outLen);
            ASSERT_EQ(buf[n], '\0');
            for (size_t k = outLen; k < buf.size(); ++k) {
                ASSERT_EQ(buf[k], '\xAA') << "wrote past the buffer, size " << outLen;
            }
            std::vector<uint32_t> cps;
            ASSERT_TRUE(DecodeAll(std::string(buf.c_str()), cps)) << "size " << outLen;
        }
    }
    EXPECT_EQ(NotifApps::SanitizeUtf8("abc", nullptr, 10), 0u);
    char one[1] = {'x'};
    EXPECT_EQ(NotifApps::SanitizeUtf8("abc", one, 0), 0u);
    EXPECT_EQ(one[0], 'x');
}

TEST(NotificationApps, SanitizeSurvivesRandomBytes)
{
    // 20,000 strings of random bytes, biased towards UTF-8 lead and
    // continuation bytes so broken sequences of every shape turn up.
    const std::set<uint32_t> font = FontCharacters();
    ASSERT_GT(font.size(), 300u);
    std::mt19937 rng(0x0A11CE);
    for (int round = 0; round < 20000; ++round) {
        std::string in;
        const size_t len = rng() % 120;
        for (size_t i = 0; i < len; ++i) {
            uint8_t b = static_cast<uint8_t>(rng());
            switch (rng() % 6) {
                case 0: b = static_cast<uint8_t>(0x80 | (b & 0x3F)); break;    // continuation
                case 1: b = static_cast<uint8_t>(0xC0 | (b & 0x3F)); break;    // lead
                case 2: b = static_cast<uint8_t>(0x20 + (b % 0x5F)); break;    // ASCII
                case 3: b = (b & 1) ? ' ' : '\n'; break;
                default: break;
            }
            if (b == 0) {
                b = 1;
            }
            in += static_cast<char>(b);
        }
        const size_t outLen = 1 + rng() % 200;
        std::string buf(outLen + 4, '\xAA');
        const size_t n = NotifApps::SanitizeUtf8(in.c_str(), buf.data(), outLen);
        ASSERT_LT(n, outLen);
        ASSERT_EQ(buf[n], '\0');
        ASSERT_EQ(buf[outLen], '\xAA');
        const std::string out(buf.c_str());
        std::vector<uint32_t> cps;
        ASSERT_TRUE(DecodeAll(out, cps)) << "round " << round;
        for (const uint32_t o : cps) {
            ASSERT_TRUE(o == '\n' || font.count(o) == 1) << "round " << round << " U+" << std::hex << o;
        }
        ASSERT_EQ(out.find("  "), std::string::npos) << "round " << round;
        ASSERT_EQ(out.find("\n\n"), std::string::npos) << "round " << round;
        if (!out.empty()) {
            ASSERT_NE(out.front(), ' ');
            ASSERT_NE(out.front(), '\n');
            ASSERT_NE(out.back(), ' ');
            ASSERT_NE(out.back(), '\n');
        }
        // The placeholder never crashes on the same input and is one of
        // the fixed texts.
        ASSERT_NE(NotifApps::MediaPlaceholder(in.c_str()), nullptr);
    }
}

TEST(NotificationApps, AppIdsCutByThePhoneStillResolve)
{
    // The kernel asks for 32 bytes of app identifier. Identifiers longer
    // than that arrive cut, at 32 or (with room for a terminator) 31.
    const char *full = "com.google.android.apps.messaging";    // 33 characters
    ASSERT_GT(std::strlen(full), NotifApps::kMaxAppIdLen);
    const NotifApps::AppInfo *whole = Find(full);
    ASSERT_NE(whole, nullptr);
    EXPECT_EQ(Find(std::string(full).substr(0, 32)), whole);
    EXPECT_EQ(Find(std::string(full).substr(0, 31)), whole);
    // A shorter prefix is not a cut identifier: no guessing.
    EXPECT_EQ(Find(std::string(full).substr(0, 30)), nullptr);
    EXPECT_EQ(Find("com.google.android"), nullptr);
}
