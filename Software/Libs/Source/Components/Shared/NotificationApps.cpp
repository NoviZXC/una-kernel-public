/**
 ******************************************************************************
 * @file    NotificationApps.cpp
 * @brief   Source-app identification for phone notifications.
 ******************************************************************************
 */

#if !defined(SIMULATOR)
#include "NotificationApps.hpp"
#else // defined(SIMULATOR)
#include "../../../Header/Components/Shared/NotificationApps.hpp"
#endif // defined(SIMULATOR)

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
    // Perceived luminance on the 0..3 scale, weights ~0.3/0.6/0.1. The
    // reflective panel shows saturated green or amber about as light as
    // white, so a white glyph vanishes on them (seen on the watch with
    // WhatsApp's green): from mid luminance up the glyph is black.
    return (c.r * 3 + c.g * 6 + c.b) >= 15;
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
        // The phone cuts the identifier at kMaxAppIdLen bytes (or one
        // less, where it keeps room for a terminator).
        if (appId.size() + 1 >= kMaxAppIdLen && id.size() > appId.size() &&
                equalsNoCase(id.substr(0, appId.size()), appId)) {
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

namespace {

struct EmojiMap { uint32_t cp; const char *text; };

// Emoji people send most, as the emoticons they stood for. Kept short and
// ASCII: the body font is 18 px and every font has these glyphs.
constexpr EmojiMap kEmoji[] = {
    {0x263A, ":)"},  {0x2639, ":("},   {0x2705, "(v)"}, {0x2714, "(v)"},
    {0x274C, "(x)"}, {0x2764, "<3"},
    {0x1F389, "(party)"}, {0x1F44C, "(ok)"}, {0x1F44D, "(y)"},
    {0x1F44E, "(n)"},  {0x1F44F, "(clap)"}, {0x1F494, "</3"},
    {0x1F495, "<3"}, {0x1F496, "<3"}, {0x1F497, "<3"}, {0x1F498, "<3"},
    {0x1F499, "<3"}, {0x1F49A, "<3"}, {0x1F49B, "<3"}, {0x1F49C, "<3"},
    {0x1F49E, "<3"}, {0x1F4AA, "(strong)"}, {0x1F525, "(fire)"},
    {0x1F5A4, "<3"},
    {0x1F600, ":)"}, {0x1F601, ":D"}, {0x1F602, "XD"}, {0x1F603, ":)"},
    {0x1F604, ":)"}, {0x1F605, ":)"}, {0x1F606, "XD"}, {0x1F607, "O:)"},
    {0x1F609, ";)"}, {0x1F60A, ":)"}, {0x1F60B, ":P"}, {0x1F60D, "<3"},
    {0x1F60E, "B)"}, {0x1F610, ":|"}, {0x1F611, ":|"}, {0x1F612, ":/"},
    {0x1F614, ":("}, {0x1F615, ":/"}, {0x1F617, ":*"}, {0x1F618, ":*"},
    {0x1F61A, ":*"}, {0x1F61B, ":P"}, {0x1F61C, ";P"}, {0x1F61D, "XP"},
    {0x1F61E, ":("}, {0x1F61F, ":("}, {0x1F620, ">:("}, {0x1F621, ">:("},
    {0x1F622, ":'("}, {0x1F623, ":("}, {0x1F625, ":'("}, {0x1F629, ":("},
    {0x1F62D, ":'("}, {0x1F62E, ":O"}, {0x1F62F, ":O"}, {0x1F631, ":O"},
    {0x1F632, ":O"}, {0x1F633, ":$"}, {0x1F634, "zzz"}, {0x1F641, ":("},
    {0x1F642, ":)"}, {0x1F643, "(:"}, {0x1F644, "(eyeroll)"},
    {0x1F64C, "\\o/"}, {0x1F64F, "(thanks)"},
    {0x1F90D, "<3"}, {0x1F914, "(hmm)"}, {0x1F917, "(hug)"},
    {0x1F923, "XD"}, {0x1F929, "*_*"}, {0x1F970, "<3"}, {0x1F972, ":')"},
    {0x1F9E1, "<3"},
};

struct MediaMap { uint32_t cp; const char *text; };

constexpr MediaMap kMedia[] = {
    {0x1F4F7, "Photo"}, {0x1F4F8, "Photo"}, {0x1F5BC, "Photo"},
    {0x1F3A5, "Video"}, {0x1F4F9, "Video"}, {0x1F3AC, "Video"},
    {0x1F3A4, "Voice message"}, {0x1F399, "Voice message"},
    {0x1F3B5, "Audio"}, {0x1F3B6, "Audio"},
    {0x1F4C4, "Document"}, {0x1F4CE, "Document"}, {0x1F4C1, "Document"},
    {0x1F4CD, "Location"}, {0x1F5FA, "Location"},
    {0x1F464, "Contact"}, {0x1F4C7, "Contact"},
    {0x1F4CA, "Poll"},
};

// Decodes one UTF-8 sequence at p. Sets n to the bytes consumed (at least
// 1) and returns false for a malformed one.
bool decodeUtf8(const uint8_t *p, uint32_t &cp, size_t &n)
{
    if (*p < 0x80) {
        cp = *p;
        n = 1;
        return true;
    }
    if ((*p & 0xE0) == 0xC0) {
        cp = *p & 0x1F;
        n = 2;
    } else if ((*p & 0xF0) == 0xE0) {
        cp = *p & 0x0F;
        n = 3;
    } else if ((*p & 0xF8) == 0xF0) {
        cp = *p & 0x07;
        n = 4;
    } else {
        n = 1;          // stray continuation / invalid lead byte
        return false;
    }
    for (size_t k = 1; k < n; ++k) {
        if ((p[k] & 0xC0) != 0x80) {
            n = k;      // resync on the offending byte
            return false;
        }
        cp = (cp << 6) | (p[k] & 0x3F);
    }
    return true;
}

// What Montserrat 18 (the notification font) has glyphs for; see the
// WildcardCharacters of Montserrat_SemiBold_18 in assets/texts/texts.xml.
// Anything else would draw as '?': iOS puts invisible direction marks
// (U+2068/U+2069, U+200E) around WhatsApp sender names, for one.
bool isDrawable(uint32_t cp)
{
    if (cp == '\n' || (cp >= 0x20 && cp <= 0x7E)) {
        return true;
    }
    if (cp >= 0xA1 && cp <= 0x17F) {
        // Latin-1 and Latin Extended-A, less the few the font leaves out.
        switch (cp) {
            case 0xAD: case 0xD7: case 0xF7: case 0x132: case 0x133:
            case 0x138: case 0x13F: case 0x140: case 0x149: case 0x14E:
            case 0x14F: case 0x16C: case 0x16D: case 0x17F:
                return false;
            default:
                return true;
        }
    }
    if (cp >= 0x400 && cp <= 0x45F) {
        // Cyrillic: Russian, Ukrainian and the Serbian letters in the font.
        switch (cp) {
            case 0x400: case 0x402: case 0x403: case 0x405: case 0x408:
            case 0x40D: case 0x40E: case 0x450: case 0x452: case 0x453:
            case 0x455: case 0x458: case 0x45D: case 0x45E:
                return false;
            default:
                return true;
        }
    }
    switch (cp) {
        case 0x490: case 0x491:
        case 0x2013: case 0x2014: case 0x2018: case 0x2019: case 0x201A:
        case 0x201C: case 0x201D: case 0x201E: case 0x2022: case 0x2026:
        case 0x2030: case 0x2032: case 0x2033: case 0x2039: case 0x203A:
        case 0x20AC: case 0x20A4: case 0x20B4: case 0x20BD: case 0x2116:
        case 0x2122:
            return true;
        default:
            return false;
    }
}

bool isUndrawable(uint32_t cp)
{
    return !isDrawable(cp);
}

// Characters the font lacks that have a plain equivalent.
uint32_t plainEquivalent(uint32_t cp)
{
    switch (cp) {
        case 0x00A0: case 0x2002: case 0x2003: case 0x2009: case 0x202F:
            return ' ';     // non-breaking and thin spaces
        case 0x2010: case 0x2011: case 0x2012: case 0x2212: case 0x2015:
            return '-';
        case 0x02BC:
            return '\'';
        case 0x00D7:
            return 'x';     // multiplication sign: "3 x 2", "1920x1080"
        case 0x00F7: case 0x2044: case 0x2215:
            return '/';
        case 0x016C: return 'U';
        case 0x016D: return 'u';
        case 0x014E: return 'O';
        case 0x014F: return 'o';
        case 0x013F: return 'L';
        case 0x0140: return 'l';
        case 0x0149: return 'n';
        case 0x0138: return 'k';
        case 0x017F: return 's';
        case 0x0009:
            return ' ';
        case 0x2028: case 0x2029:
            return '\n';
        case 0x000D:
            return 0;       // CR of CRLF: the LF follows
        default:
            return cp;
    }
}

} // namespace

const char *EmojiText(uint32_t cp)
{
    for (const auto &e : kEmoji) {
        if (e.cp == cp) {
            return e.text;
        }
    }
    return nullptr;
}

const char *MediaPlaceholder(const char *raw)
{
    const auto *p = reinterpret_cast<const uint8_t *>(raw ? raw : "");
    bool letters = false;   // writing the font has no glyphs for
    bool symbols = false;   // emoji and other pictures with no emoticon
    while (*p != 0) {
        uint32_t cp = 0;
        size_t n = 0;
        if (decodeUtf8(p, cp, n)) {
            for (const auto &m : kMedia) {
                if (m.cp == cp) {
                    return m.text;
                }
            }
            const uint32_t eq = plainEquivalent(cp);
            if (cp > 0x20 && eq != 0 && isUndrawable(eq)) {
                // Scripts (Greek to Hangul, CJK, Arabic presentation forms)
                // as opposed to punctuation, symbols, emoji and marks.
                const bool script = (cp >= 0x0180 && cp <= 0x1FFF) ||
                        (cp >= 0x2C00 && cp <= 0x2DFF) ||
                        (cp >= 0x2E80 && cp <= 0xD7FF) ||
                        (cp >= 0xF900 && cp <= 0xFDFF) ||
                        (cp >= 0xFE70 && cp <= 0xFEFC) ||
                        (cp >= 0xFF00 && cp <= 0xFFEF) ||
                        (cp >= 0x10000 && cp <= 0x1AFFF) ||
                        (cp >= 0x20000 && cp <= 0x3FFFF);
                const bool mark = cp == 0xFE0F || cp == 0x200D || cp == 0x200B ||
                        cp == 0x200E || cp == 0x200F || (cp >= 0x202A && cp <= 0x202E) ||
                        (cp >= 0x2060 && cp <= 0x206F) || cp == 0xFEFF || cp == 0xAD ||
                        (cp >= 0x7F && cp <= 0xA0);
                letters = letters || script;
                symbols = symbols || (!script && !mark);
            }
        }
        p += n;
    }
    if (letters) {
        return "Unsupported characters";
    }
    return symbols ? "Emoji" : "";
}

size_t SanitizeUtf8(const char *in, char *out, size_t outLen)
{
    if (out == nullptr || outLen == 0) {
        return 0;
    }
    size_t o = 0;
    bool lastSpace = true;  // also trims leading spaces
    bool needSpace = false; // an emoticon was just written
    const char *lastEmoticon = nullptr;
    const auto *p = reinterpret_cast<const uint8_t *>(in ? in : "");

    // Appends len bytes, whole or not at all. Returns false when full.
    auto put = [&](const void *src, size_t len) {
        if (o + len >= outLen) {
            return false;
        }
        std::memcpy(&out[o], src, len);
        o += len;
        return true;
    };

    while (*p != 0) {
        uint32_t cp = 0;
        size_t n = 0;
        const bool valid = decodeUtf8(p, cp, n);
        const uint8_t *src = p;
        size_t srcLen = n;
        uint8_t plain = 0;
        if (valid) {
            const uint32_t eq = plainEquivalent(cp);
            if (eq == 0) {
                p += n;
                continue;
            }
            if (eq != cp) {
                cp = eq;
                plain = static_cast<uint8_t>(eq);
                src = &plain;
                srcLen = 1;
            }
        }

        if (valid && isUndrawable(cp)) {
            const char *emo = EmojiText(cp);
            if (emo != nullptr && emo != lastEmoticon) {
                // Its own word: "Hola :)", ":) gracias".
                if (o > 0 && !lastSpace && out[o - 1] != '\n' && !put(" ", 1)) {
                    break;
                }
                if (!put(emo, std::strlen(emo))) {
                    break;
                }
                lastSpace = false;
                needSpace = true;
            }
            if (emo != nullptr) {
                lastEmoticon = emo;
            }
            // Selectors, joiners and skin tones keep a run together.
            if (cp != 0xFE0F && cp != 0x200D && !(cp >= 0x1F3FB && cp <= 0x1F3FF) &&
                    emo == nullptr) {
                lastEmoticon = nullptr;
            }
        } else if (valid) {
            const bool space = (cp == ' ');
            const bool newline = (cp == '\n');
            lastEmoticon = nullptr;
            if (needSpace && !space && !newline) {
                if (!put(" ", 1)) {
                    break;
                }
            }
            needSpace = false;
            if (newline) {
                // One line break at most, none at the start, and no spaces
                // left before it: blank lines cost a small screen too much.
                while (o > 0 && out[o - 1] == ' ') {
                    o--;
                }
                if (o > 0 && out[o - 1] != '\n' && !put("\n", 1)) {
                    break;
                }
                lastSpace = true;   // trims the spaces that start the line
            } else {
                if (!(space && lastSpace)) {
                    if (!put(src, srcLen)) {
                        break;  // keep whole characters only
                    }
                }
                lastSpace = space;
            }
        }
        p += n;
    }

    while (o > 0 && (out[o - 1] == ' ' || out[o - 1] == '\n')) {
        o--;
    }
    out[o] = 0;
    return o;
}

void GlanceDetector::reset()
{
    mFacing = false;
    mFaceHolding = false;
    mFaceStart = 0;
    mArmed = false;
    mFired = false;
    mHolding = false;
    mHoldStart = 0;
}

bool GlanceDetector::feed(float x, float y, float z, uint32_t tMs)
{
    const float g2 = x * x + y * y + z * z;
    if (g2 < kMinG * kMinG || g2 > kMaxG * kMaxG) {
        // Moving: no pose to judge. Facing is kept through a jolt.
        mHolding = false;
        return false;
    }
    // Compare z / |g| without a square root: z >= k * |g|.
    const bool faceUp = z > 0.0f && z * z >= kFaceNz * kFaceNz * g2;
    const bool away = z <= 0.0f || z * z <= kAwayNz * kAwayNz * g2;

    // Facing: face up and steady, whatever came before.
    if (faceUp) {
        if (!mFaceHolding) {
            mFaceHolding = true;
            mFaceStart = tMs;
        } else if (tMs - mFaceStart >= kHoldMs) {
            mFacing = true;
        }
    } else if (away) {
        // Between the two thresholds facing is kept: no flicker at the edge.
        mFaceHolding = false;
        mFacing = false;
    }

    // Glance: the arm turned the face up, once.
    if (mFired) {
        return false;
    }
    if (away) {
        mArmed = true;
        mHolding = false;
        return false;
    }
    if (!mArmed || !faceUp) {
        mHolding = false;
        return false;
    }
    if (!mHolding) {
        mHolding = true;
        mHoldStart = tMs;
        return false;
    }
    if (tMs - mHoldStart >= kHoldMs) {
        mFired = true;
        return true;
    }
    return false;
}

// ---------------------------------------------------------------------------
// Alert styles
// ---------------------------------------------------------------------------

const char *VibName(uint8_t style)
{
    static const char *const kNames[VIB_COUNT] = {
        "Off", "Soft", "Tap", "Standard", "Strong", "Pulse", "Heartbeat"};
    return style < VIB_COUNT ? kNames[style] : "?";
}

const char *SndName(uint8_t style)
{
    static const char *const kNames[SND_COUNT] = {
        "Off", "Beep", "Double", "Rising", "Alert"};
    return style < SND_COUNT ? kNames[style] : "?";
}

uint8_t VibNotes(uint8_t style, Interface::IVibro::Note *out)
{
    using V = Interface::IVibro;
    auto fx = [](uint8_t e, uint8_t loop = 0) { return V::Note {e, loop, 0}; };
    auto pause = [](uint32_t ms) { return V::Note {V::NO_EFFECT, 0, ms}; };
    uint8_t n = 0;
    switch (style) {
        case VIB_SOFT:
            out[n++] = fx(V::SOFT_BUMP_100);
            break;
        case VIB_TAP:
            out[n++] = fx(V::DOUBLE_CLICK_100);
            break;
        case VIB_STANDARD:
            out[n++] = fx(V::ALERT_1000MS_100);     // what every alert used before
            break;
        case VIB_STRONG:
            out[n++] = fx(V::STRONG_BUZZ_100);
            out[n++] = pause(150);
            out[n++] = fx(V::STRONG_BUZZ_100);
            break;
        case VIB_PULSE:
            out[n++] = fx(V::PULSING_STRONG_1_100, 1);
            break;
        case VIB_HEARTBEAT:
            out[n++] = fx(V::SHORT_DOUBLE_CLICK_STRONG_1_100);
            out[n++] = pause(400);
            out[n++] = fx(V::SHORT_DOUBLE_CLICK_STRONG_1_100);
            break;
        default:
            break;
    }
    return n;
}

uint8_t SndNotes(uint8_t style, uint8_t level, Interface::IBuzzer::Note *out)
{
    using B = Interface::IBuzzer;
    if (level < 1 || level > 3) {
        level = 2;
    }
    auto tone = [level](uint32_t ms, uint16_t hz = 0) { return B::Note {ms, level, hz}; };
    auto rest = [](uint32_t ms) { return B::Note {ms, 0, 0}; };
    uint8_t n = 0;
    switch (style) {
        case SND_BEEP:
            out[n++] = tone(80);
            break;
        case SND_DOUBLE:
            out[n++] = tone(60);
            out[n++] = rest(60);
            out[n++] = tone(60);
            break;
        case SND_RISING:
            out[n++] = tone(70, 2700);
            out[n++] = tone(70, 3400);
            out[n++] = tone(90, 4100);
            break;
        case SND_ALERT: {
            // The pattern every alert used before (levels 3 and 1 in turn);
            // the loud notes follow the level.
            for (uint8_t i = 0; i < 7; ++i) {
                out[n++] = B::Note {100, static_cast<uint8_t>((i % 2 == 0) ? level : 1), 0};
            }
            break;
        }
        default:
            break;
    }
    return n;
}

WatchSettingsLocal::NotifAlerts::Kind KindOf(PhoneNotification::Category c)
{
    switch (c) {
        case PhoneNotification::Category::INCOMING_CALL:
        case PhoneNotification::Category::ACTIVE_CALL:
        case PhoneNotification::Category::MISSED_CALL:
            return WatchSettingsLocal::NotifAlerts::CALLS;
        case PhoneNotification::Category::MESSAGE:
            return WatchSettingsLocal::NotifAlerts::MESSAGES;
        default:
            return WatchSettingsLocal::NotifAlerts::OTHER;
    }
}

void SyncSwitches(WatchSettingsLocal &s)
{
    s.vibro.msgCalls = s.notif.anyVib();
    s.sound.msgCalls = s.notif.anySnd();
}

} // namespace NotifApps
