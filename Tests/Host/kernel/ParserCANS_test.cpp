// Host unit tests for the Custom Android Notification Service (CANS) data
// parser.

#include <gtest/gtest.h>
#include <utility>
#include <random>
#include <cstring>

#include <algorithm>
#include <cstdint>
#include <string>
#include <string_view>
#include <vector>

#include "Components/External/BLE/Services/CANS/ParserCANS.hpp"

using namespace Ble::CANS;

TEST(ParserCANS, ParseNotificationValid)
{
    // Protocol, ActionID, UID (4 bytes LE = 0x12345678), CategoryID.
    const uint8_t msg[] = {
        kProtocolVersion, ACTION_ID_NOTIFICATION_MODIFIED,
        0x78, 0x56, 0x34, 0x12,
        CATEGORY_ID_MESSAGE
    };

    Notification ns {};
    ASSERT_TRUE(ParseNotification(msg, sizeof(msg), ns));
    EXPECT_EQ(ns.protocol, kProtocolVersion);
    EXPECT_EQ(ns.action, ACTION_ID_NOTIFICATION_MODIFIED);
    EXPECT_EQ(ns.uid, 0x12345678u);
    EXPECT_EQ(ns.category, CATEGORY_ID_MESSAGE);
}

TEST(ParserCANS, ParseNotificationRejectsShortPacket)
{
    Notification ns {};
    EXPECT_FALSE(ParseNotification(nullptr, 7, ns));

    const uint8_t buf[6] = {};
    EXPECT_FALSE(ParseNotification(buf, sizeof(buf), ns));
}

TEST(ParserCANS, AttributeParserAssemblesAcrossChunks)
{
    AttrInfo attrs[] = {
        { ATTRIBUTE_ID_APP_ID, 0, {} },
        { ATTRIBUTE_ID_TITLE, 0, {} },
    };
    uint8_t work[128] {};

    AttributeParser parser;
    parser.init(0x12345678u, attrs, 2, work, sizeof(work));

    // CommandID + UID + [AppId, len=3, "com"] + [Title, len=2, "Hi"].
    const uint8_t resp[] = {
        COMMAND_ID_REQUEST_ATTRIBUTES,
        0x78, 0x56, 0x34, 0x12,
        ATTRIBUTE_ID_APP_ID, 0x03, 0x00, 'c', 'o', 'm',
        ATTRIBUTE_ID_TITLE, 0x02, 0x00, 'H', 'i'
    };

    // Split mid-attribute to exercise streaming reassembly.
    EXPECT_EQ(parser.appendData(resp, 9), AttributeParser::Status::OK);
    EXPECT_EQ(parser.appendData(resp + 9, sizeof(resp) - 9),
            AttributeParser::Status::DONE);

    EXPECT_EQ(attrs[0].strv, std::string_view("com"));
    EXPECT_EQ(attrs[1].strv, std::string_view("Hi"));
}

TEST(ParserCANS, AttributeParserAssemblesIdenticalConsecutiveChunks)
{
    // Repetitive message content ("hahaha...", "!!!", emoji runs) produces
    // byte-identical consecutive BLE chunks whenever the repeat period
    // divides the chunk size. Those are legitimate data: the transport layer
    // must not dedup them (a former response-path CRC filter did, losing the
    // notification deterministically), and the parser must assemble them.
    const uint16_t chunkSize = 20;
    std::string body;
    for (int i = 0; i < 6 * chunkSize / 2; i++) {
        body += "ha";
    }

    AttrInfo attrs[] = { { ATTRIBUTE_ID_MSG, 0, {} } };
    uint8_t work[512] {};

    AttributeParser parser;
    parser.init(0x12345678u, attrs, 1, work, sizeof(work));

    std::vector<uint8_t> resp = {
        COMMAND_ID_REQUEST_ATTRIBUTES, 0x78, 0x56, 0x34, 0x12,
        ATTRIBUTE_ID_MSG,
        static_cast<uint8_t>(body.size() & 0xFF),
        static_cast<uint8_t>(body.size() >> 8)
    };
    resp.insert(resp.end(), body.begin(), body.end());

    AttributeParser::Status status = AttributeParser::Status::ERROR;
    for (size_t off = 0; off < resp.size(); off += chunkSize) {
        uint16_t len = static_cast<uint16_t>(
                std::min<size_t>(chunkSize, resp.size() - off));
        status = parser.appendData(resp.data() + off, len);
        if (off + len < resp.size()) {
            ASSERT_EQ(status, AttributeParser::Status::OK)
                    << "offset " << off;
        }
    }

    EXPECT_EQ(status, AttributeParser::Status::DONE);
    EXPECT_EQ(attrs[0].strv, std::string_view(body));
}

TEST(ParserCANS, AttributeParserDiscardsStaleResponse)
{
    AttrInfo attrs[] = { { ATTRIBUTE_ID_APP_ID, 0, {} } };
    uint8_t work[64] {};

    AttributeParser parser;
    parser.init(0x11111111u, attrs, 1, work, sizeof(work));

    // A late response to a previous request (different UID) must be discarded
    // as stale without failing the in-flight fetch...
    const uint8_t stale[] = {
        COMMAND_ID_REQUEST_ATTRIBUTES, 0x78, 0x56, 0x34, 0x12,
        ATTRIBUTE_ID_APP_ID, 0x01, 0x00, 'x'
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
        COMMAND_ID_REQUEST_ATTRIBUTES, 0x11, 0x11, 0x11, 0x11,
        ATTRIBUTE_ID_APP_ID, 0x03, 0x00, 'c', 'o', 'm'
    };
    EXPECT_EQ(parser.appendData(expected, sizeof(expected)),
            AttributeParser::Status::DONE);
    EXPECT_EQ(attrs[0].strv, std::string_view("com"));
}

TEST(ParserCANS, AttributeParserRejectsDataAfterFinalAttribute)
{
    AttrInfo attrs[] = { { ATTRIBUTE_ID_MSG, 0, {} } };
    uint8_t work[64] {};

    AttributeParser parser;
    parser.init(0x12345678u, attrs, 1, work, sizeof(work));

    const uint8_t resp[] = {
        COMMAND_ID_REQUEST_ATTRIBUTES, 0x78, 0x56, 0x34, 0x12,
        ATTRIBUTE_ID_MSG, 0x04, 0x00, 'B', 'o', 'd', 'y'
    };
    ASSERT_EQ(parser.appendData(resp, sizeof(resp)),
            AttributeParser::Status::DONE);

    // An app-level duplicate of the response delivered before the service
    // thread disarms the parser (the traffic the old response-path CRC
    // filter used to eat) must be rejected — the attribute list is already
    // fully consumed, and parsing on would index past its end.
    EXPECT_EQ(parser.appendData(resp, sizeof(resp)),
            AttributeParser::Status::ERROR);
    EXPECT_EQ(attrs[0].strv, std::string_view("Body"));
}

TEST(ParserCANS, AttributeParserFailsOnErrorResponse)
{
    AttrInfo attrs[] = { { ATTRIBUTE_ID_APP_ID, 0, {} } };
    uint8_t work[64] {};

    AttributeParser parser;
    parser.init(0x11111111u, attrs, 1, work, sizeof(work));

    // A phone-side error response is a single-byte packet: a real failure,
    // not a stale leftover, and must fail the fetch immediately.
    const uint8_t err[] = { ERROR_CODE_UID_NOT_FOUND };
    EXPECT_EQ(parser.appendData(err, sizeof(err)),
            AttributeParser::Status::ERROR);
}

TEST(ParserCANS, AttributeParserDiscardsStaleUtf8ChunkResemblingError)
{
    AttrInfo attrs[] = { { ATTRIBUTE_ID_APP_ID, 0, {} } };
    uint8_t work[64] {};

    AttributeParser parser;
    parser.init(0x11111111u, attrs, 1, work, sizeof(work));

    // A multi-byte chunk of a discarded stale body can start with 0x80..0x82
    // (UTF-8 continuation bytes in Cyrillic/emoji text). That is stale data to
    // drop, not a phone error response (those are single-byte packets) — it
    // must not fail the in-flight fetch.
    const uint8_t staleText[] = { 0x81, 0x80, 'a', 'b', 0x82, 'c' };
    EXPECT_EQ(parser.appendData(staleText, sizeof(staleText)),
            AttributeParser::Status::OK);

    // The expected response still completes normally afterwards.
    const uint8_t expected[] = {
        COMMAND_ID_REQUEST_ATTRIBUTES, 0x11, 0x11, 0x11, 0x11,
        ATTRIBUTE_ID_APP_ID, 0x03, 0x00, 'c', 'o', 'm'
    };
    EXPECT_EQ(parser.appendData(expected, sizeof(expected)),
            AttributeParser::Status::DONE);
    EXPECT_EQ(attrs[0].strv, std::string_view("com"));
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
        COMMAND_ID_REQUEST_ATTRIBUTES,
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

TEST(ParserCANS, WholeNotificationAtEveryPacketSize)
{
    // A WhatsApp message as iOS sends it: direction marks around the
    // sender, accents, an emoji; then the longest body, 2040 bytes.
    const std::vector<std::pair<uint8_t, std::string>> base = {
        {ATTRIBUTE_ID_APP_ID, "net.whatsapp.WhatsApp"},
        {ATTRIBUTE_ID_TITLE, "\xE2\x81\xA8Hans Quiroz\xE2\x81\xA9"},
        {ATTRIBUTE_ID_SUBTITLE, ""},
        {ATTRIBUTE_ID_TIMESTAMP, "20261207T140700"},
        {ATTRIBUTE_ID_POS_ACTION_LABLE, ""},
        {ATTRIBUTE_ID_NEG_ACTION_LABLE, "Clear"},
    };
    std::string body;
    while (body.size() + 13 <= 2040) {
        body += "ma\xC3\xB1" "ana \xF0\x9F\x98\x82 ";   // "mañana " + emoji, 13 bytes
    }
    body.resize(2040, '.');
    const std::vector<std::pair<uint8_t, std::string>> msg = {
        {ATTRIBUTE_ID_MSG, body},
    };

    // BLE packets from the smallest to more than a whole response.
    const size_t chunks[] = {1, 2, 3, 7, 19, 20, 23, 61, 182, 244, 509, 4096};
    for (const size_t chunk : chunks) {
        static uint8_t work[2048];
        std::memset(work, 0xAA, sizeof(work));

        AttrInfo a[] = {
            {ATTRIBUTE_ID_APP_ID, 32, {}}, {ATTRIBUTE_ID_TITLE, 255, {}}, {ATTRIBUTE_ID_SUBTITLE, 255, {}},
            {ATTRIBUTE_ID_TIMESTAMP, 16, {}}, {ATTRIBUTE_ID_POS_ACTION_LABLE, 16, {}}, {ATTRIBUTE_ID_NEG_ACTION_LABLE, 16, {}},
        };
        AttributeParser parser;
        parser.init(0xCAFE0001u, a, 6, work, sizeof(work));
        ASSERT_EQ(Feed(parser, Response(0xCAFE0001u, base), chunk),
                AttributeParser::Status::DONE) << "chunk " << chunk;
        for (size_t i = 0; i < 6; ++i) {
            EXPECT_EQ(a[i].strv, std::string_view(base[i].second)) << "chunk " << chunk << " attr " << i;
        }

        AttrInfo m[] = { {ATTRIBUTE_ID_MSG, sizeof(work) - 8, {}} };
        parser.init(0xCAFE0001u, m, 1, work, sizeof(work));
        ASSERT_EQ(Feed(parser, Response(0xCAFE0001u, msg), chunk),
                AttributeParser::Status::DONE) << "chunk " << chunk;
        EXPECT_EQ(m[0].strv, std::string_view(body)) << "chunk " << chunk;
    }
}

TEST(ParserCANS, AttributeLongerThanTheBufferDoesNotOverrun)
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

    AttrInfo m[] = { {ATTRIBUTE_ID_MSG, sizeof(g.work) - 8, {}} };
    AttributeParser parser;
    parser.init(1, m, 1, g.work, sizeof(g.work));

    const std::vector<uint8_t> resp = Response(1, {{ATTRIBUTE_ID_MSG, std::string(3000, 'x')}});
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

TEST(ParserCANS, RandomPacketsNeverOverrunTheBuffer)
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
            {ATTRIBUTE_ID_APP_ID, 32, {}}, {ATTRIBUTE_ID_TITLE, 255, {}}, {ATTRIBUTE_ID_MSG, 200, {}},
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
                pkt[0] = COMMAND_ID_REQUEST_ATTRIBUTES;
                pkt[1] = 0x04; pkt[2] = 0x03; pkt[3] = 0x02; pkt[4] = 0x01;
                pkt[5] = ATTRIBUTE_ID_APP_ID;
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
