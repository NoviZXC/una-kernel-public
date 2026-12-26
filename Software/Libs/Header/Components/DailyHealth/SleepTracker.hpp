/**
 ******************************************************************************
 * @file    SleepTracker.hpp
 * @brief   On-watch sleep detection and the morning rest report (experimental).
 *
 *          Pure logic: no OS, no I/O, so it runs in host tests.
 *
 *          A night is laid out on one axis of kSpan minutes, minute 0 being
 *          18:00 of the evening before and the last one 13:59 of the morning.
 *          Each cell is the motion-per-minute byte that MotionDay keeps
 *          (0-60 s in motion, kUnworn, kNoData).
 *
 *          analyzeNight() is a port of the analyser validated on 30 nights
 *          with polysomnography (una_sueno.py): a rest block (10 centred
 *          minutes with <= 60 s of motion, blocks of 30 min or more, gaps
 *          under 60 min merged, the longest kept), then a per-minute
 *          sleep/wake logistic model on the minute and its centred 11/31/61
 *          minute sums. Unworn minutes break the block, minutes without data
 *          do not.
 *
 *          The report is a wellness estimate, not a medical measurement.
 ******************************************************************************
 */

#ifndef COMPONENT_DAILY_HEALTH_SLEEP_TRACKER_HPP
#define COMPONENT_DAILY_HEALTH_SLEEP_TRACKER_HPP

#include <cstddef>
#include <cstdint>

namespace DailyHealth
{
namespace Sleep
{

static constexpr uint16_t kSpan       = 20u * 60u;   ///< 18:00 -> 14:00
static constexpr uint16_t kSpanStart  = 18u * 60u;   ///< minute of day of axis 0
static constexpr uint8_t  kUnworn     = 0xFE;
static constexpr uint8_t  kNoData     = 0xFF;
static constexpr uint16_t kNeedMin    = 480;         ///< sleep need, 8 h
static constexpr uint16_t kMinNightMin = 180;        ///< shorter blocks are not a night

/// Axis minute (0..kSpan-1) of a local minute of day that belongs to the
/// evening (>= 18:00) or the morning (< 14:00). -1 when outside the axis.
int axisOf(uint16_t minuteOfDay, bool evening);

/// Local minute of day of an axis minute.
uint16_t minuteOfDayOf(uint16_t axis);

struct Night
{
    bool     found;
    uint16_t restFrom, restTo;   ///< rest block [from, to)
    uint16_t onset;              ///< first minute asleep
    uint16_t wake;               ///< one past the last minute asleep
    uint16_t asleepMin;
    uint16_t awakeMin;           ///< awake minutes between onset and wake
    uint8_t  wakeups;            ///< awake runs of 5 min or more
};

/**
 * @brief Find the main sleep of @p n axis minutes of @p cells.
 * @param sleepBits optional, kSpan/8 bytes: bit i set = minute i asleep.
 */
void analyzeNight(const uint8_t* cells, uint16_t n, Night& out, uint8_t* sleepBits = nullptr);

/**
 * @brief Has the person got up after the night, so the report can go out?
 *
 * True when the night is long enough, ended at least 15 min ago and, since
 * then, there were 5 or more minutes with motion (up and about); or when it
 * ended an hour ago in any case.
 */
bool isUp(const uint8_t* cells, uint16_t now, const Night& night);

/// One HRV window on the night axis.
struct Window
{
    int16_t  axis;       ///< centre minute on the axis
    uint16_t rmssdX10;   ///< 0 = invalid
    uint8_t  keptPct;
};

static constexpr uint8_t kMinKeptPct  = 80;
static constexpr uint8_t kMinWindows  = 3;

/**
 * @brief Night HRV: median ln(RMSSD) of the valid windows in the first 4 h
 *        after onset (all night if fewer than kMinWindows there).
 * @return false when fewer than kMinWindows valid windows.
 */
bool nightHrv(const Window* w, size_t n, const Night& night,
              float& lnRmssd, uint8_t& used, bool& first4h);

/**
 * @brief Lowest 30-minute mean heart rate while asleep.
 * @param hrAt  heart rate of an axis minute, 0 = none.
 * @return tenths of bpm, 0 when no window has 3 samples.
 */
uint16_t nightHeartRateX10(uint8_t (*hrAt)(void* ctx, uint16_t axis), void* ctx,
                           const Night& night, uint16_t* lowStart = nullptr);

// ---------------------------------------------------------------------------
// Pictures of the night for the report screens
// ---------------------------------------------------------------------------

static constexpr uint8_t kBandBins = 48;   ///< onset..wake in equal slices
static constexpr uint8_t kHrBins   = 24;
static constexpr uint8_t kNoBin    = 0xFF;

/// Band slice: state in the low 2 bits, mean motion (s per minute, 0..60)
/// in the upper 6.
enum BandState : uint8_t { kBandNone = 0, kBandAsleep = 1, kBandAwake = 2, kBandUnworn = 3 };
inline uint8_t bandState(uint8_t b) { return static_cast<uint8_t>(b & 3u); }
inline uint8_t bandMotion(uint8_t b) { return static_cast<uint8_t>(b >> 2); }

/**
 * @brief The night from onset to wake in kBandBins slices: asleep, awake
 *        (in bed) or unworn, by the majority of the slice's minutes, and the
 *        mean motion of its minutes with data.
 * @param sleepBits the bits analyzeNight() wrote for the same cells.
 */
void buildBand(const uint8_t* cells, uint16_t n, const Night& night,
               const uint8_t* sleepBits, uint8_t* band);

/**
 * @brief Heart rate from onset to wake in kHrBins slices (mean of the
 *        minutes with a reading, 0 = none) and the slice holding the middle
 *        of the lowest 30 minutes (@p lowStart from nightHeartRateX10).
 * @return the slice of the lowest 30 minutes, kNoBin when unknown.
 */
uint8_t buildHrBins(uint8_t (*hrAt)(void* ctx, uint16_t axis), void* ctx,
                    const Night& night, uint16_t lowStart, uint8_t* bins);

/// Day of the week of a yyyymmdd key, 0 = Sunday.
uint8_t weekdayOf(uint32_t dateKey);

// ---------------------------------------------------------------------------
// History of nights (DailyHealth/sleep_hist.bin) and the recovery estimate
// ---------------------------------------------------------------------------

struct Record
{
    uint32_t dateKey;      ///< yyyymmdd of the morning
    uint16_t onset;        ///< axis minute
    uint16_t wake;         ///< axis minute
    uint16_t asleepMin;
    int16_t  lnRmssdX1000; ///< kNone when unknown
    uint16_t nightHrX10;   ///< 0 when unknown
    uint8_t  windows;
    uint8_t  score;        ///< 255 when unknown
};
static_assert(sizeof(Record) == 16, "sleep_hist.bin record is 16 bytes");

static constexpr int16_t kNone       = INT16_MIN;
static constexpr uint8_t kNoScore    = 255;
static constexpr size_t  kHistMax    = 60;
static constexpr size_t  kHistBytes  = 8 + kHistMax * sizeof(Record);

/// Days between two yyyymmdd keys (b - a).
int32_t daysBetween(uint32_t a, uint32_t b);

class History
{
public:
    void clear() { mCount = 0; }
    size_t count() const { return mCount; }
    const Record& at(size_t i) const { return mRec[i]; }
    const Record* find(uint32_t dateKey) const;

    /// Insert or replace by date; keeps date order and drops the oldest.
    void upsert(const Record& r);

    /// File image: "USH1", count, 3 pad bytes, records.
    size_t serialize(uint8_t* buf, size_t cap) const;
    bool   deserialize(const uint8_t* buf, size_t n);

private:
    Record mRec[kHistMax]{};
    size_t mCount = 0;
};

struct Recovery
{
    uint8_t score;          ///< kNoScore when HRV and night HR both lack a baseline
    uint8_t hrvScore, hrScore, sleepScore;   ///< kNoScore when missing
    uint8_t baseNights;     ///< nights with HRV before this one (60 days)
    int16_t hrvDeltaPct;    ///< tonight vs baseline mean, % of RMSSD
    uint16_t baseRmssdX10;
    int16_t hrDeltaX10;     ///< tonight minus baseline, tenths of bpm
    uint16_t sleepDebtMin;  ///< last 3 nights
    bool    hrvLow;         ///< below mean - 1 SD or falling 2 days in a row
};

/// Score @p tonight against the nights before it in @p h (port of
/// una_disposicion.py without training load). Weights: HRV 30, night HR
/// 15, sleep 25; a missing part gives its weight to the others.
Recovery score(const History& h, const Record& tonight);

/// Short label for a score: "Ready to push", "Moderate", "Take it easy",
/// "Rest day".
const char* label(uint8_t score);

/**
 * @brief Text of the morning report, plain ASCII for the watch fonts.
 * @param title  e.g. "Sleep 7h 48m"
 * @param sub    e.g. "00:32 - 08:30"
 * @param body   several lines
 */
void formatReport(const Night& night, const Record& tonight, const Recovery& rec,
                  char* title, size_t titleLen, char* sub, size_t subLen,
                  char* body, size_t bodyLen);

} // namespace Sleep
} // namespace DailyHealth

#endif // COMPONENT_DAILY_HEALTH_SLEEP_TRACKER_HPP
