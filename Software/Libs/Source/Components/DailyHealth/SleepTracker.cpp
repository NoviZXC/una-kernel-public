/**
 ******************************************************************************
 * @file    SleepTracker.cpp
 * @brief   On-watch sleep detection and the morning rest report (experimental).
 ******************************************************************************
 */

#include "DailyHealth/SleepTracker.hpp"

#include <cmath>
#include <cstdarg>
#include <cstdio>
#include <cstring>

namespace DailyHealth
{
namespace Sleep
{

namespace
{
// Logistic sleep/wake model, trained on 30 nights with polysomnography
// (Walch et al. 2019, PhysioNet sleep-accel, ODC-By) with the BMI270
// motion detector emulated. Same numbers as una_sueno.py.
constexpr float kIntercept = 6.780339968913669f;
constexpr float kCoef[4]   = {-0.770387058075887f, -0.42284023132244875f,
                              -0.32231303169449493f, -0.5949366154795774f};

// The BMI270 on the wrist reports about twice the motion seconds of the
// emulation the model was trained on: on 3 nights against a reference
// watch, a gain of 0.5 brings total sleep within 10 min (466 vs 459,
// 445 vs 441). Rest threshold and model see scaled seconds.
constexpr float    kGain       = 0.5f;
constexpr uint16_t kRestRawMax = 120;    // 60 scaled seconds in 10 min
// Unworn runs shorter than this inside a night are treated as missing data:
// the worn detector drops out for a few minutes now and then while asleep.
constexpr uint16_t kUnwornBreakMin = 20;
// A rest block shorter than this right before the watch came off is not
// merged into the next one: lying still, awake, then taking the watch off.
// Night 15->16: awake 23:30-00:40, watch off 00:40-01:05, asleep ~01:20.
// Set from one night. On the 8 nights of 8-15 Dec no removal falls before
// 90 min; the false unworn runs mid-sleep of 12->13 follow 3 h blocks.
constexpr uint16_t kBlockBeforeRemovalMin = 90;
// A short unworn run right after strong motion is time awake: got up and
// took the watch off (14->15 at 23:50: 77 s in the 5 min before). False
// unworn runs on the same nights came after 0-19 s.
constexpr uint16_t kMotionBeforeRemoval = 40;

inline uint8_t secOf(uint8_t c) { return c <= 60u ? c : 0u; }
inline bool    validOf(uint8_t c) { return c <= 60u; }

/// Centred window sum, as una_sueno.roll_sum: [i - w/2, i + w - w/2).
class Roller
{
public:
    Roller(const uint8_t* cells, uint16_t n, uint16_t w, bool maskUnworn)
        : mCells(cells), mN(n), mW(w), mH(w / 2u), mMask(maskUnworn) {}

    uint16_t at(uint16_t i)
    {
        const int32_t lo = static_cast<int32_t>(i) - mH;
        const int32_t hi = static_cast<int32_t>(i) + mW - mH;
        const int32_t a = lo < 0 ? 0 : lo;
        const int32_t b = hi > mN ? mN : hi;
        if (!mStarted || i != mLast + 1u) {
            mSum = 0;
            for (int32_t k = a; k < b; ++k) mSum += val(k);
            mA = a; mB = b; mStarted = true;
        } else {
            while (mB < b) mSum += val(mB++);
            while (mA < a) mSum -= val(mA++);
        }
        mLast = i;
        return static_cast<uint16_t>(mSum);
    }

private:
    uint32_t val(int32_t k) const
    {
        const uint8_t c = mCells[k];
        if (mMask && c == kUnworn) return 0;
        return secOf(c);
    }
    const uint8_t* mCells;
    int32_t  mN;
    uint16_t mW, mH;
    bool     mMask;
    bool     mStarted = false;
    uint16_t mLast = 0;
    int32_t  mA = 0, mB = 0;
    uint32_t mSum = 0;
};

inline bool bit(const uint8_t* b, uint16_t i) { return (b[i >> 3] >> (i & 7u)) & 1u; }
inline void setBit(uint8_t* b, uint16_t i, bool v)
{
    if (v) b[i >> 3] |= static_cast<uint8_t>(1u << (i & 7u));
    else   b[i >> 3] &= static_cast<uint8_t>(~(1u << (i & 7u)));
}

uint8_t gBits[kSpan / 8u];
uint8_t gBreak[kSpan / 8u];   ///< unworn minutes that break a night
uint8_t gUp[kSpan / 8u];      ///< short unworn runs that follow motion: awake

inline float clampf(float x, float lo = 0.0f, float hi = 100.0f)
{
    return x < lo ? lo : (x > hi ? hi : x);
}

inline uint8_t round8(float x) { return static_cast<uint8_t>(std::lround(clampf(x))); }

int32_t daysFromCivil(int32_t y, uint32_t m, uint32_t d)
{
    y -= m <= 2;
    const int32_t era = (y >= 0 ? y : y - 399) / 400;
    const uint32_t yoe = static_cast<uint32_t>(y - era * 400);
    const uint32_t doy = (153 * (m + (m > 2 ? -3 : 9)) + 2) / 5 + d - 1;
    const uint32_t doe = yoe * 365 + yoe / 4 - yoe / 100 + doy;
    return era * 146097 + static_cast<int32_t>(doe) - 719468;
}

__attribute__((format(printf, 4, 5)))
void appendf(char* buf, size_t cap, size_t& used, const char* fmt, ...)
{
    if (used + 1 >= cap) return;
    va_list ap;
    va_start(ap, fmt);
    const int k = std::vsnprintf(buf + used, cap - used, fmt, ap);
    va_end(ap);
    if (k > 0) used += static_cast<size_t>(k);
    if (used >= cap) used = cap - 1;
}

int32_t dayNo(uint32_t key)
{
    return daysFromCivil(static_cast<int32_t>(key / 10000u), (key / 100u) % 100u, key % 100u);
}
} // namespace

int axisOf(uint16_t minuteOfDay, bool evening)
{
    if (evening) {
        return minuteOfDay >= kSpanStart ? minuteOfDay - kSpanStart : -1;
    }
    const int a = minuteOfDay + (24u * 60u - kSpanStart);
    return a < kSpan ? a : -1;
}

uint16_t minuteOfDayOf(uint16_t axis)
{
    return static_cast<uint16_t>((axis + kSpanStart) % (24u * 60u));
}

void analyzeNight(const uint8_t* cells, uint16_t n, Night& out, uint8_t* sleepBits)
{
    out = Night{};
    if (cells == nullptr || n == 0) return;
    if (n > kSpan) n = kSpan;
    uint8_t* p = sleepBits != nullptr ? sleepBits : gBits;

    // 0. Unworn runs long enough to mean the watch was off the wrist.
    std::memset(gBreak, 0, sizeof(gBreak));
    std::memset(gUp, 0, sizeof(gUp));
    for (uint16_t k = 0; k < n;) {
        if (cells[k] != kUnworn) { ++k; continue; }
        uint16_t j = k;
        while (j < n && cells[j] == kUnworn) ++j;
        if (j - k >= kUnwornBreakMin) {
            for (uint16_t m = k; m < j; ++m) setBit(gBreak, m, true);
        } else {
            uint16_t before = 0;
            for (uint16_t m = k >= 5u ? k - 5u : 0u; m < k; ++m) before += secOf(cells[m]);
            if (before >= kMotionBeforeRemoval) {
                for (uint16_t m = k; m < j; ++m) setBit(gUp, m, true);
            }
        }
        k = j;
    }
    auto off_ = [](uint16_t k) { return bit(gBreak, k); };
    auto removedIn = [&](int32_t from, int32_t to) {
        for (int32_t m = from; m < to; ++m) if (off_(static_cast<uint16_t>(m))) return true;
        return false;
    };

    // 1. Rest block.
    constexpr uint16_t kMinBlock = 30, kMergeGap = 60;
    Roller r10(cells, n, 10, true);
    int32_t curFrom = -1;                       // merged block being built
    int32_t curTo = -1;
    int32_t bestFrom = -1, bestTo = -1;
    uint16_t i = 0;
    while (i < n) {
        const bool q = r10.at(i) <= kRestRawMax && !off_(i);
        if (!q) { ++i; continue; }
        uint16_t j = i;
        while (j < n && r10.at(j) <= kRestRawMax && !off_(j)) ++j;
        if (j - i >= kMinBlock) {
            const bool join = curFrom >= 0
                && static_cast<int32_t>(i) - curTo < kMergeGap
                && !(curTo - curFrom < kBlockBeforeRemovalMin && removedIn(curTo, i));
            if (join) {
                curTo = j;
            } else {
                if (curFrom >= 0 && curTo - curFrom > bestTo - bestFrom) {
                    bestFrom = curFrom; bestTo = curTo;
                }
                curFrom = i; curTo = j;
            }
        }
        i = j;
    }
    if (curFrom >= 0 && curTo - curFrom > bestTo - bestFrom) {
        bestFrom = curFrom; bestTo = curTo;
    }
    if (bestFrom < 0) return;

    // Trim to minutes with data.
    int32_t a = bestFrom, b = bestTo;
    while (a < b && !validOf(cells[a])) ++a;
    while (b > a && !validOf(cells[b - 1])) --b;
    if (a >= b) return;
    out.restFrom = static_cast<uint16_t>(a);
    out.restTo   = static_cast<uint16_t>(b);

    // 2. Per-minute sleep/wake.
    Roller r11(cells, n, 11, false), r31(cells, n, 31, false), r61(cells, n, 61, false);
    for (uint16_t k = 0; k < n; ++k) {
        const float z = kIntercept
            + kCoef[0] * std::log1p(kGain * secOf(cells[k]))
            + kCoef[1] * std::log1p(kGain * r11.at(k))
            + kCoef[2] * std::log1p(kGain * r31.at(k))
            + kCoef[3] * std::log1p(kGain * r61.at(k));
        setBit(p, k, z > 0.0f);
    }

    // 3. Onset: first minute that opens 10 min with at least 9 asleep, all
    //    with data. Wake: one past the last minute asleep with data.
    uint16_t on = out.restFrom;
    for (uint16_t k = out.restFrom; k < out.restTo; ++k) {
        if (k + 10u > n) break;
        uint8_t s = 0;
        bool allValid = true;
        for (uint16_t m = k; m < k + 10u; ++m) {
            s = static_cast<uint8_t>(s + bit(p, m));
            allValid = allValid && validOf(cells[m]);
        }
        if (s >= 9 && allValid) { on = k; break; }
    }
    uint16_t off = out.restTo;
    for (int32_t k = out.restTo - 1; k >= out.restFrom; --k) {
        if (bit(p, static_cast<uint16_t>(k)) && validOf(cells[k])) {
            off = static_cast<uint16_t>(k + 1);
            break;
        }
    }
    out.onset = on;
    out.wake  = off;
    uint16_t run = 0;
    for (uint16_t k = on; k < off; ++k) {
        const bool v = validOf(cells[k]);
        const bool s = bit(p, k);
        const bool up = (!s && v) || bit(gUp, k);
        if (s && v) ++out.asleepMin;
        if (up) ++out.awakeMin;
        run = up ? static_cast<uint16_t>(run + 1u) : 0u;
        if (run == 5u) ++out.wakeups;
    }
    out.found = true;
}

bool isUp(const uint8_t* cells, uint16_t now, const Night& night)
{
    if (!night.found || night.asleepMin < kMinNightMin || now < night.wake) return false;
    if (now > kSpan) now = kSpan;
    const uint16_t since = static_cast<uint16_t>(now - night.wake);
    if (since < 15u) return false;
    // Walking about, not tossing in bed: some 5 minutes since waking with
    // 150 s of motion or more, and still moving over the last 15 minutes.
    // Restless minutes in bed come one or two at a time (10-40 s each).
    uint32_t total = 0, burst = 0, best = 0;
    for (uint16_t k = night.wake; k < now; ++k) {
        const uint8_t v = secOf(cells[k]);
        total += v;
        burst += v;
        if (k >= night.wake + 5u) burst -= secOf(cells[k - 5u]);
        if (burst > best) best = burst;
    }
    uint32_t last15 = 0;
    for (uint16_t k = static_cast<uint16_t>(now - 15u); k < now; ++k) last15 += secOf(cells[k]);
    if (best >= 150u && last15 >= 240u) return true;
    // Up but calm (desk, breakfast): an hour later with 10 min of motion.
    return since >= 60u && total >= 600u;
}

bool nightHrv(const Window* w, size_t n, const Night& night,
              float& lnRmssd, uint8_t& used, bool& first4h)
{
    static float early[96], all[96];   // worker stack is small
    size_t ne = 0, na = 0;
    for (size_t k = 0; k < n; ++k) {
        const float rm = w[k].rmssdX10 / 10.0f;
        if (w[k].keptPct < kMinKeptPct || rm < 5.0f || rm > 250.0f) continue;
        if (w[k].axis < night.onset || w[k].axis >= night.wake) continue;
        const float ln = std::log(rm);
        if (w[k].axis < night.onset + 240 && ne < 96) early[ne++] = ln;
        if (na < 96) all[na++] = ln;
    }
    float* v = ne >= kMinWindows ? early : all;
    size_t m = ne >= kMinWindows ? ne : na;
    first4h = ne >= kMinWindows;
    used = static_cast<uint8_t>(m);
    if (m < kMinWindows) return false;
    for (size_t x = 1; x < m; ++x) {           // insertion sort, m <= 96
        const float t = v[x];
        size_t y = x;
        while (y > 0 && v[y - 1] > t) { v[y] = v[y - 1]; --y; }
        v[y] = t;
    }
    lnRmssd = (m & 1u) ? v[m / 2] : 0.5f * (v[m / 2 - 1] + v[m / 2]);
    return true;
}

uint16_t nightHeartRateX10(uint8_t (*hrAt)(void* ctx, uint16_t axis), void* ctx,
                           const Night& night, uint16_t* lowStart)
{
    if (lowStart != nullptr) *lowStart = 0xFFFFu;
    if (!night.found || night.wake <= night.onset) return 0;
    const uint16_t len = static_cast<uint16_t>(night.wake - night.onset);
    const uint16_t last = len > 30u ? static_cast<uint16_t>(len - 30u) : 0u;
    float best = -1.0f;
    for (uint16_t s = 0; s <= last; ++s) {
        uint32_t sum = 0;
        uint16_t cnt = 0;
        for (uint16_t k = s; k < s + 30u && k < len; ++k) {
            const uint8_t v = hrAt(ctx, static_cast<uint16_t>(night.onset + k));
            if (v > 0) { sum += v; ++cnt; }
        }
        if (cnt >= 3) {
            const float mu = static_cast<float>(sum) / cnt;
            if (best < 0.0f || mu < best) {
                best = mu;
                if (lowStart != nullptr) *lowStart = static_cast<uint16_t>(night.onset + s);
            }
        }
    }
    return best < 0.0f ? 0u : static_cast<uint16_t>(std::lround(best * 10.0f));
}

void buildBand(const uint8_t* cells, uint16_t n, const Night& night,
               const uint8_t* sleepBits, uint8_t* band)
{
    std::memset(band, 0, kBandBins);
    if (!night.found || night.wake <= night.onset) return;
    const uint32_t len = night.wake - night.onset;
    for (uint32_t b = 0; b < kBandBins; ++b) {
        const uint32_t s = night.onset + len * b / kBandBins;
        uint32_t e = night.onset + len * (b + 1) / kBandBins;
        if (e <= s) e = s + 1;
        uint16_t asleep = 0, awake = 0, unworn = 0, data = 0;
        uint32_t motion = 0;
        for (uint32_t i = s; i < e && i < n; ++i) {
            const uint8_t c = cells[i];
            if (c == kUnworn) { ++unworn; continue; }
            if (c > 60u) continue;
            ++data;
            motion += c;
            if (sleepBits[i >> 3] & (1u << (i & 7u))) ++asleep; else ++awake;
        }
        uint8_t st = kBandNone;
        if (unworn > data) st = kBandUnworn;
        else if (data > 0) st = asleep >= awake ? kBandAsleep : kBandAwake;
        const uint32_t m = data ? (motion + data / 2) / data : 0u;
        band[b] = static_cast<uint8_t>(st | ((m > 60u ? 60u : m) << 2));
    }
}

uint8_t buildHrBins(uint8_t (*hrAt)(void* ctx, uint16_t axis), void* ctx,
                    const Night& night, uint16_t lowStart, uint8_t* bins)
{
    std::memset(bins, 0, kHrBins);
    if (!night.found || night.wake <= night.onset) return kNoBin;
    const uint32_t len = night.wake - night.onset;
    for (uint32_t b = 0; b < kHrBins; ++b) {
        const uint32_t s = night.onset + len * b / kHrBins;
        uint32_t e = night.onset + len * (b + 1) / kHrBins;
        if (e <= s) e = s + 1;
        uint32_t sum = 0, cnt = 0;
        for (uint32_t i = s; i < e; ++i) {
            const uint8_t v = hrAt(ctx, static_cast<uint16_t>(i));
            if (v > 0) { sum += v; ++cnt; }
        }
        bins[b] = cnt ? static_cast<uint8_t>((sum + cnt / 2) / cnt) : 0u;
    }
    if (lowStart == 0xFFFFu || lowStart < night.onset) return kNoBin;
    uint32_t mid = static_cast<uint32_t>(lowStart) + 15u - night.onset;
    if (mid >= len) mid = len - 1;
    return static_cast<uint8_t>(mid * kHrBins / len);
}

uint8_t weekdayOf(uint32_t dateKey)
{
    const int32_t d = dayNo(dateKey) + 4;   // 1970-01-01 was a Thursday
    return static_cast<uint8_t>(((d % 7) + 7) % 7);
}

int32_t daysBetween(uint32_t a, uint32_t b)
{
    return dayNo(b) - dayNo(a);
}

const Record* History::find(uint32_t dateKey) const
{
    for (size_t i = 0; i < mCount; ++i) {
        if (mRec[i].dateKey == dateKey) return &mRec[i];
    }
    return nullptr;
}

void History::upsert(const Record& r)
{
    for (size_t i = 0; i < mCount; ++i) {
        if (mRec[i].dateKey == r.dateKey) { mRec[i] = r; return; }
    }
    if (mCount == kHistMax) {
        std::memmove(&mRec[0], &mRec[1], (kHistMax - 1) * sizeof(Record));
        --mCount;
    }
    size_t pos = mCount;
    while (pos > 0 && mRec[pos - 1].dateKey > r.dateKey) {
        mRec[pos] = mRec[pos - 1];
        --pos;
    }
    mRec[pos] = r;
    ++mCount;
}

size_t History::serialize(uint8_t* buf, size_t cap) const
{
    const size_t need = 8 + mCount * sizeof(Record);
    if (buf == nullptr || cap < need) return 0;
    std::memcpy(buf, "USH1", 4);
    buf[4] = static_cast<uint8_t>(mCount);
    buf[5] = buf[6] = buf[7] = 0;
    std::memcpy(buf + 8, mRec, mCount * sizeof(Record));
    return need;
}

bool History::deserialize(const uint8_t* buf, size_t n)
{
    mCount = 0;
    if (buf == nullptr || n < 8 || std::memcmp(buf, "USH1", 4) != 0) return false;
    size_t c = buf[4];
    if (c > kHistMax || n < 8 + c * sizeof(Record)) return false;
    std::memcpy(mRec, buf + 8, c * sizeof(Record));
    mCount = c;
    return true;
}

Recovery score(const History& h, const Record& t)
{
    Recovery r{};
    r.score = r.hrvScore = r.hrScore = r.sleepScore = kNoScore;

    // Baselines: the 60 days before tonight.
    float lnSum = 0, lnSq = 0, hrSum = 0;
    uint16_t lnN = 0, hrN = 0;
    for (size_t i = 0; i < h.count(); ++i) {
        const Record& x = h.at(i);
        const int32_t d = daysBetween(x.dateKey, t.dateKey);
        if (d <= 0 || d > 60) continue;
        if (x.lnRmssdX1000 != kNone) {
            const float v = x.lnRmssdX1000 / 1000.0f;
            lnSum += v; lnSq += v * v; ++lnN;
        }
        if (x.nightHrX10 != 0) { hrSum += x.nightHrX10 / 10.0f; ++hrN; }
    }
    r.baseNights = static_cast<uint8_t>(lnN);

    int w = 0;
    float acc = 0;
    if (t.lnRmssdX1000 != kNone && lnN >= 3) {
        const float ln = t.lnRmssdX1000 / 1000.0f;
        const float mu = lnSum / lnN;
        float sd = lnN > 1 ? std::sqrt(std::fmax(0.0f, (lnSq - lnN * mu * mu) / (lnN - 1))) : 0.0f;
        const float floorSd = lnN < 14 ? 0.20f : 0.10f;
        if (sd < floorSd) sd = floorSd;
        // Last 7 days including tonight.
        float s7 = ln;
        uint16_t n7 = 1;
        for (size_t i = 0; i < h.count(); ++i) {
            const Record& x = h.at(i);
            const int32_t d = daysBetween(x.dateKey, t.dateKey);
            if (d >= 1 && d <= 6 && x.lnRmssdX1000 != kNone) {
                s7 += x.lnRmssdX1000 / 1000.0f; ++n7;
            }
        }
        const float z  = (ln - mu) / sd;
        const float z7 = n7 >= 3 ? (s7 / n7 - mu) / sd : z;
        float s = clampf(75.0f + 20.0f * (0.5f * z7 + 0.5f * z));
        bool falling = false;
        const Record* p1 = nullptr;
        const Record* p2 = nullptr;
        for (size_t i = 0; i < h.count(); ++i) {
            const int32_t d = daysBetween(h.at(i).dateKey, t.dateKey);
            if (d == 1) p1 = &h.at(i);
            if (d == 2) p2 = &h.at(i);
        }
        if (p1 && p2 && p1->lnRmssdX1000 != kNone && p2->lnRmssdX1000 != kNone) {
            falling = t.lnRmssdX1000 < p1->lnRmssdX1000 && p1->lnRmssdX1000 < p2->lnRmssdX1000;
        }
        if (z < -1.0f || falling) {
            if (s > 45.0f) s = 45.0f;
            r.hrvLow = true;
        }
        r.hrvScore = round8(s);
        acc += 30.0f * r.hrvScore; w += 30;
        r.baseRmssdX10 = static_cast<uint16_t>(std::lround(std::exp(mu) * 10.0f));
        r.hrvDeltaPct = static_cast<int16_t>(std::lround(100.0f * (std::exp(ln) / std::exp(mu) - 1.0f)));
    }
    if (t.nightHrX10 != 0 && hrN >= 3) {
        const float d = t.nightHrX10 / 10.0f - hrSum / hrN;
        r.hrScore = round8(80.0f - 6.0f * d);
        r.hrDeltaX10 = static_cast<int16_t>(std::lround(d * 10.0f));
        acc += 15.0f * r.hrScore; w += 15;
    }
    {
        const float sLast = clampf(100.0f * t.asleepMin / kNeedMin);
        uint32_t debt = t.asleepMin < kNeedMin ? kNeedMin - t.asleepMin : 0;
        for (size_t i = 0; i < h.count(); ++i) {
            const Record& x = h.at(i);
            const int32_t d = daysBetween(x.dateKey, t.dateKey);
            if ((d == 1 || d == 2) && x.asleepMin < kNeedMin) debt += kNeedMin - x.asleepMin;
        }
        r.sleepDebtMin = static_cast<uint16_t>(debt);
        r.sleepScore = round8(0.6f * sLast + 0.4f * clampf(100.0f - 100.0f * debt / kNeedMin));
    }
    if (r.hrvScore == kNoScore && r.hrScore == kNoScore) return r;
    acc += 25.0f * r.sleepScore; w += 25;
    r.score = round8(acc / w);
    // HRV-guided training (Kiviniemi 2007): a low-HRV morning means an easy
    // day whatever the rest says.
    if (r.hrvLow && r.score > 49) r.score = 49;
    return r;
}

const char* label(uint8_t s)
{
    if (s == kNoScore) return "learning";
    if (s >= 75) return "ready to push";
    if (s >= 50) return "moderate";
    if (s >= 25) return "take it easy";
    return "rest day";
}

void formatReport(const Night& night, const Record& t, const Recovery& rec,
                  char* title, size_t titleLen, char* sub, size_t subLen,
                  char* body, size_t bodyLen)
{
    std::snprintf(title, titleLen, "Sleep %uh %02um",
                  static_cast<unsigned>(night.asleepMin / 60u),
                  static_cast<unsigned>(night.asleepMin % 60u));
    const uint16_t a = minuteOfDayOf(night.onset), b = minuteOfDayOf(night.wake);
    std::snprintf(sub, subLen, "%02u:%02u - %02u:%02u", a / 60u, a % 60u, b / 60u, b % 60u);

    size_t used = 0;
    if (bodyLen > 0) body[0] = 0;
#define line(...) appendf(body, bodyLen, used, __VA_ARGS__)
    if (t.lnRmssdX1000 != kNone) {
        const unsigned ms = static_cast<unsigned>(std::lround(std::exp(t.lnRmssdX1000 / 1000.0f)));
        if (rec.hrvScore != kNoScore) {
            line("HRV %u ms (avg %u, %+d%%)\n", ms,
                 static_cast<unsigned>((rec.baseRmssdX10 + 5u) / 10u), static_cast<int>(rec.hrvDeltaPct));
        } else {
            line("HRV %u ms\n", ms);
        }
    } else {
        line("%s", "HRV: too few readings\n");
    }
    if (t.nightHrX10 != 0) {
        const unsigned hr = (t.nightHrX10 + 5u) / 10u;
        if (rec.hrScore != kNoScore) {
            line("Night HR %u bpm (%+d)\n", hr, static_cast<int>(std::lround(rec.hrDeltaX10 / 10.0f)));
        } else {
            line("Night HR %u bpm\n", hr);
        }
    }
    line("Awake %u min, %u wake-ups\n", static_cast<unsigned>(night.awakeMin),
         static_cast<unsigned>(night.wakeups));
    if (rec.score != kNoScore) {
        line("Recovery %u: %s\n", static_cast<unsigned>(rec.score), label(rec.score));
    } else {
        const unsigned have = rec.baseNights < 3 ? rec.baseNights : 3u;
        line("Recovery: learning (%u of 3 nights)\n", have);
    }
    line("%s", "Experimental estimate");
#undef line
}

} // namespace Sleep
} // namespace DailyHealth
