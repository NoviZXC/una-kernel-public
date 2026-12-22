/**
 ******************************************************************************
 * @file    NotificationText.hpp
 * @brief   Make phone notification text drawable with the watch fonts.
 ******************************************************************************
 * The fonts on the notification screens hold printable ASCII only, and
 * TouchGFX draws any other character as "?". Phones put typographic
 * characters in otherwise plain text: Android writes "10:00 – 11:00 AM"
 * in calendar notifications, messages carry curly apostrophes, and names
 * are often wrapped in invisible direction marks. simplify() replaces the
 * common ones with plain equivalents and drops the invisible ones:
 *
 *  - special spaces (no-break, thin, narrow no-break, ...)  ->  " "
 *  - dashes, hyphens and the minus sign                      ->  "-"
 *  - curly single quotes and the prime                       ->  "'"
 *  - curly double quotes, guillemets and the double prime    ->  "\""
 *  - the ellipsis                                            ->  "..."
 *  - bullets and the middle dot                              ->  "-"
 *  - line and paragraph separators                           ->  "\n"
 *  - zero-width and direction marks, soft hyphen,
 *    variation selectors, byte order mark                    ->  removed
 *
 * Everything else, including accented letters and invalid UTF-8, is kept as
 * it was. The result is never longer than the input.
 ******************************************************************************
 */

#ifndef NOTIFICATION_TEXT_HPP
#define NOTIFICATION_TEXT_HPP

#include <cstddef>
#include <cstdint>
#include <string>
#include <string_view>

namespace NotificationText {

namespace Detail {

/// Plain text for a code point, or nullptr to keep the character as it is.
/// An empty string drops it.
inline const char* replacement(uint32_t cp)
{
    switch (cp) {
        // Spaces
        case 0x00A0: case 0x1680: case 0x202F: case 0x205F: case 0x3000:
            return " ";
        // Line and paragraph separators
        case 0x2028: case 0x2029:
            return "\n";
        // Dashes, hyphens, minus
        case 0x2010: case 0x2011: case 0x2012: case 0x2013: case 0x2014:
        case 0x2015: case 0x2212:
            return "-";
        // Single quotes, prime
        case 0x2018: case 0x2019: case 0x201A: case 0x201B: case 0x2032:
            return "'";
        // Double quotes, guillemets, double prime
        case 0x201C: case 0x201D: case 0x201E: case 0x201F: case 0x00AB:
        case 0x00BB: case 0x2033:
            return "\"";
        // Single guillemets
        case 0x2039: return "<";
        case 0x203A: return ">";
        // Ellipsis
        case 0x2026:
            return "...";
        // Bullets, middle dot
        case 0x2022: case 0x00B7: case 0x2027: case 0x2219:
            return "-";
        // Invisible: soft hyphen, zero-width and direction marks, word
        // joiner, direction embeddings and isolates, variation selectors,
        // byte order mark
        case 0x00AD: case 0x200B: case 0x200C: case 0x200D: case 0x200E:
        case 0x200F: case 0x202A: case 0x202B: case 0x202C: case 0x202D:
        case 0x202E: case 0x2060: case 0x2066: case 0x2067: case 0x2068:
        case 0x2069: case 0xFE0E: case 0xFE0F: case 0xFEFF:
            return "";
        default:
            break;
    }
    if (cp >= 0x2000 && cp <= 0x200A) {     // en quad ... hair space
        return " ";
    }
    return nullptr;
}

/// Length of the well-formed UTF-8 sequence at s[i] and its code point, or
/// 0 if there is none.
inline size_t decode(std::string_view s, size_t i, uint32_t& cp)
{
    const auto byte = [&](size_t k) { return static_cast<unsigned char>(s[k]); };
    const unsigned char b0 = byte(i);
    size_t len;
    uint32_t min;
    if (b0 < 0x80)              { cp = b0;        return 1; }
    else if ((b0 & 0xE0) == 0xC0) { cp = b0 & 0x1F; len = 2; min = 0x80; }
    else if ((b0 & 0xF0) == 0xE0) { cp = b0 & 0x0F; len = 3; min = 0x800; }
    else if ((b0 & 0xF8) == 0xF0) { cp = b0 & 0x07; len = 4; min = 0x10000; }
    else                        { return 0; }
    if (i + len > s.size()) {
        return 0;
    }
    for (size_t k = 1; k < len; ++k) {
        if ((byte(i + k) & 0xC0) != 0x80) {
            return 0;
        }
        cp = (cp << 6) | (byte(i + k) & 0x3F);
    }
    if (cp < min || cp > 0x10FFFF || (cp >= 0xD800 && cp <= 0xDFFF)) {
        return 0;
    }
    return len;
}

} // namespace Detail

/// The text with typographic characters replaced as described above.
/// Replace typographic characters in place, without a second buffer: the
/// notification path runs close to the heap's limit. Every replacement is no
/// longer than the sequence it replaces, so the write position never passes
/// the read position, and each sequence is decoded before it is overwritten.
inline void simplify(std::string& text)
{
    size_t w = 0;
    for (size_t r = 0; r < text.size(); ) {
        uint32_t cp = 0;
        const size_t len = Detail::decode(text, r, cp);
        if (len == 0) {
            text[w++] = text[r++];      // not UTF-8: keep the byte
            continue;
        }
        if (const char* plain = (len > 1) ? Detail::replacement(cp) : nullptr) {
            while (*plain != '\0') {
                text[w++] = *plain++;
            }
        } else {
            for (size_t k = 0; k < len; ++k) {
                text[w++] = text[r + k];
            }
        }
        r += len;
    }
    text.resize(w);
}

/// As simplify(), into a new string.
inline std::string simplified(std::string_view text)
{
    std::string out(text);
    simplify(out);
    return out;
}

} // namespace NotificationText

#endif // NOTIFICATION_TEXT_HPP
