/**
 ******************************************************************************
 * @file    NotificationApps.cpp
 * @brief   Source-app identification for phone notifications.
 ******************************************************************************
 */

#include "NotificationApps.hpp"

#include <cstring>

namespace NotifApps {

namespace {

using G = NotifGlyph;

// iOS bundle IDs and Android package names of common apps. Two rows per app
// when the platforms differ. Names are shown as plain text (nominative use);
// no logo is involved. Keep ids lowercase-insensitive unique.
constexpr AppInfo kApps[] = {
    // Messaging
    {"net.whatsapp.WhatsApp",             "WhatsApp",   G::Chat,     {0, 3, 1}},
    {"com.whatsapp",                      "WhatsApp",   G::Chat,     {0, 3, 1}},
    {"net.whatsapp.WhatsAppSMB",          "WA Business", G::Chat,    {0, 2, 1}},
    {"com.whatsapp.w4b",                  "WA Business", G::Chat,    {0, 2, 1}},
    {"ph.telegra.Telegraph",              "Telegram",   G::Chat,     {0, 2, 3}},
    {"org.telegram.messenger",            "Telegram",   G::Chat,     {0, 2, 3}},
    {"org.whispersystems.signal",         "Signal",     G::Chat,     {1, 1, 3}},
    {"org.thoughtcrime.securesms",        "Signal",     G::Chat,     {1, 1, 3}},
    {"com.facebook.Messenger",            "Messenger",  G::Chat,     {2, 1, 3}},
    {"com.facebook.orca",                 "Messenger",  G::Chat,     {2, 1, 3}},
    {"com.apple.MobileSMS",               "Messages",   G::Chat,     {0, 3, 0}},
    {"com.google.android.apps.messaging", "Messages",   G::Chat,     {1, 2, 3}},
    {"com.samsung.android.messaging",     "Messages",   G::Chat,     {1, 2, 3}},
    {"com.hammerandchisel.discord",       "Discord",    G::Chat,     {1, 1, 3}},
    {"com.discord",                       "Discord",    G::Chat,     {1, 1, 3}},

    // Photo / social
    {"com.burbn.instagram",               "Instagram",  G::Camera,   {3, 0, 2}},
    {"com.instagram.android",             "Instagram",  G::Camera,   {3, 0, 2}},
    {"com.toyopagroup.picaboo",           "Snapchat",   G::Camera,   {3, 3, 0}},
    {"com.snapchat.android",              "Snapchat",   G::Camera,   {3, 3, 0}},
    {"com.facebook.Facebook",             "Facebook",   G::Social,   {0, 1, 3}},
    {"com.facebook.katana",               "Facebook",   G::Social,   {0, 1, 3}},
    {"com.atebits.Tweetie2",              "X",          G::Social,   {1, 1, 1}},
    {"com.twitter.android",               "X",          G::Social,   {1, 1, 1}},

    // Work
    {"com.linkedin.LinkedIn",             "LinkedIn",   G::Work,     {0, 1, 2}},
    {"com.linkedin.android",              "LinkedIn",   G::Work,     {0, 1, 2}},
    {"com.microsoft.skype.teams",         "Teams",      G::Work,     {1, 1, 2}},
    {"com.microsoft.teams",               "Teams",      G::Work,     {1, 1, 2}},
    {"com.tinyspeck.chatlyio",            "Slack",      G::Work,     {2, 0, 2}},
    {"com.Slack",                         "Slack",      G::Work,     {2, 0, 2}},

    // Mail
    {"com.google.Gmail",                  "Gmail",      G::Mail,     {3, 0, 0}},
    {"com.google.android.gm",             "Gmail",      G::Mail,     {3, 0, 0}},
    {"com.microsoft.Office.Outlook",      "Outlook",    G::Mail,     {0, 1, 3}},
    {"com.microsoft.office.outlook",      "Outlook",    G::Mail,     {0, 1, 3}},
    {"com.apple.mobilemail",              "Mail",       G::Mail,     {0, 2, 3}},

    // Video
    {"com.google.ios.youtube",            "YouTube",    G::Video,    {3, 0, 0}},
    {"com.google.android.youtube",        "YouTube",    G::Video,    {3, 0, 0}},
    {"com.zhiliaoapp.musically",          "TikTok",     G::Video,    {0, 2, 2}},
    {"com.ss.android.ugc.trill",          "TikTok",     G::Video,    {0, 2, 2}},

    // Calendar
    {"com.apple.mobilecal",               "Calendar",   G::Calendar, {3, 1, 1}},
    {"com.google.calendar",               "Calendar",   G::Calendar, {0, 1, 3}},
    {"com.google.android.calendar",       "Calendar",   G::Calendar, {0, 1, 3}},

    // Phone
    {"com.apple.mobilephone",             "Phone",      G::Phone,    {0, 3, 0}},
    {"com.apple.facetime",                "FaceTime",   G::Phone,    {0, 3, 0}},
    {"com.google.android.dialer",         "Phone",      G::Phone,    {0, 3, 0}},
    {"com.samsung.android.dialer",        "Phone",      G::Phone,    {0, 3, 0}},

    // Other
    {"com.ubercab.UberClient",            "Uber",       G::Ride,     {3, 3, 3}},
    {"com.ubercab",                       "Uber",       G::Ride,     {3, 3, 3}},
    {"com.spotify.client",                "Spotify",    G::Music,    {0, 3, 1}},
    {"com.spotify.music",                 "Spotify",    G::Music,    {0, 3, 1}},
};

constexpr Color2 kFallbackAccent {1, 1, 1};

char lower(char c)
{
    return (c >= 'A' && c <= 'Z') ? static_cast<char>(c - 'A' + 'a') : c;
}

// Case-insensitive: bundle IDs are not case-sensitive on iOS.
bool equalsNoCase(std::string_view a, std::string_view b)
{
    if (a.size() != b.size()) {
        return false;
    }
    for (size_t i = 0; i < a.size(); ++i) {
        if (lower(a[i]) != lower(b[i])) {
            return false;
        }
    }
    return true;
}

uint8_t native(Color2 c, uint8_t alpha2)
{
    return static_cast<uint8_t>((alpha2 << 6) | ((c.b & 3) << 4) |
            ((c.g & 3) << 2) | (c.r & 3));
}

bool isLight(Color2 c)
{
    // Perceived luminance on the 0..3 scale, weights ~0.3/0.6/0.1.
    return (c.r * 3 + c.g * 6 + c.b) >= 22;
}

uint8_t glyphAlpha(NotifGlyph g, uint32_t x, uint32_t y)
{
    const uint32_t i = y * kGlyphWH + x;
    const uint8_t byte = kGlyphMasks[static_cast<uint8_t>(g)][i / 4];
    return static_cast<uint8_t>((byte >> (6 - 2 * (i % 4))) & 3);
}

// 2-bit coverage of the disc at pixel (x, y), sampled 4x4.
uint8_t discAlpha(uint32_t x, uint32_t y)
{
    constexpr int32_t kSub = 4;
    constexpr int32_t kR2 = (kIconWH * kSub / 2) * (kIconWH * kSub / 2);
    constexpr int32_t kC = kIconWH * kSub / 2;
    int32_t inside = 0;
    for (int32_t sy = 0; sy < kSub; ++sy) {
        for (int32_t sx = 0; sx < kSub; ++sx) {
            const int32_t dx = static_cast<int32_t>(x) * kSub + sx - kC;
            const int32_t dy = static_cast<int32_t>(y) * kSub + sy - kC;
            if (dx * dx + dy * dy < kR2) {
                inside++;
            }
        }
    }
    // 0..16 samples -> 0..3
    return static_cast<uint8_t>((inside * 3 + 8) / 16);
}

uint8_t mix(uint8_t a, uint8_t b, uint8_t t /*0..3*/)
{
    return static_cast<uint8_t>((a * (3 - t) + b * t + 1) / 3);
}

} // namespace

const AppInfo *Find(std::string_view appId)
{
    if (appId.empty()) {
        return nullptr;
    }
    for (const AppInfo &app : kApps) {
        std::string_view id(app.id);
        if (equalsNoCase(id, appId)) {
            return &app;
        }
        // The phone cuts the identifier at kMaxAppIdLen bytes.
        if (appId.size() == kMaxAppIdLen && id.size() > kMaxAppIdLen &&
                equalsNoCase(id.substr(0, kMaxAppIdLen), appId)) {
            return &app;
        }
    }
    return nullptr;
}

Identity Resolve(std::string_view appId, PhoneNotification::Category category)
{
    if (const AppInfo *app = Find(appId)) {
        return {app->name, app->glyph, app->accent};
    }

    switch (category) {
        case PhoneNotification::Category::EMAIL:
            return {nullptr, NotifGlyph::Mail, kFallbackAccent};
        case PhoneNotification::Category::INCOMING_CALL:
        case PhoneNotification::Category::MISSED_CALL:
        case PhoneNotification::Category::ACTIVE_CALL:
            return {nullptr, NotifGlyph::Phone, kFallbackAccent};
        case PhoneNotification::Category::MESSAGE:
        case PhoneNotification::Category::UNSPECIFIED:
        default:
            return {nullptr, NotifGlyph::Generic, kFallbackAccent};
    }
}

void ComposeIcon(const Identity &id, uint8_t *out)
{
    const Color2 fg = isLight(id.accent) ? Color2 {0, 0, 0} : Color2 {3, 3, 3};
    constexpr uint32_t kOff = (kIconWH - kGlyphWH) / 2;

    for (uint32_t y = 0; y < kIconWH; ++y) {
        for (uint32_t x = 0; x < kIconWH; ++x) {
            const uint8_t disc = discAlpha(x, y);
            Color2 c = id.accent;
            if (x >= kOff && x < kOff + kGlyphWH && y >= kOff && y < kOff + kGlyphWH) {
                const uint8_t g = glyphAlpha(id.glyph, x - kOff, y - kOff);
                c = {mix(c.r, fg.r, g), mix(c.g, fg.g, g), mix(c.b, fg.b, g)};
            }
            out[y * kIconWH + x] = native(c, disc);
        }
    }
}

size_t SanitizeUtf8(const char *in, char *out, size_t outLen)
{
    if (out == nullptr || outLen == 0) {
        return 0;
    }
    size_t o = 0;
    bool lastSpace = true;  // also trims leading spaces
    const auto *p = reinterpret_cast<const uint8_t *>(in ? in : "");

    while (*p != 0) {
        uint32_t cp = 0;
        size_t n = 0;
        if (*p < 0x80) {
            cp = *p;
            n = 1;
        } else if ((*p & 0xE0) == 0xC0) {
            cp = *p & 0x1F;
            n = 2;
        } else if ((*p & 0xF0) == 0xE0) {
            cp = *p & 0x0F;
            n = 3;
        } else if ((*p & 0xF8) == 0xF0) {
            cp = *p & 0x07;
            n = 4;
        } else {
            p++;            // stray continuation / invalid lead byte
            continue;
        }

        bool valid = true;
        for (size_t k = 1; k < n; ++k) {
            if ((p[k] & 0xC0) != 0x80) {
                valid = false;
                n = k;      // resync on the offending byte
                break;
            }
            cp = (cp << 6) | (p[k] & 0x3F);
        }

        const bool drop = !valid || cp > 0xFFFF || cp == 0xFE0F ||
                cp == 0x200D || (cp >= 0x2600 && cp <= 0x27BF);

        if (!drop) {
            const bool space = (cp == ' ');
            if (!(space && lastSpace)) {
                if (o + n >= outLen) {
                    break;  // keep whole characters only
                }
                std::memcpy(&out[o], p, n);
                o += n;
            }
            lastSpace = space;
        }
        p += n;
    }

    while (o > 0 && out[o - 1] == ' ') {
        o--;
    }
    out[o] = 0;
    return o;
}

} // namespace NotifApps
