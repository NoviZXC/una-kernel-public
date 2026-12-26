/**
 * @file HrProbeTrace_test.cpp
 * @brief The summary and sample lines the HR probe writes to the debug log.
 *
 * Some night probes store about twice the real heart rate. The trace has to
 * show, from the log alone, which samples carried the double value and with
 * which trust level, without ever overrunning the 96-character debug line.
 */

#include <gtest/gtest.h>

#include "Activity/Features/HrProbeTrace.hpp"

#include <cstdint>
#include <cstring>
#include <string>

namespace {

using namespace Activity::HrProbeTrace;

TEST(HrProbeTrace, EmptyProbeIsAllZeros)
{
    const Stats s = summarize(nullptr, nullptr, 0);
    EXPECT_EQ(s.n, 0);
    EXPECT_EQ(s.trusted, 0);
    EXPECT_FALSE(s.odd);

    const uint8_t bpm[1] = {60};
    EXPECT_EQ(summarize(bpm, nullptr, 1).n, 0);
}

TEST(HrProbeTrace, CleanProbeIsNotOdd)
{
    const uint8_t bpm[] = {0, 0, 58, 57, 57, 56, 57};
    const uint8_t tl[]  = {0, 0, 1,  2,  3,  3,  3};
    const Stats s = summarize(bpm, tl, 7);

    EXPECT_EQ(s.n, 7);
    EXPECT_EQ(s.zeros, 2);
    EXPECT_EQ(s.cnt[0], 0);
    EXPECT_EQ(s.cnt[1], 1);  EXPECT_EQ(s.mean[1], 58);
    EXPECT_EQ(s.cnt[2], 1);  EXPECT_EQ(s.mean[2], 57);
    EXPECT_EQ(s.cnt[3], 3);  EXPECT_EQ(s.mean[3], 57);
    EXPECT_EQ(s.trusted, 4);
    EXPECT_EQ(s.minBpm, 56);
    EXPECT_EQ(s.maxBpm, 57);
    EXPECT_EQ(s.meanBpm, 57);
    EXPECT_FALSE(s.odd);
}

TEST(HrProbeTrace, DoubledProbeIsOddByItsMean)
{
    // The whole probe reads the second harmonic: consistent, but too high
    // for a probe that only runs at rest.
    const uint8_t bpm[] = {112, 113, 113, 114};
    const uint8_t tl[]  = {2,   2,   3,   3};
    const Stats s = summarize(bpm, tl, 4);
    EXPECT_EQ(s.meanBpm, 113);
    EXPECT_TRUE(s.odd);
}

TEST(HrProbeTrace, MixedProbeIsOddByItsSpan)
{
    // Starts doubled, then settles: the mean (79) hides it, the span does not.
    const uint8_t bpm[] = {110, 112, 57, 57, 57, 58};
    const uint8_t tl[]  = {2,   2,   3,  3,  3,  3};
    const Stats s = summarize(bpm, tl, 6);
    EXPECT_LT(s.meanBpm, kOddMeanBpm);
    EXPECT_EQ(s.minBpm, 57);
    EXPECT_EQ(s.maxBpm, 112);
    EXPECT_EQ(s.cnt[2], 2);  EXPECT_EQ(s.mean[2], 111);
    EXPECT_EQ(s.cnt[3], 4);  EXPECT_EQ(s.mean[3], 57);
    EXPECT_TRUE(s.odd);
}

TEST(HrProbeTrace, UntrustedSamplesDoNotMakeAProbeOdd)
{
    // HrTracker ignores tl < 2, so a wild low-trust value never reaches the
    // stored minute; it must not flag the probe either.
    const uint8_t bpm[] = {140, 58, 57};
    const uint8_t tl[]  = {1,   3,  3};
    const Stats s = summarize(bpm, tl, 3);
    EXPECT_EQ(s.trusted, 2);
    EXPECT_EQ(s.maxBpm, 58);
    EXPECT_FALSE(s.odd);
    EXPECT_EQ(s.cnt[1], 1);  EXPECT_EQ(s.mean[1], 140);
}

TEST(HrProbeTrace, TrustLevelsAboveThreeShareTheLastBucket)
{
    const uint8_t bpm[] = {60, 62};
    const uint8_t tl[]  = {3,  9};
    const Stats s = summarize(bpm, tl, 2);
    EXPECT_EQ(s.cnt[3], 2);
    EXPECT_EQ(s.mean[3], 61);
}

TEST(HrProbeTrace, SummaryLineReadsBack)
{
    const uint8_t bpm[] = {0, 110, 112, 57, 57, 57, 58};
    const uint8_t tl[]  = {0, 2,   2,   3,  3,  3,  3};
    const Stats s = summarize(bpm, tl, 7);
    char line[96];
    const size_t len = formatSummary(s, line, sizeof(line));
    EXPECT_STREQ(line, "n 7 z 1 t0 0/0 t1 0/0 t2 2/111 t3 4/57 v 57..112 avg 75");
    EXPECT_EQ(len, std::strlen(line));
}

TEST(HrProbeTrace, WorstCaseSummaryFitsTheDebugLine)
{
    // "HR smp " (7) + the summary has to fit the 96 characters a debug line
    // leaves after its timestamp.
    uint8_t bpm[255];
    uint8_t tl[255];
    for (size_t i = 0; i < 255; ++i) {
        bpm[i] = static_cast<uint8_t>(i % 2 ? 255 : 200);
        tl[i]  = static_cast<uint8_t>(i % 4);
    }
    const Stats s = summarize(bpm, tl, 255);
    char line[96];
    const size_t len = formatSummary(s, line, sizeof(line));
    EXPECT_LE(len + 7u, 96u);
    EXPECT_EQ(len, std::strlen(line));
}

TEST(HrProbeTrace, SummaryIsTruncatedSafely)
{
    const uint8_t bpm[] = {60};
    const uint8_t tl[]  = {3};
    const Stats s = summarize(bpm, tl, 1);
    char tiny[8];
    std::memset(tiny, 'x', sizeof(tiny));
    const size_t len = formatSummary(s, tiny, sizeof(tiny));
    EXPECT_EQ(len, 7u);
    EXPECT_EQ(tiny[7], '\0');
    EXPECT_EQ(formatSummary(s, nullptr, 8), 0u);
    EXPECT_EQ(formatSummary(s, tiny, 0), 0u);
}

TEST(HrProbeTrace, SequenceSplitsIntoLinesAndCoversEverySample)
{
    uint8_t bpm[64];
    uint8_t tl[64];
    for (size_t i = 0; i < 64; ++i) {
        bpm[i] = 255;       // widest value
        tl[i]  = 3;
    }

    std::string all;
    size_t lines = 0;
    for (size_t i = 0; i < 64; ) {
        char line[96];
        const size_t next = formatSeq(bpm, tl, 64, i, line, sizeof(line));
        ASSERT_GT(next, i);                         // always advances
        EXPECT_LE(std::strlen(line) + 7u, 96u);     // "HR seq " + line
        EXPECT_LE(next - i, kSeqPerLine);
        all += line;
        all += ' ';
        i = next;
        ++lines;
    }
    EXPECT_EQ(lines, 5u);                           // 14 + 14 + 14 + 14 + 8

    size_t pairs = 0;
    for (size_t pos = all.find("255/3"); pos != std::string::npos;
         pos = all.find("255/3", pos + 1)) {
        ++pairs;
    }
    EXPECT_EQ(pairs, 64u);
}

TEST(HrProbeTrace, SequenceLineReadsBack)
{
    const uint8_t bpm[] = {0, 112, 57};
    const uint8_t tl[]  = {0, 2,   3};
    char line[96];
    EXPECT_EQ(formatSeq(bpm, tl, 3, 0, line, sizeof(line)), 3u);
    EXPECT_STREQ(line, "0/0 112/2 57/3");
    EXPECT_EQ(formatSeq(bpm, tl, 3, 1, line, sizeof(line)), 3u);
    EXPECT_STREQ(line, "112/2 57/3");
}

TEST(HrProbeTrace, SequenceNeverStallsOnATinyBuffer)
{
    const uint8_t bpm[] = {112, 57, 60};
    const uint8_t tl[]  = {2,   3,  3};

    char tiny[4];           // not even one pair fits
    EXPECT_EQ(formatSeq(bpm, tl, 3, 0, tiny, sizeof(tiny)), 3u);
    EXPECT_STREQ(tiny, "");

    char small[8];          // "112/2" fits, " 57/3" does not
    EXPECT_EQ(formatSeq(bpm, tl, 3, 0, small, sizeof(small)), 1u);
    EXPECT_STREQ(small, "112/2");

    EXPECT_EQ(formatSeq(bpm, tl, 3, 0, nullptr, 8), 3u);
    EXPECT_EQ(formatSeq(nullptr, tl, 3, 0, small, sizeof(small)), 3u);
    EXPECT_EQ(formatSeq(bpm, tl, 3, 3, small, sizeof(small)), 3u);  // nothing left
}

} // namespace
