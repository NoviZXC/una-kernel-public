// Host unit tests for the Apple Notification Center Service (ANCS) data parser.

#include <gtest/gtest.h>
#include <vector>
#include <utility>
#include <string>
#include <random>
#include <cstring>
#include <algorithm>

#include <cstdint>
#include <string_view>

#include "Components/External/BLE/Services/ANCS/ParserANCS.hpp"

using namespace Ble::ANCS;

TEST(ParserANCS, ParseNotificationSourceValid)
{
    // EventID, Flags, CategoryID, CategoryCount, UID (4 bytes LE = 0x0A0B0C0D).
    const uint8_t msg[] = {
        EventIDNotificationAdded, EventFlagImportant, CategoryIDSocial, 2,
        0x0D, 0x0C, 0x0B, 0x0A
    };

    NotificationSource ns {};
    ASSERT_TRUE(ParseNotificationSource(msg, sizeof(msg), ns));
    EXPECT_EQ(ns.EventID, EventIDNotificationAdded);
    EXPECT_EQ(ns.EventFlags, EventFlagImportant);
    EXPECT_EQ(ns.CategoryID, CategoryIDSocial);
    EXPECT_EQ(ns.CategoryCount, 2);
    EXPECT_EQ(ns.NotificationUID, 0x0A0B0C0Du);
}

TEST(ParserANCS, ParseNotificationSourceTooShort)
{
    NotificationSource ns {};
    EXPECT_FALSE(ParseNotificationSource(nullptr, 0, ns));

    // A full packet is 8 bytes (the 4-byte UID spans message[4]..message[7]).
    // Any shorter peer-supplied length must be rejected before those reads, so
    // a 5-7 byte packet does not read past its buffer. The backing buffer is
    // sized exactly to len so a regression to the old len<5 guard reads OOB.
    for (uint16_t len = 1; len < 8; len++) {
        const uint8_t buf[7] = { 0, 0, 0, 0, 0, 0, 0 };
        EXPECT_FALSE(ParseNotificationSource(buf, len, ns))
                << "len=" << len << " should be rejected";
    }
}

TEST(ParserANCS, CreateAttributeRequestPacket)
{
    AttrInfo attrs[] = {
        { NotificationAttributeIDAppIdentifier, 0, {} },
        { NotificationAttributeIDTitle, 32, {} },  // needs a 2-byte max length
    };
    uint8_t buff[16] {};

    uint16_t n = CreateAttributeRequest(0x12345678u, attrs, 2, buff,
            sizeof(buff));

    // CommandID(1) + UID(4) + AppId(1) + Title(1) + maxLen(2) = 9.
    ASSERT_EQ(n, 9u);
    EXPECT_EQ(buff[0], CommandIDGetNotificationAttributes);
    EXPECT_EQ(buff[1], 0x78);
    EXPECT_EQ(buff[2], 0x56);
    EXPECT_EQ(buff[3], 0x34);
    EXPECT_EQ(buff[4], 0x12);
    EXPECT_EQ(buff[5], NotificationAttributeIDAppIdentifier);
    EXPECT_EQ(buff[6], NotificationAttributeIDTitle);
    EXPECT_EQ(buff[7], 32);  // maxLen low byte
    EXPECT_EQ(buff[8], 0);   // maxLen high byte
}

TEST(ParserANCS, CreateAttributeRequestRejectsInvalidInput)
{
    AttrInfo bad[] = { { 0xFF, 0, {} } };       // invalid attribute ID
    uint8_t buff[16] {};
    EXPECT_EQ(CreateAttributeRequest(1, bad, 1, buff, sizeof(buff)), 0u);

    AttrInfo ok[] = { { NotificationAttributeIDAppIdentifier, 0, {} } };
    EXPECT_EQ(CreateAttributeRequest(1, ok, 1, buff, 4), 0u);   // buffer too small
    EXPECT_EQ(CreateAttributeRequest(1, nullptr, 1, buff, sizeof(buff)), 0u);
}

TEST(ParserANCS, CreateActionRequestPacket)
{
    uint8_t buff[8] {};
    uint16_t n = CreateActionRequest(0x12345678u, ActionIDPositive, buff,
            sizeof(buff));

    ASSERT_EQ(n, 6u);
    EXPECT_EQ(buff[0], CommandIDPerformNotificationAction);
    EXPECT_EQ(buff[1], 0x78);
    EXPECT_EQ(buff[2], 0x56);
    EXPECT_EQ(buff[3], 0x34);
    EXPECT_EQ(buff[4], 0x12);
    EXPECT_EQ(buff[5], ActionIDPositive);

    EXPECT_EQ(CreateActionRequest(1, ActionIDPositive, buff, 5), 0u);  // too small
}

TEST(ParserANCS, AttributeParserAssemblesAcrossChunks)
{
    const uint32_t uid = 0x12345678u;
    AttrInfo attrs[] = {
        { NotificationAttributeIDAppIdentifier, 0, {} },
        { NotificationAttributeIDTitle, 0, {} },
    };
    uint8_t work[128] {};

    AttributeParser parser;
    parser.init(uid, attrs, 2, work, sizeof(work));

    // CommandID + UID + [AppId, len=3, "com"] + [Title, len=2, "Hi"].
    const uint8_t resp[] = {
        CommandIDGetNotificationAttributes,
        0x78, 0x56, 0x34, 0x12,
        NotificationAttributeIDAppIdentifier, 0x03, 0x00, 'c', 'o', 'm',
        NotificationAttributeIDTitle, 0x02, 0x00, 'H', 'i'
    };

    // Split mid-attribute to exercise streaming reassembly.
    EXPECT_EQ(parser.appendData(resp, 9), AttributeParser::Status::OK);
    EXPECT_EQ(parser.appendData(resp + 9, sizeof(resp) - 9),
            AttributeParser::Status::DONE);

    EXPECT_EQ(attrs[0].strv, std::string_view("com"));
    EXPECT_EQ(attrs[1].strv, std::string_view("Hi"));
}

TEST(ParserANCS, AttributeParserDiscardsStaleResponse)
{
    AttrInfo attrs[] = { { NotificationAttributeIDAppIdentifier, 0, {} } };
    uint8_t work[64] {};

    AttributeParser parser;
    parser.init(0x11111111u, attrs, 1, work, sizeof(work));

    // A late response to a previous request (different UID) must be discarded
    // as stale without failing the in-flight fetch...
    const uint8_t stale[] = {
        CommandIDGetNotificationAttributes, 0x78, 0x56, 0x34, 0x12,
        NotificationAttributeIDAppIdentifier, 0x01, 0x00, 'x'
    };
    EXPECT_EQ(parser.appendData(stale, sizeof(stale)),
            AttributeParser::Status::OK);

    // ...a continuation chunk of the discarded response is dropped the same
    // way...
    const uint8_t staleTail[] = { 'y', 'z' };
    EXPECT_EQ(parser.appendData(staleTail, sizeof(staleTail)),
            AttributeParser::Status::OK);

    // ...and the expected response still completes normally afterwards.
    const uint8_t expected[] = {
        CommandIDGetNotificationAttributes, 0x11, 0x11, 0x11, 0x11,
        NotificationAttributeIDAppIdentifier, 0x03, 0x00, 'c', 'o', 'm'
    };
    EXPECT_EQ(parser.appendData(expected, sizeof(expected)),
            AttributeParser::Status::DONE);
    EXPECT_EQ(attrs[0].strv, std::string_view("com"));
}

TEST(ParserANCS, AttributeParserRejectsDataAfterFinalAttribute)
{
    AttrInfo attrs[] = { { NotificationAttributeIDMessage, 0, {} } };
    uint8_t work[64] {};

    AttributeParser parser;
    parser.init(0x12345678u, attrs, 1, work, sizeof(work));

    const uint8_t resp[] = {
        CommandIDGetNotificationAttributes, 0x78, 0x56, 0x34, 0x12,
        NotificationAttributeIDMessage, 0x04, 0x00, 'B', 'o', 'd', 'y'
    };
    ASSERT_EQ(parser.appendData(resp, sizeof(resp)),
            AttributeParser::Status::DONE);

    // A duplicated response delivered before the fetch disarms the parser
    // must be rejected — the attribute list is already fully consumed, and
    // parsing on would index past its end.
    EXPECT_EQ(parser.appendData(resp, sizeof(resp)),
            AttributeParser::Status::ERROR);
    EXPECT_EQ(attrs[0].strv, std::string_view("Body"));
}

TEST(ParserANCS, ConvertDateToTmParsesIso)
{
    std::tm tm = ConvertDateToTm("20260622T134500", 15);
    EXPECT_EQ(tm.tm_year, 2026 - 1900);
    EXPECT_EQ(tm.tm_mon, 6 - 1);
    EXPECT_EQ(tm.tm_mday, 22);
    EXPECT_EQ(tm.tm_hour, 13);
    EXPECT_EQ(tm.tm_min, 45);
    EXPECT_EQ(tm.tm_sec, 0);
}

// ---------------------------------------------------------------------------
// The requests the kernel really makes (NotificationService): six base
// attributes, then the message with up to 2040 bytes, on a 2048-byte buffer.
// ---------------------------------------------------------------------------

namespace {

std::vector<uint8_t> Response(uint32_t uid,
        const std::vector<std::pair<uint8_t, std::string>> &attrs)
{
    std::vector<uint8_t> r = {
        CommandIDGetNotificationAttributes,
        static_cast<uint8_t>(uid), static_cast<uint8_t>(uid >> 8),
        static_cast<uint8_t>(uid >> 16), static_cast<uint8_t>(uid >> 24),
    };
    for (const auto &a : attrs) {
        r.push_back(a.first);
        r.push_back(static_cast<uint8_t>(a.second.size() & 0xFF));
        r.push_back(static_cast<uint8_t>(a.second.size() >> 8));
        r.insert(r.end(), a.second.begin(), a.second.end());
    }
    return r;
}

AttributeParser::Status Feed(AttributeParser &parser, const std::vector<uint8_t> &resp,
        size_t chunk)
{
    AttributeParser::Status status = AttributeParser::Status::ERROR;
    for (size_t off = 0; off < resp.size(); off += chunk) {
        const uint16_t len = static_cast<uint16_t>(std::min(chunk, resp.size() - off));
        status = parser.appendData(resp.data() + off, len);
        if (status == AttributeParser::Status::ERROR) {
            break;
        }
    }
    return status;
}

} // namespace

TEST(ParserANCS, WholeNotificationAtEveryPacketSize)
{
    // A WhatsApp message as iOS sends it: direction marks around the
    // sender, accents, an emoji; then the longest body, 2040 bytes.
    const std::vector<std::pair<uint8_t, std::string>> base = {
        {NotificationAttributeIDAppIdentifier, "net.whatsapp.WhatsApp"},
        {NotificationAttributeIDTitle, "\xE2\x81\xA8Hans Quiroz\xE2\x81\xA9"},
        {NotificationAttributeIDSubtitle, ""},
        {NotificationAttributeIDDate, "20261207T140700"},
        {NotificationAttributeIDPositiveActionLabel, ""},
        {NotificationAttributeIDNegativeActionLabel, "Clear"},
    };
    std::string body;
    while (body.size() + 13 <= 2040) {
        body += "ma\xC3\xB1" "ana \xF0\x9F\x98\x82 ";   // "mañana " + emoji, 13 bytes
    }
    body.resize(2040, '.');
    const std::vector<std::pair<uint8_t, std::string>> msg = {
        {NotificationAttributeIDMessage, body},
    };

    // BLE packets from the smallest to more than a whole response.
    const size_t chunks[] = {1, 2, 3, 7, 19, 20, 23, 61, 182, 244, 509, 4096};
    for (const size_t chunk : chunks) {
        static uint8_t work[2048];
        std::memset(work, 0xAA, sizeof(work));

        AttrInfo a[] = {
            {NotificationAttributeIDAppIdentifier, 32, {}}, {NotificationAttributeIDTitle, 255, {}}, {NotificationAttributeIDSubtitle, 255, {}},
            {NotificationAttributeIDDate, 16, {}}, {NotificationAttributeIDPositiveActionLabel, 16, {}}, {NotificationAttributeIDNegativeActionLabel, 16, {}},
        };
        AttributeParser parser;
        parser.init(0xCAFE0001u, a, 6, work, sizeof(work));
        ASSERT_EQ(Feed(parser, Response(0xCAFE0001u, base), chunk),
                AttributeParser::Status::DONE) << "chunk " << chunk;
        for (size_t i = 0; i < 6; ++i) {
            EXPECT_EQ(a[i].strv, std::string_view(base[i].second)) << "chunk " << chunk << " attr " << i;
        }

        AttrInfo m[] = { {NotificationAttributeIDMessage, sizeof(work) - 8, {}} };
        parser.init(0xCAFE0001u, m, 1, work, sizeof(work));
        ASSERT_EQ(Feed(parser, Response(0xCAFE0001u, msg), chunk),
                AttributeParser::Status::DONE) << "chunk " << chunk;
        EXPECT_EQ(m[0].strv, std::string_view(body)) << "chunk " << chunk;
    }
}

TEST(ParserANCS, AttributeLongerThanTheBufferDoesNotOverrun)
{
    // A phone (or anything pretending to be one) announcing more than was
    // asked for must not write past the work buffer.
    struct Guarded {
        uint8_t before[64];
        uint8_t work[256];
        uint8_t after[64];
    };
    static Guarded g;
    std::memset(&g, 0x5A, sizeof(g));

    AttrInfo m[] = { {NotificationAttributeIDMessage, sizeof(g.work) - 8, {}} };
    AttributeParser parser;
    parser.init(1, m, 1, g.work, sizeof(g.work));

    const std::vector<uint8_t> resp = Response(1, {{NotificationAttributeIDMessage, std::string(3000, 'x')}});
    AttributeParser::Status status = AttributeParser::Status::OK;
    for (size_t off = 0; off < resp.size() && status == AttributeParser::Status::OK; off += 20) {
        status = parser.appendData(resp.data() + off,
                static_cast<uint16_t>(std::min<size_t>(20, resp.size() - off)));
    }
    for (const uint8_t b : g.before) {
        ASSERT_EQ(b, 0x5A);
    }
    for (const uint8_t b : g.after) {
        ASSERT_EQ(b, 0x5A);
    }
    // Whatever it kept, it lies inside the buffer.
    if (!m[0].strv.empty()) {
        const auto *p = reinterpret_cast<const uint8_t *>(m[0].strv.data());
        EXPECT_GE(p, g.work);
        EXPECT_LE(p + m[0].strv.size(), g.work + sizeof(g.work));
    }
}

TEST(ParserANCS, RandomPacketsNeverOverrunTheBuffer)
{
    struct Guarded {
        uint8_t before[64];
        uint8_t work[300];
        uint8_t after[64];
    };
    static Guarded g;
    std::mt19937 rng(0xBEEF);

    for (int round = 0; round < 20000; ++round) {
        std::memset(&g, 0x5A, sizeof(g));
        AttrInfo a[] = {
            {NotificationAttributeIDAppIdentifier, 32, {}}, {NotificationAttributeIDTitle, 255, {}}, {NotificationAttributeIDMessage, 200, {}},
        };
        AttributeParser parser;
        const uint32_t uid = 0x01020304u;
        parser.init(uid, a, 3, g.work, sizeof(g.work));

        // Half the rounds start like a real answer, so the fuzz gets past
        // the header checks and into the attributes.
        uint8_t pkt[64];
        const int packets = 1 + static_cast<int>(rng() % 12);
        for (int k = 0; k < packets; ++k) {
            const uint16_t len = static_cast<uint16_t>(rng() % (sizeof(pkt) + 1));
            for (uint16_t i = 0; i < len; ++i) {
                pkt[i] = static_cast<uint8_t>(rng());
            }
            if (k == 0 && (round & 1) && len >= 8) {
                pkt[0] = CommandIDGetNotificationAttributes;
                pkt[1] = 0x04; pkt[2] = 0x03; pkt[3] = 0x02; pkt[4] = 0x01;
                pkt[5] = NotificationAttributeIDAppIdentifier;
                pkt[7] = static_cast<uint8_t>(pkt[7] & 0x01);   // plausible length
            }
            if (parser.appendData(pkt, len) != AttributeParser::Status::OK) {
                break;
            }
        }
        for (const uint8_t b : g.before) {
            ASSERT_EQ(b, 0x5A) << "round " << round;
        }
        for (const uint8_t b : g.after) {
            ASSERT_EQ(b, 0x5A) << "round " << round;
        }
        for (const AttrInfo &attr : a) {
            if (!attr.strv.empty()) {
                const auto *p = reinterpret_cast<const uint8_t *>(attr.strv.data());
                ASSERT_GE(p, g.work) << "round " << round;
                ASSERT_LE(p + attr.strv.size(), g.work + sizeof(g.work)) << "round " << round;
            }
        }
    }
}
