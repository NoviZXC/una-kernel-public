/**
 ******************************************************************************
 * @file    RrStats.cpp
 ******************************************************************************
 */

#include "Hrv/RrStats.hpp"

#include <algorithm>
#include <cmath>

namespace Hrv
{

namespace {

/// Accepted intervals the running reference is the median of.
constexpr size_t kRefLen    = 5;
constexpr size_t kMaxRelock = 16;

float median(float* v, size_t n)
{
    // Insertion sort: n is at most kRefLen.
    for (size_t i = 1; i < n; ++i) {
        const float x = v[i];
        size_t j = i;
        for (; j > 0 && v[j - 1] > x; --j) {
            v[j] = v[j - 1];
        }
        v[j] = x;
    }
    return (n % 2u) ? v[n / 2u] : 0.5f * (v[n / 2u - 1u] + v[n / 2u]);
}

uint16_t toX10(double ms)
{
    const double x = ms * 10.0 + 0.5;
    if (x <= 0.0) {
        return 0;
    }
    return (x >= 65535.0) ? 65535u : static_cast<uint16_t>(x);
}

} // namespace

RrWindowStats computeRrStats(const float* rrMs, size_t count,
                             const RrFilterConfig& cfg)
{
    RrWindowStats out{};
    out.beats = static_cast<uint16_t>(std::min<size_t>(count, UINT16_MAX));
    if (rrMs == nullptr || count == 0) {
        return out;
    }

    float  ref[kRefLen] = {};
    size_t refCount     = 0;
    size_t refHead      = 0;

    // Last in-range intervals rejected by the jump test, oldest first.
    const size_t relock = std::min<size_t>(cfg.relockBeats, kMaxRelock);
    float  rej[kMaxRelock] = {};
    size_t rejCount        = 0;

    double sum        = 0.0;
    double sumSq      = 0.0;
    double sumDiffSq  = 0.0;
    size_t kept       = 0;
    size_t pairs      = 0;
    bool   prevKept   = false;
    float  prev       = 0.0f;

    for (size_t i = 0; i < out.beats; ++i) {
        const float rr = rrMs[i];
        const bool inRange = std::isfinite(rr) && rr >= cfg.minRrMs && rr <= cfg.maxRrMs;
        bool ok = inRange;

        if (ok && refCount > 0) {
            float tmp[kRefLen];
            std::copy(ref, ref + refCount, tmp);
            const float r = median(tmp, refCount);
            ok = std::fabs(rr - r) <= cfg.maxRelativeJump * r;
        }

        if (inRange && !ok && relock > 0) {
            // Rejected by the jump test alone. A run of such intervals that
            // agree with each other is a new rhythm, not a run of artefacts:
            // move the reference to it. The run itself stays rejected.
            if (rejCount == relock) {
                std::copy(rej + 1, rej + relock, rej);
                --rejCount;
            }
            rej[rejCount++] = rr;
            if (rejCount == relock) {
                float tmp[kMaxRelock];
                std::copy(rej, rej + relock, tmp);
                const float m = median(tmp, relock);
                bool agree = true;
                for (size_t k = 0; k < relock; ++k) {
                    agree = agree && std::fabs(rej[k] - m) <= cfg.maxRelativeJump * m;
                }
                if (agree) {
                    const size_t n = std::min(relock, kRefLen);
                    std::copy(rej + (relock - n), rej + relock, ref);
                    refCount = n;
                    refHead  = n % kRefLen;
                    rejCount = 0;
                }
            }
        } else {
            rejCount = 0;
        }

        if (ok) {
            ++kept;
            sum   += rr;
            sumSq += static_cast<double>(rr) * rr;
            if (prevKept) {
                const double d = static_cast<double>(rr) - prev;
                sumDiffSq += d * d;
                ++pairs;
            }
            ref[refHead] = rr;
            refHead      = (refHead + 1u) % kRefLen;
            refCount     = std::min(refCount + 1u, kRefLen);
        }

        prevKept = ok;
        prev     = rr;
    }

    out.kept    = static_cast<uint16_t>(kept);
    out.keptPct = static_cast<uint8_t>((kept * 100u) / out.beats);
    if (kept == 0) {
        return out;
    }

    const double mean = sum / static_cast<double>(kept);
    const double var  = std::max(0.0, sumSq / static_cast<double>(kept) - mean * mean);
    out.meanRrMs = static_cast<uint16_t>(mean + 0.5);
    out.sdnnX10  = toX10(std::sqrt(var));
    if (pairs > 0) {
        out.rmssdX10 = toX10(std::sqrt(sumDiffSq / static_cast<double>(pairs)));
    }

    out.valid = (pairs >= cfg.minPairs) && (out.keptPct >= cfg.minKeptPct);
    return out;
}

uint16_t nightRmssdX10(const HrvWindow* windows, size_t count,
                       uint16_t fromMinute, uint16_t toMinute,
                       size_t minWindows)
{
    constexpr size_t kMax = 64;
    uint16_t vals[kMax];
    size_t   n = 0;

    for (size_t i = 0; windows != nullptr && i < count && n < kMax; ++i) {
        const HrvWindow& w = windows[i];
        if (w.rmssdX10 == 0) {
            continue;
        }
        if (w.minuteOfDay < fromMinute || w.minuteOfDay >= toMinute) {
            continue;
        }
        vals[n++] = w.rmssdX10;
    }

    if (n == 0 || n < minWindows) {
        return 0;
    }

    std::sort(vals, vals + n);
    if (n % 2u) {
        return vals[n / 2u];
    }
    return static_cast<uint16_t>((static_cast<uint32_t>(vals[n / 2u - 1u]) + vals[n / 2u] + 1u) / 2u);
}

} // namespace Hrv
