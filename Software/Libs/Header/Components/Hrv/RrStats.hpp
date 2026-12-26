/**
 ******************************************************************************
 * @file    RrStats.hpp
 * @brief   Time-domain HRV statistics over one window of R-R intervals.
 *
 *          Pure by construction: no OS, no FreeRTOS, no I/O, no vendor
 *          code. The R-R intervals come from the optical sensor's HRV
 *          algorithm; this file only cleans them and reduces them to the
 *          numbers the daily record keeps, so it can be unit-tested on
 *          the host.
 ******************************************************************************
 */

#ifndef COMPONENT_HRV_RR_STATS_HPP
#define COMPONENT_HRV_RR_STATS_HPP

#include <cstddef>
#include <cstdint>

namespace Hrv
{

/// Artefact rejection for optical R-R intervals.
struct RrFilterConfig
{
    /// Intervals outside [minRrMs, maxRrMs] are rejected (200..30 bpm).
    float minRrMs = 300.0f;
    float maxRrMs = 2000.0f;
    /// An interval that differs from the running reference by more than
    /// this fraction is rejected as a missed or extra beat.
    float maxRelativeJump = 0.20f;
    /// A window needs at least this many successive accepted pairs to be
    /// reported as valid.
    uint16_t minPairs = 30;
    /// ...and at least this share of its intervals accepted, in percent.
    /// Test build 8: 80, was 60. Over two nights (44 windows checked
    /// against 5-minute reference readings) the windows that kept less
    /// than 80 % read 10 to 29 ms high; from 80 % up the error is the same
    /// as with a stricter cut. The debug trace still logs every window.
    uint8_t minKeptPct = 80;
    /// The reference only follows accepted intervals, so a real change of
    /// rhythm (an arousal, then back to rest) would leave it behind and every
    /// later beat would be rejected. When this many in-range intervals in a
    /// row are rejected by the jump test and agree with each other within
    /// maxRelativeJump, the reference is moved to them. 0 disables it.
    uint8_t relockBeats = 8;
};

/// Result of one HRV window.
struct RrWindowStats
{
    bool     valid;      ///< Enough clean beats to trust the numbers below.
    uint16_t beats;      ///< Intervals received.
    uint16_t kept;       ///< Intervals accepted after artefact rejection.
    uint8_t  keptPct;    ///< kept * 100 / beats.
    uint16_t meanRrMs;   ///< Mean of the accepted intervals.
    uint16_t rmssdX10;   ///< RMSSD in tenths of a millisecond.
    uint16_t sdnnX10;    ///< SDNN in tenths of a millisecond.
};

/**
 * @brief Reduce one window of R-R intervals to time-domain HRV.
 *
 * Each interval is checked against the plausible range and against a
 * running reference (the median of the last accepted intervals). RMSSD
 * only uses pairs of intervals that were both accepted and adjacent in
 * the input, so a rejected beat never produces a fake successive
 * difference.
 */
RrWindowStats computeRrStats(const float* rrMs, size_t count,
                             const RrFilterConfig& cfg = RrFilterConfig{});

/// One HRV window as it is kept in the day's metrics.
struct HrvWindow
{
    uint16_t minuteOfDay;  ///< Local time the window ended, 0..1439.
    uint16_t rmssdX10;     ///< RMSSD, tenths of a ms. 0 = window invalid.
    uint16_t meanRrMs;     ///< Mean R-R of the accepted intervals.
    uint8_t  keptPct;      ///< Share of intervals accepted.
    uint8_t  _pad;         ///< Keeps the layout at 8 bytes; zero.
};

/**
 * @brief Night HRV from the windows of one day: the median RMSSD of the
 *        valid windows that ended in [fromMinute, toMinute).
 *
 * The median, not the mean, so a single window spoiled by movement does
 * not move the night value.
 *
 * @return RMSSD in tenths of a ms, or 0 if fewer than @p minWindows
 *         valid windows fall in the range.
 */
uint16_t nightRmssdX10(const HrvWindow* windows, size_t count,
                       uint16_t fromMinute, uint16_t toMinute,
                       size_t minWindows = 2);

} // namespace Hrv

#endif // COMPONENT_HRV_RR_STATS_HPP
