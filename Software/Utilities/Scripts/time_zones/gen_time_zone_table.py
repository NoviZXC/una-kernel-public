#!/usr/bin/env python3
"""Generate the watch's time zone table from the IANA tz database.

The watch shows a picked zone with the C library's POSIX TZ rule, such as
"GMT0BST,M3.5.0/1,M10.5.0". Every compiled zone file (TZif, version 2 or
later) ends with that rule for the zone as it is now, so this reads the rule
from each file's last line rather than writing rules by hand.

Writes:
  Software/Libs/Source/Components/Time/TimeZoneData.cpp  the table
  Tests/Host/kernel/TimeZoneTable_vectors.inc            UTC offsets from the
      tz database at four instants of 2027, for the host test that checks
      every rule in the table against them

Run from anywhere:
  pip install tzdata
  python Software/Utilities/Scripts/time_zones/gen_time_zone_table.py

The intended source is the official Python "tzdata" package: it ships the
IANA zone files unchanged, with a clean version such as 2026f, the same on
every computer. To regenerate for a new tz release, upgrade it
(pip install -U tzdata) and run the script again.

--tzdir DIR reads another directory of compiled zone files instead, such as
/usr/share/zoneinfo; a system's files may carry local patches (a version
ending in "-dirty"), so use it only to compare. Without --tzdir and without
the package, the script falls back to /usr/share/zoneinfo.

It also prints which DST rules and offsets in use (zone1970.tab) the table
does not cover, and the table's size in flash.
"""

import argparse
import datetime
import pathlib
import re
import struct
import sys
import zoneinfo

REPO = pathlib.Path(__file__).resolve().parents[4]
OUT_TABLE = REPO / "Software/Libs/Source/Components/Time/TimeZoneData.cpp"
OUT_VECTORS = REPO / "Tests/Host/kernel/TimeZoneTable_vectors.inc"

# The picker's lists are Menu wheels, which hold at most 30 items
# (Menu::skMaxNumberOfItems). The region list adds "Auto" to the regions.
MAX_ITEMS = 30
# A label fills a menu item's text buffer (TEXT_SIZE, 32 with the ending 0).
MAX_LABEL = 31

# Every label must be fully visible in the selected (centre) row of the wheel,
# in its usual font or, if it is too wide for that, in the smaller one the
# picker then draws it in. Keep these in step with the watch:
#   FONT, FONT_SMALL   SettingsClockFormatView.cpp kSelectedFont(Small)
#   VISIBLE_RADIUS     Menu.cpp kVisibleRadius: text stays inside this radius
#                      of the screen's centre, clear of the side bar's arc
#   ROW_Y, ROW_HEIGHT  MenuBase.cpp: the wheel's y and drawable size; the
#                      selected row is at the wheel's top (offset 0)
#   SCREEN_CENTRE_Y    half the 240 px display
FONT = "Poppins_SemiBold_30"
FONT_SMALL = "Poppins_SemiBold_25"
VISIBLE_RADIUS = 105
ROW_Y = 87
ROW_HEIGHT = 66
SCREEN_CENTRE_Y = 120
FONTS_DIR = REPO / "Software/App/TouchGFX-GUI/generated/fonts/src"

# Order of the region list.
REGIONS = [
    "Europe",
    "Africa",
    "Middle East",
    "Asia",
    "Oceania",
    "North America",
    "Caribbean",
    "South America",
    "Atlantic",
]

# (region, IANA zone, label). The label is the city, or a better-known city
# in the same zone (Delhi for Asia/Kolkata). One entry per zone: the settings
# file stores the zone's name, which has to lead back to one entry.
ZONES = [
    ("Europe", "Europe/London", "London"),
    ("Europe", "Europe/Dublin", "Dublin"),
    ("Europe", "Europe/Lisbon", "Lisbon"),
    ("Europe", "Europe/Madrid", "Madrid"),
    ("Europe", "Europe/Paris", "Paris"),
    ("Europe", "Europe/Brussels", "Brussels"),
    ("Europe", "Europe/Amsterdam", "Amsterdam"),
    ("Europe", "Europe/Berlin", "Berlin"),
    ("Europe", "Europe/Zurich", "Zurich"),
    ("Europe", "Europe/Rome", "Rome"),
    ("Europe", "Europe/Vienna", "Vienna"),
    ("Europe", "Europe/Prague", "Prague"),
    ("Europe", "Europe/Warsaw", "Warsaw"),
    ("Europe", "Europe/Oslo", "Oslo"),
    ("Europe", "Europe/Stockholm", "Stockholm"),
    ("Europe", "Europe/Helsinki", "Helsinki"),
    ("Europe", "Europe/Athens", "Athens"),
    ("Europe", "Europe/Kyiv", "Kyiv"),
    ("Europe", "Europe/Istanbul", "Istanbul"),
    ("Europe", "Europe/Moscow", "Moscow"),

    ("Africa", "Africa/Accra", "Accra"),
    ("Africa", "Africa/Casablanca", "Casablanca"),
    ("Africa", "Africa/Algiers", "Algiers"),
    ("Africa", "Africa/Lagos", "Lagos"),
    ("Africa", "Africa/Cairo", "Cairo"),
    ("Africa", "Africa/Johannesburg", "Johannesburg"),
    ("Africa", "Africa/Khartoum", "Khartoum"),
    ("Africa", "Africa/Nairobi", "Nairobi"),
    ("Africa", "Africa/Addis_Ababa", "Addis Ababa"),

    ("Middle East", "Asia/Jerusalem", "Jerusalem"),
    ("Middle East", "Asia/Beirut", "Beirut"),
    ("Middle East", "Asia/Gaza", "Gaza"),
    ("Middle East", "Asia/Amman", "Amman"),
    ("Middle East", "Asia/Baghdad", "Baghdad"),
    ("Middle East", "Asia/Riyadh", "Riyadh"),
    ("Middle East", "Asia/Qatar", "Doha"),
    ("Middle East", "Asia/Dubai", "Dubai"),
    ("Middle East", "Asia/Tehran", "Tehran"),
    ("Middle East", "Asia/Baku", "Baku"),

    ("Asia", "Asia/Kabul", "Kabul"),
    ("Asia", "Asia/Karachi", "Karachi"),
    ("Asia", "Asia/Tashkent", "Tashkent"),
    ("Asia", "Asia/Almaty", "Almaty"),
    ("Asia", "Asia/Kolkata", "Delhi"),
    ("Asia", "Asia/Colombo", "Colombo"),
    ("Asia", "Asia/Kathmandu", "Kathmandu"),
    ("Asia", "Asia/Dhaka", "Dhaka"),
    ("Asia", "Asia/Yangon", "Yangon"),
    ("Asia", "Asia/Bangkok", "Bangkok"),
    ("Asia", "Asia/Jakarta", "Jakarta"),
    ("Asia", "Asia/Ho_Chi_Minh", "Ho Chi Minh"),
    ("Asia", "Asia/Singapore", "Singapore"),
    ("Asia", "Asia/Hong_Kong", "Hong Kong"),
    ("Asia", "Asia/Shanghai", "Beijing"),
    ("Asia", "Asia/Taipei", "Taipei"),
    ("Asia", "Asia/Manila", "Manila"),
    ("Asia", "Asia/Seoul", "Seoul"),
    ("Asia", "Asia/Tokyo", "Tokyo"),
    ("Asia", "Asia/Vladivostok", "Vladivostok"),
    ("Asia", "Asia/Magadan", "Magadan"),
    ("Asia", "Asia/Kamchatka", "Kamchatka"),

    ("Oceania", "Australia/Perth", "Perth"),
    ("Oceania", "Australia/Eucla", "Eucla"),
    ("Oceania", "Australia/Darwin", "Darwin"),
    ("Oceania", "Australia/Adelaide", "Adelaide"),
    ("Oceania", "Australia/Brisbane", "Brisbane"),
    ("Oceania", "Australia/Sydney", "Sydney"),
    ("Oceania", "Australia/Melbourne", "Melbourne"),
    ("Oceania", "Australia/Hobart", "Hobart"),
    ("Oceania", "Australia/Lord_Howe", "Lord Howe"),
    ("Oceania", "Pacific/Noumea", "Noumea"),
    ("Oceania", "Pacific/Norfolk", "Norfolk"),
    ("Oceania", "Pacific/Auckland", "Auckland"),
    ("Oceania", "Pacific/Fiji", "Fiji"),
    ("Oceania", "Pacific/Chatham", "Chatham"),
    ("Oceania", "Pacific/Tongatapu", "Tongatapu"),
    ("Oceania", "Pacific/Kiritimati", "Kiritimati"),
    ("Oceania", "Pacific/Tahiti", "Tahiti"),
    ("Oceania", "Pacific/Marquesas", "Marquesas"),
    ("Oceania", "Pacific/Pago_Pago", "Pago Pago"),
    ("Oceania", "Pacific/Gambier", "Gambier"),
    ("Oceania", "Pacific/Pitcairn", "Pitcairn"),

    ("North America", "America/St_Johns", "St. John's"),
    ("North America", "America/Halifax", "Halifax"),
    ("North America", "America/Toronto", "Toronto"),
    ("North America", "America/New_York", "New York"),
    ("North America", "America/Chicago", "Chicago"),
    ("North America", "America/Winnipeg", "Winnipeg"),
    ("North America", "America/Mexico_City", "Mexico City"),
    ("North America", "America/Denver", "Denver"),
    ("North America", "America/Edmonton", "Edmonton"),
    ("North America", "America/Phoenix", "Phoenix"),
    ("North America", "America/Los_Angeles", "Los Angeles"),
    ("North America", "America/Vancouver", "Vancouver"),
    ("North America", "America/Anchorage", "Anchorage"),
    ("North America", "America/Adak", "Adak"),
    ("North America", "Pacific/Honolulu", "Honolulu"),
    ("North America", "America/Cancun", "Cancun"),
    ("North America", "America/Guatemala", "Guatemala"),
    ("North America", "America/Costa_Rica", "Costa Rica"),
    ("North America", "America/Panama", "Panama"),
    ("North America", "America/Miquelon", "Miquelon"),

    # Not America/Havana: from tzdata 2026f, Cuba stays on daylight time
    # until November 2027, so its rule would show an hour off until then.
    # Add it back once its zone file's last listed change has passed.
    ("Caribbean", "America/Nassau", "Nassau"),
    ("Caribbean", "America/Jamaica", "Kingston"),
    ("Caribbean", "America/Port-au-Prince", "Port-au-Prince"),
    ("Caribbean", "America/Santo_Domingo", "Santo Domingo"),
    ("Caribbean", "America/Puerto_Rico", "San Juan"),
    ("Caribbean", "America/Barbados", "Barbados"),
    ("Caribbean", "America/Port_of_Spain", "Port of Spain"),

    ("South America", "America/Bogota", "Bogota"),
    ("South America", "America/Lima", "Lima"),
    ("South America", "America/Guayaquil", "Guayaquil"),
    ("South America", "America/Caracas", "Caracas"),
    ("South America", "America/La_Paz", "La Paz"),
    ("South America", "America/Manaus", "Manaus"),
    ("South America", "America/Santiago", "Santiago"),
    ("South America", "America/Argentina/Buenos_Aires", "Buenos Aires"),
    ("South America", "America/Sao_Paulo", "Sao Paulo"),
    ("South America", "America/Montevideo", "Montevideo"),
    ("South America", "America/Asuncion", "Asuncion"),
    ("South America", "Pacific/Easter", "Easter Island"),
    ("South America", "America/Noronha", "Noronha"),

    ("Atlantic", "Etc/UTC", "UTC"),
    ("Atlantic", "Atlantic/Reykjavik", "Reykjavik"),
    ("Atlantic", "Atlantic/Azores", "Azores"),
    ("Atlantic", "Atlantic/Cape_Verde", "Cape Verde"),
    ("Atlantic", "Atlantic/Bermuda", "Bermuda"),
    ("Atlantic", "Atlantic/Stanley", "Stanley"),
]

# Instants the test vectors are taken at: mid-month in each season of 2027.
VECTOR_INSTANTS = [
    datetime.datetime(2027, month, 15, 12, tzinfo=datetime.timezone.utc)
    for month in (1, 4, 7, 10)
]

# --- POSIX TZ rules ---------------------------------------------------------

_NAME = r"(?:[A-Za-z]{3,10}|<[-+0-9A-Za-z]{3,10}>)"
_OFFSET = r"[-+]?\d{1,2}(?::\d{1,2}){0,2}"
_CHANGE = r"(?:M\d{1,2}\.\d\.\d|J\d+|\d+)(?:/[-+]?\d{1,3}(?::\d{1,2}){0,2})?"
_RULE = re.compile(
    rf"^(?P<std>{_NAME})(?P<stdoff>{_OFFSET})"
    rf"(?:(?P<dst>{_NAME})(?P<dstoff>{_OFFSET})?"
    rf"(?:,(?P<start>{_CHANGE}),(?P<end>{_CHANGE}))?)?$"
)


def hms(text):
    """'-5:30' -> -19800."""
    sign = -1 if text.startswith("-") else 1
    parts = [int(p) for p in text.lstrip("+-").split(":")]
    parts += [0] * (3 - len(parts))
    return sign * (parts[0] * 3600 + parts[1] * 60 + parts[2])


class Rule:
    """A POSIX TZ rule, with offsets in seconds east of UTC."""

    def __init__(self, text):
        m = _RULE.match(text)
        if not m:
            raise ValueError(f"not a POSIX TZ rule: {text!r}")
        self.std = m["std"]
        self.std_east = -hms(m["stdoff"])
        self.dst = m["dst"]
        self.dst_east = None
        self.start = m["start"]
        self.end = m["end"]
        if self.dst:
            self.dst_east = -hms(m["dstoff"]) if m["dstoff"] else self.std_east + 3600

    def problems(self):
        """What the watch could not apply as this rule says."""
        found = []
        if self.dst and not self.start:
            found.append("DST with no dates (newlib would use the US rule)")
        for change in (self.start, self.end):
            if not change:
                continue
            if not change.startswith("M"):
                found.append(f"{change}: only Mm.w.d dates are read")
            if "/-" in change:
                found.append(f"{change}: newlib reads a negative time as unsigned")
        return found

    def with_positive_dst(self):
        """The same rule with DST ahead of standard time.

        Ireland's rule calls winter its DST, one hour behind its standard
        time. The phone's Local Time Information carries DST as a positive
        amount, so it is turned round: the summer offset becomes standard and
        the winter offset DST. Each change keeps its wall-clock time, which
        was given in the offset in force before it, and still is.
        """
        if not self.dst or self.dst_east >= self.std_east:
            return self
        turned = Rule.__new__(Rule)
        turned.std, turned.dst = self.dst, self.std
        turned.std_east, turned.dst_east = self.dst_east, self.std_east
        turned.start, turned.end = self.end, self.start
        return turned

    def text(self):
        def offset(east):
            west = -east
            sign = "-" if west < 0 else ""
            west = abs(west)
            h, m, s = west // 3600, west % 3600 // 60, west % 60
            out = f"{sign}{h}"
            if m or s:
                out += f":{m:02d}"
            if s:
                out += f":{s:02d}"
            return out

        out = self.std + offset(self.std_east)
        if self.dst:
            out += self.dst
            if self.dst_east != self.std_east + 3600:
                out += offset(self.dst_east)
            out += f",{self.start},{self.end}"
        return out

    def key(self):
        """The rule with its names left out, to compare rules."""
        return (self.std_east, self.dst_east, self.start, self.end)


# --- Zone files -------------------------------------------------------------

def find_tzdir(arg):
    if arg:
        return pathlib.Path(arg)
    try:
        import tzdata  # noqa: F401  (optional)
        return pathlib.Path(tzdata.__file__).parent / "zoneinfo"
    except ImportError:
        return pathlib.Path("/usr/share/zoneinfo")


def tzdata_version(tzdir):
    zi = tzdir / "tzdata.zi"
    if zi.exists():
        first = zi.read_text(encoding="ascii", errors="replace").splitlines()[0]
        if first.startswith("# version "):
            return first[len("# version "):].strip()
    try:
        import tzdata
        return tzdata.IANA_VERSION
    except (ImportError, AttributeError):
        return "unknown"


def footer(tzdir, name):
    data = (tzdir / name).read_bytes()
    if data[:4] != b"TZif" or data[4:5] not in (b"2", b"3", b"4"):
        raise ValueError(f"{name}: not a TZif file of version 2 or later")
    return data.rstrip(b"\n").rsplit(b"\n", 1)[-1].decode("ascii")


def last_transition(tzdir, name):
    """Time of the last change listed in a zone file, in seconds since 1970.

    The rule at the end of the file holds only after it. A zone whose
    changes follow no fixed rule (Gaza's, around Ramadan) lists them years
    ahead, and its rule is then only an approximation.
    """
    data = (tzdir / name).read_bytes()

    def counts(at):
        return struct.unpack(">6l", data[at + 20:at + 44])

    isutc, isstd, leap, times, types, chars = counts(0)
    at = 44 + times * 5 + types * 6 + chars + leap * 8 + isstd + isutc
    times = counts(at)[3]
    if times == 0:
        return None
    return struct.unpack(">q", data[at + 44 + 8 * (times - 1):at + 52 + 8 * (times - 1)])[0]


def zones_in_use(tzdir):
    names = []
    for line in (tzdir / "zone1970.tab").read_text(encoding="utf-8").splitlines():
        if line and not line.startswith("#"):
            names.append(line.split("\t")[2])
    return names


# --- Output -----------------------------------------------------------------

class Font:
    """A watch font's glyph widths, read from the code TouchGFX Designer
    generated for it, so the widths are the ones the watch draws with.

    Each GlyphNode row in Table_<font>_2bpp.cpp is
      {dataOffset, unicode, width, height, top, left, advance, kerningPos,
       kerningSize, flags}
    and a string's width (Font::getStringWidth) is the sum of its letters'
    advances, the distance the pen moves after each one, plus any kerning.
    The line height is the third argument of the font's GeneratedFont(...).
    """

    GLYPH = re.compile(r"\{\s*\d+,\s*0x([0-9A-Fa-f]+),\s*\d+,\s*\d+,\s*-?\d+,\s*-?\d+,\s*(\d+),")
    HEIGHT = re.compile(r"GeneratedFont \w+\(\w+,\s*\d+,\s*(\d+),")

    def __init__(self, name):
        table = (FONTS_DIR / f"Table_{name}_2bpp.cpp").read_text(encoding="utf-8")
        kerning = (FONTS_DIR / f"Kerning_{name}_2bpp.cpp").read_text(encoding="utf-8")
        self.name = name
        self.advance = {chr(int(cp, 16)): int(adv) for cp, adv in self.GLYPH.findall(table)}
        self.height = int(self.HEIGHT.search(table).group(1))
        # An empty kerning table is the single entry { 0, 0 }; this adds none.
        if len(re.findall(r"\{\s*-?\w+,\s*-?\d+\s*\}", kerning)) > 1:
            raise ValueError(f"{name} has kerning pairs, which this does not add")

    def width(self, text):
        missing = sorted({c for c in text if c not in self.advance})
        if missing:
            raise ValueError(f"{self.name} has no glyph for {''.join(missing)!r}")
        return sum(self.advance[c] for c in text)

    def fits_centre_row(self, text):
        """As Menu::centreRowFits: one line, centred in the selected row, with
        its farthest edge d from the screen's centre, fits if half its width w
        is inside the circle there: (w/2)^2 + d^2 <= R^2."""
        top = ROW_Y + (ROW_HEIGHT - self.height) // 2
        bottom = top + self.height
        d = max(abs(top - SCREEN_CENTRE_Y), abs(bottom - SCREEN_CENTRE_Y))
        w = self.width(text)
        return d < VISIBLE_RADIUS and w * w <= 4 * (VISIBLE_RADIUS**2 - d * d)


def c_string(text):
    return '"' + text.replace("\\", "\\\\").replace('"', '\\"') + '"'


def write(path, text):
    path.write_text(text, encoding="ascii", newline="\n")
    print(f"wrote {path.relative_to(REPO)}")


def main():
    parser = argparse.ArgumentParser(description=__doc__.splitlines()[0])
    parser.add_argument("--tzdir", help="directory of compiled zone files")
    args = parser.parse_args()

    tzdir = find_tzdir(args.tzdir)
    if not (tzdir / "Etc/UTC").exists():
        sys.exit(f"no zone files in {tzdir}: give --tzdir, or pip install tzdata")
    version = tzdata_version(tzdir)
    zoneinfo.reset_tzpath(to=[str(tzdir)])

    errors = []
    if len(REGIONS) + 1 > MAX_ITEMS:
        errors.append(f"{len(REGIONS)} regions and Auto do not fit a {MAX_ITEMS}-item list")

    names = [z[1] for z in ZONES]
    for name in sorted({n for n in names if names.count(n) > 1}):
        errors.append(f"{name}: listed twice")

    entries = []
    for region, name, label in ZONES:
        if region not in REGIONS:
            errors.append(f"{name}: unknown region {region!r}")
            continue
        if not label.isascii() or len(label) > MAX_LABEL:
            errors.append(f"{name}: label {label!r} is not ASCII of at most {MAX_LABEL} characters")
            continue
        try:
            rule = Rule(footer(tzdir, name))
        except (OSError, ValueError) as e:
            errors.append(f"{name}: {e}")
            continue
        errors += [f"{name}: {p}" for p in rule.problems()]
        entries.append((REGIONS.index(region), label, name, rule.with_positive_dst()))

    for i, region in enumerate(REGIONS):
        count = sum(1 for e in entries if e[0] == i)
        if not 0 < count <= MAX_ITEMS:
            errors.append(f"{region}: {count} zones; a list holds 1 to {MAX_ITEMS}")

    # Region and city labels against the selected row: in its font, or else in
    # the smaller one the picker falls back to.
    font, small = Font(FONT), Font(FONT_SMALL)
    shrunk = []
    for label in REGIONS + [e[1] for e in entries]:
        try:
            if font.fits_centre_row(label):
                continue
            if not small.fits_centre_row(label):
                errors.append(
                    f"label {label!r} is {small.width(label)} px in {FONT_SMALL}, too wide for "
                    f"the selected row even there: give it a shorter label"
                )
                continue
        except ValueError as e:
            errors.append(f"label {label!r}: {e}")
            continue
        shrunk.append(label)

    if errors:
        sys.exit("\n".join(["errors:"] + errors))

    # The table: by region, then label, so each region is one run of entries.
    entries.sort(key=lambda e: (e[0], e[1].casefold()))

    # Coverage of what is in use.
    covered = {Rule(footer(tzdir, e[2])).key() for e in entries}
    covered_offsets = set()
    for e in entries:
        r = Rule(footer(tzdir, e[2]))
        covered_offsets |= {r.std_east, r.dst_east} - {None}
    missing_rules = {}
    missing_offsets = {}
    for name in zones_in_use(tzdir):
        try:
            r = Rule(footer(tzdir, name))
        except ValueError as e:
            print(f"skipped {name}: {e}")
            continue
        if r.key() not in covered:
            missing_rules.setdefault(r.key(), []).append(name)
        for east in {r.std_east, r.dst_east} - {None}:
            if east not in covered_offsets:
                missing_offsets.setdefault(east, []).append(name)

    print(f"tzdata {version}: {len(entries)} zones in {len(REGIONS)} regions")
    for i, region in enumerate(REGIONS):
        print(f"  {region}: {sum(1 for e in entries if e[0] == i)}")
    print(f"labels the selected row draws in {FONT_SMALL}: {', '.join(shrunk) or 'none'}")
    if missing_offsets:
        print("offsets in use that no zone in the table has:")
        for east, zones in sorted(missing_offsets.items()):
            h, m = divmod(abs(east) // 60, 60)
            print(f"  UTC{'-' if east < 0 else '+'}{h}:{m:02d}  {', '.join(zones[:4])}")
    else:
        print("every offset in use is in the table")
    print(f"rules in use that are not in the table: {len(missing_rules)}")
    for key, zones in sorted(missing_rules.items(), key=lambda kv: kv[0][0]):
        print(f"  {Rule(footer(tzdir, zones[0])).text():45} {', '.join(zones[:4])}")

    now = datetime.datetime.now(datetime.timezone.utc).timestamp()
    ahead = [e[2] for e in entries if (last_transition(tzdir, e[2]) or 0) > now]
    if ahead:
        print("zones that list changes after today, so their rule is an approximation")
        print("(the host test checks it at the vector instants): " + ", ".join(ahead))

    strings = sum(len(e[2]) + len(e[1]) + len(e[3].text()) + 3 for e in entries)
    strings += sum(len(r) + 1 for r in REGIONS)
    print(f"flash: about {strings} bytes of strings, plus 16 bytes an entry")

    # TimeZoneData.cpp
    lines = [
        "/**",
        " ******************************************************************************",
        " * @file    TimeZoneData.cpp",
        f" * @brief   The zones the watch offers, from tzdata {version}.",
        " *",
        " *          Generated by Software/Utilities/Scripts/time_zones/",
        " *          gen_time_zone_table.py. Do not edit: change the script and",
        " *          run it again.",
        " ******************************************************************************",
        " */",
        "",
        '#include "Time/TimeZoneTable.hpp"',
        "",
        "namespace TimeZoneTable",
        "{",
        "",
        f"const char kTzdataVersion[] = {c_string(version)};",
        "",
        "const Zone kZones[] = {",
    ]
    for region, label, name, rule in entries:
        lines.append(f"    {{{c_string(name)}, {c_string(label)}, {c_string(rule.text())}, {region}}},")
    lines += [
        "};",
        "",
        "const uint16_t kZoneCount = sizeof(kZones) / sizeof(kZones[0]);",
        "",
        "const Region kRegions[] = {",
    ]
    first = 0
    for i, region in enumerate(REGIONS):
        count = sum(1 for e in entries if e[0] == i)
        lines.append(f"    {{{c_string(region)}, {first}, {count}}},")
        first += count
    lines += [
        "};",
        "",
        "const uint8_t kRegionCount = sizeof(kRegions) / sizeof(kRegions[0]);",
        "",
        "} /* namespace TimeZoneTable */",
        "",
    ]
    write(OUT_TABLE, "\n".join(lines))

    # TimeZoneTable_vectors.inc
    lines = [
        f"// Generated by gen_time_zone_table.py from tzdata {version}. Do not edit.",
        "// UTC offset of each zone in the table at four instants of 2027, from",
        "// the tz database: {zone, seconds since 1970 UTC, offset in seconds}.",
    ]
    for _, _, name, _ in sorted(entries, key=lambda e: e[2]):
        zone = zoneinfo.ZoneInfo(name)
        for instant in VECTOR_INSTANTS:
            offset = int(instant.astimezone(zone).utcoffset().total_seconds())
            lines.append(f"{{{c_string(name)}, {int(instant.timestamp())}, {offset}}},")
    write(OUT_VECTORS, "\n".join(lines) + "\n")


if __name__ == "__main__":
    main()
