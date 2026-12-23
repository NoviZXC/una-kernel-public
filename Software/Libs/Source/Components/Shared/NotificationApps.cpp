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

// 2-bit coverage of a size x size disc at pixel (x, y), sampled 4x4.
uint8_t discAlpha(uint32_t x, uint32_t y, uint32_t size)
{
    constexpr int32_t kSub = 4;
    const int32_t c = static_cast<int32_t>(size) * kSub / 2;
    const int32_t r2 = c * c;
    int32_t inside = 0;
    for (int32_t sy = 0; sy < kSub; ++sy) {
        for (int32_t sx = 0; sx < kSub; ++sx) {
            const int32_t dx = static_cast<int32_t>(x) * kSub + sx - c;
            const int32_t dy = static_cast<int32_t>(y) * kSub + sy - c;
            if (dx * dx + dy * dy < r2) {
                inside++;
            }
        }
    }
    // 0..16 samples -> 0..3
    return static_cast<uint8_t>((inside * 3 + 8) / 16);
}

// Glyph alpha (0..3) at pixel (x, y) of a g x g rendering of the 24x24 mask:
// the native mask when g == kGlyphWH, otherwise the 3x3-sample average over
// the source area the pixel covers.
uint8_t glyphAlphaScaled(NotifGlyph glyph, uint32_t x, uint32_t y, uint32_t g)
{
    if (g == kGlyphWH) {
        return glyphAlpha(glyph, x, y);
    }
    uint32_t sum = 0;
    for (uint32_t sy = 0; sy < 3; ++sy) {
        for (uint32_t sx = 0; sx < 3; ++sx) {
            const uint32_t gx = ((x * 3 + sx) * kGlyphWH + kGlyphWH / 2) / (g * 3);
            const uint32_t gy = ((y * 3 + sy) * kGlyphWH + kGlyphWH / 2) / (g * 3);
            sum += glyphAlpha(glyph, gx < kGlyphWH ? gx : kGlyphWH - 1,
                    gy < kGlyphWH ? gy : kGlyphWH - 1);
        }
    }
    return static_cast<uint8_t>((sum + 4) / 9);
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

void ComposeIcon(const Identity &id, uint8_t *out, uint32_t size)
{
    if (out == nullptr || size < 8 || size > 64) {
        return;
    }
    const Color2 fg = isLight(id.accent) ? Color2 {0, 0, 0} : Color2 {3, 3, 3};
    const uint32_t g = (size * 2 + 1) / 3;     // glyph: 2/3 of the disc
    const uint32_t off = (size - g) / 2;

    for (uint32_t y = 0; y < size; ++y) {
        for (uint32_t x = 0; x < size; ++x) {
            const uint8_t disc = discAlpha(x, y, size);
            Color2 c = id.accent;
            if (x >= off && x < off + g && y >= off && y < off + g) {
                const uint8_t a = glyphAlphaScaled(id.glyph, x - off, y - off, g);
                c = {mix(c.r, fg.r, a), mix(c.g, fg.g, a), mix(c.b, fg.b, a)};
            }
            out[y * size + x] = native(c, disc);
        }
    }
}

size_t SelectBurst(const uint32_t *rxMs, size_t count, uint32_t gapMs,
        size_t maxItems, uint8_t *outIdx)
{
    if (rxMs == nullptr || outIdx == nullptr || count == 0 || maxItems == 0) {
        return 0;
    }
    if (maxItems > kBurstMax) {
        maxItems = kBurstMax;
    }
    count = count > 255 ? 255 : count;

    // Selection walk from the newest down: at most kBurstMax steps over a
    // short list, so no sort and no allocation.
    uint8_t picked[kBurstMax];
    size_t n = 0;
    uint32_t prev = 0;
    bool havePrev = false;
    while (n < maxItems) {
        int best = -1;
        for (size_t i = 0; i < count; ++i) {
            bool used = false;
            for (size_t k = 0; k < n; ++k) {
                used = used || picked[k] == i;
            }
            if (used || (havePrev && rxMs[i] > prev)) {
                continue;
            }
            if (best < 0 || rxMs[i] > rxMs[best]) {
                best = static_cast<int>(i);
            }
        }
        if (best < 0 || (havePrev && prev - rxMs[best] > gapMs)) {
            break;
        }
        picked[n++] = static_cast<uint8_t>(best);
        prev = rxMs[best];
        havePrev = true;
    }

    for (size_t k = 0; k < n; ++k) {
        outIdx[k] = picked[n - 1 - k];   // oldest first
    }
    return n;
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
