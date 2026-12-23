#!/usr/bin/env python3
"""
Generates the generic notification glyphs used by the phone notification
screens (NotificationGlyphs.cpp) and a preview PNG.

The glyphs are deliberately generic pictograms (speech bubble, envelope,
camera, ...). They are not, and must not become, third-party logos: the
source app is identified by the glyph, an accent colour and the app's name.

Each glyph is drawn at 4x on a 96x96 canvas, downsampled to 24x24 and
quantised to 2-bit alpha (4 levels), packed 4 pixels per byte, MSB first.

Usage: gen_glyphs.py <out.cpp> [preview.png]
"""

import sys
from PIL import Image, ImageDraw

S = 4            # supersampling factor
N = 24           # final glyph size
C = N * S        # canvas size


def canvas():
    img = Image.new("L", (C, C), 0)
    return img, ImageDraw.Draw(img)


def g_generic():
    # Bell
    img, d = canvas()
    d.pieslice([20, 14, 76, 70], 180, 360, fill=255)
    d.rectangle([20, 42, 76, 70], fill=255)
    d.polygon([(14, 74), (82, 74), (76, 64), (20, 64)], fill=255)
    d.ellipse([38, 74, 58, 90], fill=255)
    d.ellipse([42, 6, 54, 18], fill=255)
    return img


def g_chat():
    # Speech bubble with a tail
    img, d = canvas()
    d.rounded_rectangle([6, 12, 90, 70], radius=22, fill=255)
    d.polygon([(22, 62), (14, 90), (44, 66)], fill=255)
    for x in (28, 48, 68):
        d.ellipse([x - 6, 35, x + 6, 47], fill=0)
    return img


def g_mail():
    img, d = canvas()
    d.rounded_rectangle([6, 20, 90, 78], radius=8, fill=255)
    d.line([(10, 24), (48, 54), (86, 24)], fill=0, width=8)
    return img


def g_camera():
    img, d = canvas()
    d.rounded_rectangle([6, 24, 90, 82], radius=14, fill=255)
    d.rounded_rectangle([30, 14, 66, 30], radius=6, fill=255)
    d.ellipse([28, 34, 68, 74], fill=0)
    d.ellipse([37, 43, 59, 65], fill=255)
    return img


def g_work():
    # Briefcase
    img, d = canvas()
    d.rounded_rectangle([6, 28, 90, 82], radius=10, fill=255)
    d.rounded_rectangle([32, 12, 64, 34], radius=6, outline=255, width=8)
    d.rectangle([6, 50, 90, 55], fill=0)
    d.rectangle([42, 46, 54, 60], fill=255)
    return img


def g_video():
    # Play button
    img, d = canvas()
    d.rounded_rectangle([4, 18, 92, 78], radius=18, fill=255)
    d.polygon([(38, 32), (38, 64), (66, 48)], fill=0)
    return img


def g_social():
    # Two people
    img, d = canvas()
    d.ellipse([16, 14, 44, 42], fill=255)
    d.pieslice([4, 46, 56, 98], 180, 360, fill=255)
    d.ellipse([54, 20, 78, 44], fill=255)
    d.pieslice([46, 50, 88, 92], 180, 360, fill=255)
    d.rectangle([0, 72, 95, 95], fill=0)
    return img


def g_calendar():
    img, d = canvas()
    d.rounded_rectangle([8, 16, 88, 86], radius=10, fill=255)
    d.rectangle([14, 36, 82, 80], fill=0)
    d.rectangle([24, 6, 32, 24], fill=255)
    d.rectangle([64, 6, 72, 24], fill=255)
    for y in (44, 62):
        for x in (22, 42, 62):
            d.rectangle([x, y, x + 12, y + 12], fill=255)
    return img


def g_money():
    # Banknote
    img, d = canvas()
    d.rounded_rectangle([4, 22, 92, 74], radius=8, fill=255)
    d.ellipse([34, 30, 62, 66], fill=0)
    d.ellipse([41, 37, 55, 59], fill=255)
    d.ellipse([12, 42, 22, 54], fill=0)
    d.ellipse([74, 42, 84, 54], fill=0)
    return img


def g_ride():
    # Car, front view
    img, d = canvas()
    d.polygon([(22, 22), (74, 22), (86, 50), (10, 50)], fill=255)
    d.rounded_rectangle([4, 46, 92, 74], radius=8, fill=255)
    d.polygon([(28, 30), (68, 30), (75, 46), (21, 46)], fill=0)
    d.ellipse([12, 54, 26, 66], fill=0)
    d.ellipse([70, 54, 84, 66], fill=0)
    d.rectangle([10, 74, 24, 88], fill=255)
    d.rectangle([72, 74, 86, 88], fill=255)
    return img


def g_music():
    img, d = canvas()
    d.ellipse([10, 62, 40, 86], fill=255)
    d.ellipse([56, 54, 86, 78], fill=255)
    d.rectangle([32, 16, 40, 74], fill=255)
    d.rectangle([78, 8, 86, 66], fill=255)
    d.polygon([(32, 16), (86, 6), (86, 24), (32, 34)], fill=255)
    return img


def g_phone():
    img, d = canvas()
    d.arc([10, 10, 86, 86], 100, 170, fill=255, width=20)
    d.rounded_rectangle([8, 10, 34, 34], radius=8, fill=255)
    d.rounded_rectangle([62, 62, 86, 86], radius=8, fill=255)
    d.line([(20, 30), (24, 50), (40, 68), (66, 76)], fill=255, width=16)
    return img


# Order must match NotifGlyph in NotificationApps.hpp
GLYPHS = [
    ("Generic", g_generic),
    ("Chat", g_chat),
    ("Mail", g_mail),
    ("Camera", g_camera),
    ("Work", g_work),
    ("Video", g_video),
    ("Social", g_social),
    ("Calendar", g_calendar),
    ("Money", g_money),
    ("Ride", g_ride),
    ("Music", g_music),
    ("Phone", g_phone),
]


def quantise(img):
    small = img.resize((N, N), Image.LANCZOS)
    px = list(small.get_flattened_data() if hasattr(small, "get_flattened_data") else small.getdata())
    levels = [min(3, (p + 42) // 85) for p in px]
    packed = []
    for i in range(0, len(levels), 4):
        b = 0
        for j in range(4):
            b = (b << 2) | levels[i + j]
        packed.append(b)
    return levels, packed


def main():
    out = sys.argv[1]
    preview = sys.argv[2] if len(sys.argv) > 2 else None
    lines = [
        "/**",
        " * @file    NotificationGlyphs.cpp",
        " * @brief   Generic notification glyphs, 24x24, 2-bit alpha.",
        " * @note    GENERATED by Software/Utilities/Scripts/notification-glyphs/",
        " *          gen_glyphs.py. Do not edit by hand.",
        " */",
        "",
        '#if !defined(SIMULATOR)',
        '#include "NotificationApps.hpp"',
        '#else // defined(SIMULATOR)',
        '#include "../../../Header/Components/Shared/NotificationApps.hpp"',
        '#endif // defined(SIMULATOR)',
        "",
        "namespace NotifApps {",
        "",
        "const uint8_t kGlyphMasks[static_cast<uint8_t>(NotifGlyph::Count)][kGlyphBytes] = {",
    ]
    previews = []
    for name, fn in GLYPHS:
        levels, packed = quantise(fn())
        previews.append(levels)
        lines.append(f"    // {name}")
        lines.append("    {")
        for i in range(0, len(packed), 12):
            row = ", ".join(f"0x{b:02X}" for b in packed[i:i + 12])
            lines.append(f"        {row},")
        lines.append("    },")
    lines += ["};", "", "} // namespace NotifApps", ""]
    with open(out, "w") as f:
        f.write("\n".join(lines))

    if preview:
        scale = 4
        img = Image.new("L", (len(GLYPHS) * (N + 4) * scale, (N + 4) * scale), 0)
        for k, levels in enumerate(previews):
            g = Image.new("L", (N, N))
            g.putdata([v * 85 for v in levels])
            g = g.resize((N * scale, N * scale), Image.NEAREST)
            img.paste(g, (k * (N + 4) * scale + 2 * scale, 2 * scale))
        img.save(preview)


if __name__ == "__main__":
    main()
