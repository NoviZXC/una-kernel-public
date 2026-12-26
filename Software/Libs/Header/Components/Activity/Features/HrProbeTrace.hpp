/**
 ******************************************************************************
 * @file    HrProbeTrace.hpp
 * @brief   Diagnostics for the periodic HR probe: what the optical HR
 *          algorithm actually reported during one probe.
 *
 *          The minute HR that DailyHealth stores is the mean of the samples
 *          with trust level >= 2 from the last probe. Some night probes
 *          store about twice the real rate (100-117 bpm next to HRV windows
 *          whose mean R-R says 53-58 bpm). The stored minute value cannot
 *          tell whether the whole probe read double, only its first
 *          samples, or only those of one trust level. This trace can.
 *
 *          Log-only: nothing here feeds back into the tracker or the FSM.
 ******************************************************************************
 */

#ifndef COMPONENT_ACTIVITY_FEATURE_HR_PROBE_TRACE_HPP
#define COMPONENT_ACTIVITY_FEATURE_HR_PROBE_TRACE_HPP

#include <cstddef>
#include <cstdint>
#include <cstdio>

namespace Activity
{
namespace HrProbeTrace
{

/// Trust levels are bucketed 0, 1, 2 and "3 or more".
constexpr size_t  kBuckets     = 4;
/// Trust level from which HrTracker counts a sample (skMinTrustLevel).
constexpr uint8_t kMinTrust    = 2;
/// A probe is "odd" (worth dumping sample by sample) when its mean is
/// at or above this while the probe only runs at rest...
constexpr uint8_t kOddMeanBpm  = 85;
/// ...or when its trusted samples disagree by this much.
constexpr uint8_t kOddSpanBpm  = 12;
/// Samples per "HR seq" line: "255/3 " is 6 characters, the debug line
/// leaves 96 for the text and the prefix takes 7.
constexpr size_t  kSeqPerLine  = 14;

struct Stats
{
    uint8_t n          = 0;     ///< samples seen, zeros included
    uint8_t zeros      = 0;     ///< samples with bpm == 0
    uint8_t cnt[kBuckets]  = {0, 0, 0, 0};  ///< non-zero samples per bucket
    uint8_t mean[kBuckets] = {0, 0, 0, 0};  ///< their mean bpm (rounded)
    uint8_t trusted    = 0;     ///< non-zero samples with tl >= kMinTrust
    uint8_t minBpm     = 0;     ///< over the trusted samples
    uint8_t maxBpm     = 0;
    uint8_t meanBpm    = 0;     ///< over the trusted samples (rounded)
    bool    odd        = false;
};

inline Stats summarize(const uint8_t* bpm, const uint8_t* tl, size_t n)
{
    Stats s;
    if (bpm == nullptr || tl == nullptr) {
        return s;
    }
    if (n > 255u) {
        n = 255u;
    }

    uint32_t sum[kBuckets] = {0, 0, 0, 0};
    uint32_t sumTrusted    = 0;

    for (size_t i = 0; i < n; ++i) {
        ++s.n;
        if (bpm[i] == 0) {
            ++s.zeros;
            continue;
        }
        const size_t b = (tl[i] >= kBuckets - 1u) ? (kBuckets - 1u) : tl[i];
        ++s.cnt[b];
        sum[b] += bpm[i];

        if (tl[i] >= kMinTrust) {
            if (s.trusted == 0 || bpm[i] < s.minBpm) s.minBpm = bpm[i];
            if (s.trusted == 0 || bpm[i] > s.maxBpm) s.maxBpm = bpm[i];
            ++s.trusted;
            sumTrusted += bpm[i];
        }
    }

    for (size_t b = 0; b < kBuckets; ++b) {
        if (s.cnt[b] > 0) {
            s.mean[b] = static_cast<uint8_t>((sum[b] + s.cnt[b] / 2u) / s.cnt[b]);
        }
    }
    if (s.trusted > 0) {
        s.meanBpm = static_cast<uint8_t>((sumTrusted + s.trusted / 2u) / s.trusted);
        s.odd = (s.meanBpm >= kOddMeanBpm) ||
                (static_cast<uint8_t>(s.maxBpm - s.minBpm) >= kOddSpanBpm);
    }
    return s;
}

/// "n 28 z 3 t0 0/0 t1 4/88 t2 9/112 t3 12/57 v 57..117 avg 80"
/// (count/mean per trust bucket, then the trusted range and mean).
/// @return characters written, not counting the terminator.
inline size_t formatSummary(const Stats& s, char* out, size_t cap)
{
    if (out == nullptr || cap == 0) {
        return 0;
    }
    const int k = std::snprintf(out, cap,
            "n %u z %u t0 %u/%u t1 %u/%u t2 %u/%u t3 %u/%u v %u..%u avg %u",
            static_cast<unsigned>(s.n), static_cast<unsigned>(s.zeros),
            static_cast<unsigned>(s.cnt[0]), static_cast<unsigned>(s.mean[0]),
            static_cast<unsigned>(s.cnt[1]), static_cast<unsigned>(s.mean[1]),
            static_cast<unsigned>(s.cnt[2]), static_cast<unsigned>(s.mean[2]),
            static_cast<unsigned>(s.cnt[3]), static_cast<unsigned>(s.mean[3]),
            static_cast<unsigned>(s.minBpm), static_cast<unsigned>(s.maxBpm),
            static_cast<unsigned>(s.meanBpm));
    if (k < 0) {
        out[0] = '\0';
        return 0;
    }
    return (static_cast<size_t>(k) < cap) ? static_cast<size_t>(k) : cap - 1u;
}

/// One line of samples as "bpm/tl", oldest first, starting at @p from.
/// @return index of the first sample NOT written (== n when done).
inline size_t formatSeq(const uint8_t* bpm, const uint8_t* tl, size_t n,
                        size_t from, char* out, size_t cap)
{
    if (out == nullptr || cap == 0) {
        return n;
    }
    out[0] = '\0';
    if (bpm == nullptr || tl == nullptr) {
        return n;
    }

    size_t used = 0;
    size_t i    = from;
    for (size_t k = 0; k < kSeqPerLine && i < n; ++k, ++i) {
        const int w = std::snprintf(out + used, cap - used, "%s%u/%u",
                                    (k == 0) ? "" : " ",
                                    static_cast<unsigned>(bpm[i]),
                                    static_cast<unsigned>(tl[i]));
        if (w < 0 || static_cast<size_t>(w) >= cap - used) {
            out[used] = '\0';   // drop the pair that did not fit
            break;
        }
        used += static_cast<size_t>(w);
    }
    return (i > from) ? i : n;  // never stall the caller's loop
}

} // namespace HrProbeTrace
} // namespace Activity

#endif // COMPONENT_ACTIVITY_FEATURE_HR_PROBE_TRACE_HPP
