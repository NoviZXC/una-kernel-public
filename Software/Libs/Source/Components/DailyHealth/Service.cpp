/**
 ******************************************************************************
 * @file    Service.cpp
 * @brief   Daily Health Service implementation.
 *
 *          See Service.hpp for the threading model and the RPC-slot
 *          rationale.
 ******************************************************************************
 */

#include "System.hpp"
#include "Hrv/DebugLog.hpp"
#include "DailyHealth/Service.hpp"

#define LOG_MODULE_PRX      "DH.Service"
#define LOG_MODULE_LEVEL    LOG_LEVEL_INFO
#include "Logger.h"

#include <cmath>
#include <cstring>

#include "ScopeGuard.hpp"

namespace DailyHealth
{

namespace {

constexpr uint32_t kRpcDoneFlag = (1u << 0);

} // namespace

// ============================================================================
// Construction
// ============================================================================

Service::Service(IClock&                        clock,
                 Activity::IActivityDataSource& source,
                 IDailyStorage&                 storage,
                 uint32_t                       flushPeriodMs)
    : mClock(clock)
    , mSource(source)
    , mStorage(storage)
    , mFlushPeriodMs(flushPeriodMs)
{
    mDataMutex.init(LOG_MODULE_PRX);
    mRpcMutex.init(LOG_MODULE_PRX);
    mRpcDone.init(LOG_MODULE_PRX);
    mCmdQueue.init(LOG_MODULE_PRX);

    mMinuteTimer.init(LOG_MODULE_PRX, this, &Service::minuteTimerCallback,
                      /*periodic*/ false, this);
    mFlushTimer.init(LOG_MODULE_PRX, this, &Service::flushTimerCallback,
                     /*periodic*/ true, this);
}

Service::~Service()
{
    deinit();
}

bool Service::init()
{
    return mThread.init("DHService", this, &Service::thread,
                        osPriorityNormal, 5000);
}

bool Service::deinit()
{
    if (!mThread.isInitialized()) {
        return true;
    }

    mThread.deinit();

    // Wake any RPC caller still waiting - the worker is gone and will
    // not signal them itself.
    mRpcDone.set(kRpcDoneFlag);
    return true;
}

bool Service::isInitialized() const
{
    return mThread.isInitialized();
}

void Service::attachCallback(Callback* cb)
{
    mObserver.add(cb);
}

void Service::detachCallback(Callback* cb)
{
    mObserver.del(cb);
}

// ============================================================================
// Public API
// ============================================================================

DailyRecord Service::getCurrentRecord()
{
    OS::MutexCS cs(mDataMutex);
    return composeRecordLocked();
}

DailyRecord Service::getStoredRecord(std::tm date)
{
    if (!isInitialized()) {
        LOG_WARNING("getStoredRecord: DH not initialized\n");
        return DailyRecord{};
    }

    // Today goes straight from RAM on the caller's stack - same fast
    // path that getStoredHrSeries uses, and equivalent to a direct
    // getCurrentRecord() call. Saves an RPC round-trip when the BLE
    // app polls "today" via the storage-style getter.
    const DailyDate wantDate = DailyDate::fromTm(date);
    {
        OS::MutexCS cs(mDataMutex);
        if (mLedger.date().sameDay(wantDate)) {
            return composeRecordLocked();
        }
    }

    OS::MutexCS rpcLock(mRpcMutex);

    mRpc.kind = RpcKind::GET_STORED;
    mRpc.payload.getStored.date   = date;
    mRpc.payload.getStored.result = DailyRecord{};

    mRpcDone.clear(kRpcDoneFlag);

    if (!postCmd(Cmd::Id::RPC)) {
        LOG_ERROR("getStoredRecord: queue push failed\n");
        return DailyRecord{};
    }

    // Wait until the worker fills the result. No timeout: the worker is
    // bounded, and the RPC mutex serialises callers. deinit() signals
    // the flag if the worker is being torn down.
    mRpcDone.wait(kRpcDoneFlag);

    return mRpc.payload.getStored.result;
}

void Service::getCurrentHrSeries(DailyHrMatrix& out)
{
    OS::MutexCS cs(mDataMutex);
    std::memcpy(out.cells, mLedger.metrics().hrPerMinute, sizeof(out.cells));
}

uint8_t Service::getHrvWindows(bool previousDay, Hrv::HrvWindow* out, uint8_t max,
                               DailyDate& dateOut)
{
    OS::MutexCS cs(mDataMutex);
    const Hrv::HrvWindow* src = previousDay ? mPrevHrv : mLedger.metrics().hrvWindows;
    uint8_t n = previousDay ? mPrevHrvCount : mLedger.metrics().hrvWindowCount;
    dateOut = previousDay ? mPrevHrvDate : mLedger.date();
    if (out == nullptr) {
        return 0;
    }
    if (n > max) {
        n = max;
    }
    std::memcpy(out, src, n * sizeof(Hrv::HrvWindow));
    return n;
}

void Service::keepPrevHrv()
{
    OS::MutexCS cs(mDataMutex);
    const DailyMetrics& f = mLedger.finishedMetrics();
    uint8_t n = f.hrvWindowCount;
    if (n > DailyMetrics::kMaxHrvWindows) {
        n = DailyMetrics::kMaxHrvWindows;
    }
    std::memcpy(mPrevHrv, f.hrvWindows, n * sizeof(Hrv::HrvWindow));
    mPrevHrvCount = n;
    mPrevHrvDate  = DailyDate::fromTm(mLedger.finishedTm());
}

void Service::getStoredHrSeries(std::tm date, DailyHrMatrix& out)
{
    if (!isInitialized()) {
        LOG_WARNING("getStoredHrSeries: DH not initialized\n");
        out = DailyHrMatrix{};
        return;
    }

    const DailyDate wantDate = DailyDate::fromTm(date);

    // Fast paths on the caller's stack: today goes straight from RAM,
    // and a cached past day is a single 1.4 KB memcpy. Both avoid the
    // RPC trip entirely - critical when BLE reads a day in 24 hourly
    // chunks for one calendar date.
    {
        OS::MutexCS cs(mDataMutex);
        if (mLedger.date().sameDay(wantDate)) {
            std::memcpy(out.cells, mLedger.metrics().hrPerMinute,
                        sizeof(out.cells));
            return;
        }
        if (mHrCacheValid && mHrCacheDate.sameDay(wantDate)) {
            std::memcpy(out.cells, mHrCache.cells, sizeof(out.cells));
            return;
        }
    }

    // Cache miss for a past day - go to the worker for the file load.
    OS::MutexCS rpcLock(mRpcMutex);

    mRpc.kind                     = RpcKind::GET_STORED_HR;
    mRpc.payload.getStoredHr.date = date;

    mRpcDone.clear(kRpcDoneFlag);

    if (!postCmd(Cmd::Id::RPC)) {
        LOG_ERROR("getStoredHrSeries: queue push failed\n");
        out = DailyHrMatrix{};
        return;
    }

    mRpcDone.wait(kRpcDoneFlag);

    // Worker wrote into mHrCache (or marked it invalid on FS error).
    OS::MutexCS cs(mDataMutex);
    if (mHrCacheValid && mHrCacheDate.sameDay(wantDate)) {
        std::memcpy(out.cells, mHrCache.cells, sizeof(out.cells));
    } else {
        out = DailyHrMatrix{};
    }
}

void Service::getStoredHrSeries(std::tm date, uint8_t (&out)[60])
{
    if (!isInitialized()) {
        LOG_WARNING("getStoredHrSeries: DH not initialized\n");
        std::memset(out, 0, sizeof(out));
        return;
    }

    const int hour = date.tm_hour;
    if (hour < 0 || hour >= 24) {
        std::memset(out, 0, sizeof(out));
        return;
    }

    const DailyDate wantDate = DailyDate::fromTm(date);

    // Same cache path as the matrix overload, but only the requested
    // hour-row gets copied out. Lets BLE stream a day in 24 60-byte
    // chunks without keeping a 1.4 KB matrix on its own stack.
    {
        OS::MutexCS cs(mDataMutex);
        if (mLedger.date().sameDay(wantDate)) {
            std::memcpy(out, mLedger.metrics().hrPerMinute[hour], sizeof(out));
            return;
        }
        if (mHrCacheValid && mHrCacheDate.sameDay(wantDate)) {
            std::memcpy(out, mHrCache.cells[hour], sizeof(out));
            return;
        }
    }

    OS::MutexCS rpcLock(mRpcMutex);

    mRpc.kind                     = RpcKind::GET_STORED_HR;
    mRpc.payload.getStoredHr.date = date;

    mRpcDone.clear(kRpcDoneFlag);

    if (!postCmd(Cmd::Id::RPC)) {
        LOG_ERROR("getStoredHrSeries: queue push failed\n");
        std::memset(out, 0, sizeof(out));
        return;
    }

    mRpcDone.wait(kRpcDoneFlag);

    OS::MutexCS cs(mDataMutex);
    if (mHrCacheValid && mHrCacheDate.sameDay(wantDate)) {
        std::memcpy(out, mHrCache.cells[hour], sizeof(out));
    } else {
        std::memset(out, 0, sizeof(out));
    }
}

void Service::notifyMsdMode(bool active)
{
    if (!isInitialized()) {
        LOG_WARNING("notifyMsdMode: DH not initialized\n");
        return;
    }

    OS::MutexCS rpcLock(mRpcMutex);

    mRpc.kind = RpcKind::MSD;
    mRpc.payload.msd.active = active;

    mRpcDone.clear(kRpcDoneFlag);

    if (!postCmd(Cmd::Id::RPC)) {
        LOG_ERROR("notifyMsdMode: queue push failed\n");
        return;
    }

    // Block until storage is in the requested state.
    mRpcDone.wait(kRpcDoneFlag);
}

void Service::flush()
{
    if (!isInitialized()) {
        LOG_WARNING("flush: DH not initialized\n");
        return;
    }

    OS::MutexCS rpcLock(mRpcMutex);

    mRpc.kind = RpcKind::FLUSH;

    mRpcDone.clear(kRpcDoneFlag);

    if (!postCmd(Cmd::Id::RPC)) {
        LOG_ERROR("flush: queue push failed\n");
        return;
    }

    // Block until the worker has persisted the in-progress metrics.
    mRpcDone.wait(kRpcDoneFlag);
}

void Service::resetAll()
{
    if (!isInitialized()) {
        LOG_WARNING("resetAll: DH not initialized\n");
        return;
    }

    OS::MutexCS rpcLock(mRpcMutex);

    mRpc.kind = RpcKind::RESET_ALL;

    mRpcDone.clear(kRpcDoneFlag);

    if (!postCmd(Cmd::Id::RPC)) {
        LOG_ERROR("resetAll: queue push failed\n");
        return;
    }

    // Block until the worker has erased all state and re-anchored the
    // delta baseline - callers rely on a clean slate on return.
    mRpcDone.wait(kRpcDoneFlag);
}

// ============================================================================
// Worker task
// ============================================================================

void Service::thread()
{
    bootRestore();
    mThread.setInitialized();

    OS::CancellableGuard guard(&mThread, &mCmdQueue);

    armMinuteTimer();
    mFlushTimer.start(mFlushPeriodMs);

    // Fire the first tick immediately instead of waiting up to a full
    // minute for the timer boundary. It credits the boot-to-now delta
    // and, crucially, notifies subscribers so the daily sink sensors
    // publish today's restored values straight away rather than sitting
    // empty until the first periodic tick.
    postCmd(Cmd::Id::MINUTE_TICK);

    LOG_INFO("Initialized\n");

    while (!mThread.shouldStop()) {
        Cmd cmd{};
        mCmdQueue.pop(cmd);

        if (mThread.shouldStop()) {
            break;
        }

        switch (cmd.id) {
            case Cmd::Id::MINUTE_TICK:  handleMinuteTick(); break;
            case Cmd::Id::FLUSH_TICK:   handleFlush();      break;
            case Cmd::Id::RPC:          handleRpc();        break;
            case Cmd::Id::NONE:         break;
        }
    }

    // Best-effort save before tearing down. The data source has
    // its own lifecycle (owned by Activity::Service), nothing for
    // us to deinit on it.
    handleFlush();
    LOG_INFO("Deinitialized\n");
}

void Service::minuteTimerCallback(void* /*arg*/)
{
    // Re-arm to the next minute boundary, then post the tick.
    armMinuteTimer();
    postCmd(Cmd::Id::MINUTE_TICK);
}

void Service::flushTimerCallback(void* /*arg*/)
{
    // Periodic timer - no re-arm needed.
    postCmd(Cmd::Id::FLUSH_TICK);
}

void Service::armMinuteTimer()
{
    const std::tm now = mClock.now();
    const uint32_t toNextMinMs =
        (60u - static_cast<uint32_t>(now.tm_sec)) * 1000u;
    mMinuteTimer.start(toNextMinMs);
}

bool Service::postCmd(Cmd::Id id)
{
    Cmd cmd{};
    cmd.id = id;
    return mCmdQueue.push(cmd, 100);
}

// ============================================================================
// Boot restore
// ============================================================================

std::tm Service::readClock(bool& valid) const
{
    // Checked on both sides of the read: see IClock::isValid().
    const bool    before = mClock.isValid();
    const std::tm now    = mClock.now();
    valid = before && mClock.isValid();
    return now;
}

void Service::bootRestore()
{
    Hrv::dbg("Boot: HRV+sleep+notif+glances test build 18 on 1.9.0, reset %s",
             DRV_SYSTEM_RESET_TO_STR(Driver::System::GetResetReason()));
    bool            clockValid = false;
    const DailyDate today      = DailyDate::fromTm(readClock(clockValid));

    // Load into the scratch member, not a stack local: DailyMetrics is
    // ~1.5 KB and FatFS' f_stat() inside loadCurrent() pulls another
    // few hundred bytes of frame; together they overflowed the 4 KB
    // worker stack and HardFaulted on first boot.
    mScratchMetrics = DailyMetrics{};
    std::tm restoredTm{};
    const bool hadRecovery = mStorage.loadCurrent(mScratchMetrics, restoredTm);

    DailyLedger::RestoreOutcome ro{};
    {
        OS::MutexCS cs(mDataMutex);
        ro = mLedger.bootRestore(today, hadRecovery,
                                 mScratchMetrics, restoredTm, clockValid);
    }

    if (ro.archiveStale) {
        // Recovery belonged to an earlier day - finalise it as a JSON
        // archive entry. finishedMetrics() is worker-private; reading
        // it outside the lock is safe.
        std::memcpy(mScratchHr.cells, mLedger.finishedMetrics().hrPerMinute,
                    sizeof(mScratchHr.cells));
        mStorage.saveRecord(mLedger.finishedTm(), mLedger.finishedRecord(),
                            mScratchHr,
                            mLedger.finishedMetrics().hrvWindows,
                            mLedger.finishedMetrics().hrvWindowCount);
        mStorage.eraseCurrent();
        keepPrevHrv();
        mSleepYesterdayHrKey = 0;   // mScratchHr now holds the archived day
        LOG_INFO("Finalised stale recovery as archive\n");
    } else if (!mLedger.dateKnown()) {
        LOG_INFO("Clock not set - holding the day until it is\n");
    } else if (hadRecovery) {
        LOG_DEBUG("Recovered metrics for today\n");
    }

    // No echoToProvider step: sensors are monotonic from boot,
    // there is nothing for us to write back. UI / BLE consumers
    // that want today's view subscribe to the DAILY_* sensors,
    // which receive their values via the DH::Callback channel.
}

// ============================================================================
// Minute tick / flush
// ============================================================================

void Service::handleMinuteTick()
{
    // Test build: copy the HRV trace every minute to DailyHealth/hrv_debug.txt.
    {
        // Lines that could not be written (USB drive open: storage is
        // read-only) are kept and written with the next ones.
        static char   trace[8192];
        static size_t pending = 0;
        const size_t n = Hrv::dbgDrain(trace + pending, sizeof(trace) - pending);
        const size_t total = pending + n;
        if (total > 0) {
            pending = mStorage.appendHrvDebug(trace, total) ? 0 : total;
        }
    }

    bool          clockValid = false;
    const std::tm now        = readClock(clockValid);

    // Sample cumulative-from-boot readings from Activity. Each is
    // monotonic within one boot (Activity never resets); the ledger
    // turns them into non-negative per-minute deltas.
    DailyLedger::Snapshot snap{};
    snap.steps           = mSource.stepsSinceBoot();
    mSource.floorsSinceBoot(snap.floorsUp, snap.floorsDown);
    snap.activityMinutes = mSource.activityMinutesSinceBoot();
    snap.avgHr           = mSource.currentAvgHr();
    snap.hrvWindows      = mSource.hrvWindowsSinceBoot(snap.lastHrv);

    DailyLedger::TickOutcome out{};
    {
        OS::MutexCS cs(mDataMutex);
        out = mLedger.onMinuteTick(now, snap, clockValid);
    }

    tickMotionDay(clockValid, now);

    // The HR-metrics sensor (Sensor::HeartRateMetricsDaily) and the daily
    // sink sensors receive AHR / RHR / steps / floors through this
    // same DH::Callback channel as the Backend.
    LOG_DEBUG("Steps: %u, Floors Up/Down: %u/%u, Activity %u, AHR: %u, RHR %u\n",
            out.publish.steps, out.publish.floorsUp, out.publish.floorsDown,
            out.publish.activityMinutes,
             out.publish.averageHeartRate, out.publish.restingHeartRate);
    mObserver.notify(&Callback::onDailyValuesChange, out.publish);

    if (out.dayRolled) {
        // The ledger has already closed the finishing day (crossing-
        // minute delta included) and opened a fresh one. We only need
        // to persist the day it handed back. finishedMetrics() is
        // worker-private, so reading it outside the lock is safe.
        std::memcpy(mScratchHr.cells, mLedger.finishedMetrics().hrPerMinute,
                    sizeof(mScratchHr.cells));
        mStorage.saveRecord(mLedger.finishedTm(), mLedger.finishedRecord(),
                            mScratchHr,
                            mLedger.finishedMetrics().hrvWindows,
                            mLedger.finishedMetrics().hrvWindowCount);
        mStorage.eraseCurrent();
        keepPrevHrv();
        mSleepYesterdayHrKey = 0;   // mScratchHr now holds the archived day

        LOG_INFO("Day rollover - archived previous day\n");
    }

    tickSleep(clockValid, now);
}

namespace {
uint32_t dateKeyOf(const std::tm& t)
{
    return static_cast<uint32_t>(t.tm_year + 1900) * 10000u +
           static_cast<uint32_t>(t.tm_mon + 1) * 100u +
           static_cast<uint32_t>(t.tm_mday);
}
/// Load buffer for a motion day read back from storage (worker-only).
uint8_t gMotionLoad[MotionDay::kMinutes];
/// The night on the sleep axis, 18:00 -> 14:00 (worker-only).
uint8_t gSleepSpan[Sleep::kSpan];
/// sleep_hist.bin image (worker-only).
uint8_t gSleepRaw[Sleep::kHistBytes];
uint8_t gSleepBits[Sleep::kSpan / 8];

uint32_t prevDayKey(uint32_t key)
{
    std::tm t{};
    t.tm_year = static_cast<int>(key / 10000u) - 1900;
    t.tm_mon  = static_cast<int>((key / 100u) % 100u) - 1;
    t.tm_mday = static_cast<int>(key % 100u) - 1;
    t.tm_hour = 12;
    std::mktime(&t);
    return static_cast<uint32_t>(t.tm_year + 1900) * 10000u +
           static_cast<uint32_t>(t.tm_mon + 1) * 100u +
           static_cast<uint32_t>(t.tm_mday);
}

std::tm tmOfKey(uint32_t key)
{
    std::tm t{};
    t.tm_year = static_cast<int>(key / 10000u) - 1900;
    t.tm_mon  = static_cast<int>((key / 100u) % 100u) - 1;
    t.tm_mday = static_cast<int>(key % 100u);
    return t;
}
} // namespace

void Service::tickMotionDay(bool clockValid, const std::tm& now)
{
    if (!clockValid) {
        mMotionDay.reseed();   // no date to book against
        return;
    }
    const uint32_t key    = dateKeyOf(now);
    const uint16_t minute = static_cast<uint16_t>(now.tm_hour * 60 + now.tm_min);

    if (mMotionDay.dateKey() == 0) {
        // First valid tick since boot: pick up today's file if a reboot
        // interrupted it, so the night is not split.
        if (mStorage.loadMotionDay(now, gMotionLoad, sizeof(gMotionLoad))) {
            mMotionDay.restore(key, gMotionLoad, sizeof(gMotionLoad));
        }
    }

    const MotionDay::Tick t = mMotionDay.onMinute(key, minute,
                                                  mSource.motionMsSinceBoot(),
                                                  mSource.isWorn());
    if (t == MotionDay::Tick::Rolled) {
        mStorage.saveMotionDay(tmOfKey(mMotionDay.finishedDateKey()),
                               mMotionDay.finished(), MotionDay::kMinutes);
    }

    // Every 10 min: save today (a failed save, e.g. while the USB drive is
    // open, stays dirty and is retried) and trace the last 10 minutes.
    if (minute % 10u == 0u && minute >= 10u) {
        uint16_t sec = 0, unworn = 0;
        mMotionDay.summarize(static_cast<uint16_t>(minute - 10u), minute, sec, unworn);
        Hrv::dbg("MPM %02u:%02u last10 motion %us unworn %umin",
                 static_cast<unsigned>(now.tm_hour), static_cast<unsigned>(now.tm_min),
                 static_cast<unsigned>(sec), static_cast<unsigned>(unworn));
    }
    if (minute % 10u == 0u && mMotionDay.dirty() &&
        mStorage.saveMotionDay(now, mMotionDay.cells(), MotionDay::kMinutes)) {
        mMotionDay.clearDirty();
    }
}

Service::SleepSummary Service::getLastSleep()
{
    SleepSummary out{};
    out.score = Sleep::kNoScore;
    OS::MutexCS cs(mDataMutex);
    const size_t n = mSleepHist.count();
    if (n == 0) {
        return out;
    }
    const Sleep::Record& r = mSleepHist.at(n - 1);
    out.valid       = true;
    out.dateKey     = r.dateKey;
    out.onsetMinute = Sleep::minuteOfDayOf(r.onset);
    out.wakeMinute  = Sleep::minuteOfDayOf(r.wake);
    out.asleepMin   = r.asleepMin;
    out.rmssdX10    = r.lnRmssdX1000 == Sleep::kNone ? 0u
        : static_cast<uint16_t>(std::lround(std::exp(r.lnRmssdX1000 / 1000.0f) * 10.0f));
    out.nightHrX10  = r.nightHrX10;
    out.score       = r.score;
    float sum = 0.0f;
    for (size_t i = n - 1; i-- > 0 && out.avgNights < 7;) {
        const Sleep::Record& x = mSleepHist.at(i);
        if (x.lnRmssdX1000 != Sleep::kNone) {
            sum += std::exp(x.lnRmssdX1000 / 1000.0f);
            ++out.avgNights;
        }
    }
    if (out.avgNights > 0) {
        out.avgRmssdX10 = static_cast<uint16_t>(std::lround(sum / out.avgNights * 10.0f));
    }
    return out;
}

void Service::getSleepReport(SleepReportData& out)
{
    out = SleepReportData{};
    out.score = Sleep::kNoScore;
    out.hrLowBin = Sleep::kNoBin;
    OS::MutexCS cs(mDataMutex);
    const size_t n = mSleepHist.count();
    if (n == 0) {
        return;
    }
    const Sleep::Record& r = mSleepHist.at(n - 1);
    auto ms = [](int16_t ln) { return std::exp(ln / 1000.0f); };
    out.valid       = true;
    out.dateKey     = r.dateKey;
    out.weekday     = Sleep::weekdayOf(r.dateKey);
    out.onsetMinute = Sleep::minuteOfDayOf(r.onset);
    out.wakeMinute  = Sleep::minuteOfDayOf(r.wake);
    out.asleepMin   = r.asleepMin;
    out.nightHrX10  = r.nightHrX10;
    out.rmssdX10    = r.lnRmssdX1000 == Sleep::kNone ? 0u
        : static_cast<uint16_t>(std::lround(ms(r.lnRmssdX1000) * 10.0f));
    const Sleep::Recovery rec = Sleep::score(mSleepHist, r);
    out.score      = rec.score;
    out.baseNights = rec.baseNights;
    out.hrvLow     = rec.hrvLow;

    // Baselines as the score sees them (60 days before); with fewer than 3
    // nights the score has none, but the screens still compare.
    float lnSum = 0.0f, hrSum = 0.0f;
    uint32_t slSum = 0;
    uint16_t lnN = 0, hrN = 0, slN = 0;
    for (size_t i = 0; i < n; ++i) {
        const Sleep::Record& x = mSleepHist.at(i);
        const int32_t d = Sleep::daysBetween(x.dateKey, r.dateKey);
        if (d >= 0 && d <= 6 && x.lnRmssdX1000 != Sleep::kNone) {
            const float v = ms(x.lnRmssdX1000);
            out.nightsMs[6 - d] = static_cast<uint8_t>(v > 255.0f ? 255.0f : v + 0.5f);
        }
        if (d >= 0 && d <= 6 && x.asleepMin != 0) {
            const uint32_t u = (x.asleepMin + 2u) / 5u;
            out.nightsSleep5[6 - d] = static_cast<uint8_t>(u > 255u ? 255u : (u ? u : 1u));
        }
        if (d <= 0 || d > 60) continue;
        if (x.asleepMin != 0) { slSum += x.asleepMin; ++slN; }
        if (x.lnRmssdX1000 != Sleep::kNone) { lnSum += x.lnRmssdX1000 / 1000.0f; ++lnN; }
        if (x.nightHrX10 != 0) { hrSum += x.nightHrX10 / 10.0f; ++hrN; }
    }
    if (lnN > 0) {
        const float base = std::exp(lnSum / lnN);
        out.baseRmssdX10 = static_cast<uint16_t>(std::lround(base * 10.0f));
        if (out.rmssdX10 != 0) {
            out.hrvDeltaPct = static_cast<int16_t>(std::lround(100.0f * (out.rmssdX10 / 10.0f / base - 1.0f)));
        }
    }
    if (hrN > 0) {
        out.baseHrX10 = static_cast<uint16_t>(std::lround(hrSum / hrN * 10.0f));
    }
    if (slN > 0) {
        out.baseAsleepMin = static_cast<uint16_t>((slSum + slN / 2u) / slN);
    }
    if (mSleepDetail.dateKey == r.dateKey) {
        out.hasDetail = true;
        out.awakeMin  = mSleepDetail.awakeMin;
        out.wakeups   = mSleepDetail.wakeups;
        std::memcpy(out.band, mSleepDetail.band, sizeof(out.band));
        std::memcpy(out.hr, mSleepDetail.hr, sizeof(out.hr));
        out.hrLowBin  = mSleepDetail.hrLowBin;
    }
}

void Service::tickSleep(bool clockValid, const std::tm& now)
{
    // Mornings only, every 5 minutes: the report waits until the person is
    // up (SleepTracker::isUp), so 5 min of extra delay costs nothing. Not
    // while the computer has the drive: the history could not be saved.
    if (mMsdActive) {
        return;
    }
    if (!mSleepHistLoaded) {
        size_t got = 0;
        const bool ok = mStorage.loadSleepHistory(gSleepRaw, sizeof(gSleepRaw), got);
        {
            OS::MutexCS cs(mDataMutex);   // file read outside the lock
            mSleepHist.clear();
            if (ok) {
                mSleepHist.deserialize(gSleepRaw, got);
            }
        }
        mSleepHistLoaded = true;   // a missing file is an empty history
    }
    if (!clockValid) {
        return;
    }
    const uint16_t minute = static_cast<uint16_t>(now.tm_hour * 60 + now.tm_min);
    if (minute < 3u * 60u || minute >= 14u * 60u || (minute % 5u) != 0u) {
        return;
    }
    const uint32_t today = dateKeyOf(now);
    if (mMotionDay.dateKey() != today) {
        return;
    }
    const uint32_t yesterday = prevDayKey(today);

    // Evening half: the day that rolled over at midnight, or its file.
    if (mMotionDay.finishedDateKey() != yesterday &&
        mStorage.loadMotionDay(tmOfKey(yesterday), gMotionLoad, sizeof(gMotionLoad))) {
        mMotionDay.restoreFinished(yesterday, gMotionLoad, sizeof(gMotionLoad));
    }
    const uint16_t eve = static_cast<uint16_t>(MotionDay::kMinutes - Sleep::kSpanStart);
    if (mMotionDay.finishedDateKey() == yesterday) {
        std::memcpy(gSleepSpan, mMotionDay.finished() + Sleep::kSpanStart, eve);
    } else {
        std::memset(gSleepSpan, Sleep::kNoData, eve);
    }
    // Morning half up to the minute just booked.
    std::memcpy(gSleepSpan + eve, mMotionDay.cells(), minute);
    const uint16_t n = static_cast<uint16_t>(eve + minute);

    Sleep::Night night{};
    Sleep::analyzeNight(gSleepSpan, n, night, gSleepBits);
    if (!Sleep::isUp(gSleepSpan, n, night)) {
        return;
    }
    // Already reported this night? A later, clearly longer night (back to
    // bed for more than an hour) replaces the report.
    if (const Sleep::Record* r = mSleepHist.find(today)) {
        if (!(night.wake > r->wake + 60u && night.asleepMin > r->asleepMin + 30u)) {
            return;
        }
    }
    sleepReport(today, yesterday, night, now);
}

namespace {
struct HrCtx
{
    const uint8_t* yesterday;   ///< 1440 cells or nullptr
    const uint8_t* today;       ///< 1440 cells
};
uint8_t hrAt(void* ctx, uint16_t axis)
{
    const HrCtx* c = static_cast<const HrCtx*>(ctx);
    const uint16_t eve = static_cast<uint16_t>(MotionDay::kMinutes - Sleep::kSpanStart);
    if (axis < eve) {
        return c->yesterday ? c->yesterday[Sleep::kSpanStart + axis] : 0u;
    }
    return c->today[axis - eve];
}
} // namespace

void Service::sleepReport(uint32_t today, uint32_t yesterday,
                          const Sleep::Night& night, const std::tm& now)
{
    const uint16_t eve = static_cast<uint16_t>(MotionDay::kMinutes - Sleep::kSpanStart);

    // HRV windows of the night: the evening ones kept at midnight (lost by a
    // reboot) and today's. The kernel stores the minute a window ended.
    static Sleep::Window w[2u * DailyMetrics::kMaxHrvWindows];
    size_t nw = 0;
    {
        OS::MutexCS cs(mDataMutex);
        if (mPrevHrvDate.year != 0 &&
            static_cast<uint32_t>(mPrevHrvDate.year) * 10000u + mPrevHrvDate.mon * 100u +
                mPrevHrvDate.mday == yesterday) {
            for (uint8_t i = 0; i < mPrevHrvCount; ++i) {
                const int a = Sleep::axisOf(mPrevHrv[i].minuteOfDay, true);
                if (a >= 2) {
                    w[nw++] = {static_cast<int16_t>(a - 2), mPrevHrv[i].rmssdX10, mPrevHrv[i].keptPct};
                }
            }
        }
        const DailyMetrics& m = mLedger.metrics();
        for (uint8_t i = 0; i < m.hrvWindowCount && i < DailyMetrics::kMaxHrvWindows; ++i) {
            const int a = Sleep::axisOf(m.hrvWindows[i].minuteOfDay, false);
            if (a >= 2) {
                w[nw++] = {static_cast<int16_t>(a - 2), m.hrvWindows[i].rmssdX10, m.hrvWindows[i].keptPct};
            }
        }
    }
    float ln = 0.0f;
    uint8_t used = 0;
    bool first4h = false;
    const bool hasHrv = Sleep::nightHrv(w, nw, night, ln, used, first4h);

    // Heart rate: today's grid is worker-written, so reading it here needs no
    // lock; yesterday's from the rollover copy or the archive.
    HrCtx ctx{nullptr, &mLedger.metrics().hrPerMinute[0][0]};
    if (night.onset < eve) {
        const std::tm ft = mLedger.finishedTm();
        if (dateKeyOf(ft) == yesterday) {
            ctx.yesterday = &mLedger.finishedMetrics().hrPerMinute[0][0];
        } else {
            if (mSleepYesterdayHrKey != yesterday) {
                if (!mStorage.loadHrSeries(tmOfKey(yesterday), mScratchHr)) {
                    std::memset(mScratchHr.cells, 0, sizeof(mScratchHr.cells));
                }
                mSleepYesterdayHrKey = yesterday;
            }
            ctx.yesterday = &mScratchHr.cells[0][0];
        }
    }
    uint16_t lowStart = 0xFFFFu;
    const uint16_t hrX10 = Sleep::nightHeartRateX10(hrAt, &ctx, night, &lowStart);
    static SleepDetail det;
    det.dateKey  = today;
    det.awakeMin = night.awakeMin;
    det.wakeups  = night.wakeups;
    Sleep::buildBand(gSleepSpan, static_cast<uint16_t>(eve + now.tm_hour * 60 + now.tm_min),
                     night, gSleepBits, det.band);
    det.hrLowBin = Sleep::buildHrBins(hrAt, &ctx, night, lowStart, det.hr);

    Sleep::Record rec{};
    rec.dateKey      = today;
    rec.onset        = night.onset;
    rec.wake         = night.wake;
    rec.asleepMin    = night.asleepMin;
    rec.lnRmssdX1000 = hasHrv ? static_cast<int16_t>(ln * 1000.0f + (ln >= 0 ? 0.5f : -0.5f))
                              : Sleep::kNone;
    rec.nightHrX10   = hrX10;
    rec.windows      = used;
    const Sleep::Recovery recov = Sleep::score(mSleepHist, rec);
    rec.score        = recov.score;
    {
        OS::MutexCS cs(mDataMutex);   // getLastSleep() reads it from other tasks
        mSleepHist.upsert(rec);
        mSleepDetail = det;
    }
    {
        const size_t len = mSleepHist.serialize(gSleepRaw, sizeof(gSleepRaw));
        if (len == 0 || !mStorage.saveSleepHistory(gSleepRaw, len)) {
            LOG_WARNING("Sleep history not saved\n");   // e.g. USB drive open
        }
    }

    static char title[32], sub[24], body[200];
    Sleep::formatReport(night, rec, recov, title, sizeof(title), sub, sizeof(sub),
                        body, sizeof(body));
    Hrv::dbg("SLEEP %s %s asleep %u awake %u hrv %u/%u%s hr %u score %u",
             title, sub, static_cast<unsigned>(night.asleepMin),
             static_cast<unsigned>(night.awakeMin), static_cast<unsigned>(used),
             static_cast<unsigned>(nw), first4h ? " 4h" : "",
             static_cast<unsigned>(hrX10), static_cast<unsigned>(rec.score));
    mObserver.notify(&Callback::onSleepReport, static_cast<const char*>(title),
                     static_cast<const char*>(sub), static_cast<const char*>(body));
}

void Service::handleFlush()
{
    DailyDate snapDate{};

    {
        OS::MutexCS cs(mDataMutex);
        if (!mLedger.dirty()) {
            return;
        }
        // mScratchMetrics holds the snapshot we are about to persist.
        // Safe because the worker is single-threaded and these handlers
        // are never reentrant.
        mScratchMetrics = mLedger.metrics();
        snapDate        = mLedger.date();
    }

    if (!mStorage.saveCurrent(snapDate.toTm(), mScratchMetrics)) {
        LOG_WARNING("Recovery save failed (read-only or FS error)\n");
        return;
    }

    // A new HRV window (or a new day): refresh hrv_live.json for the phone.
    if (mScratchMetrics.hrvWindowCount != mLiveHrvCount &&
        mStorage.saveHrvLive(snapDate.toTm(), mScratchMetrics.hrvWindows,
                             mScratchMetrics.hrvWindowCount)) {
        mLiveHrvCount = mScratchMetrics.hrvWindowCount;
    }

    {
        OS::MutexCS cs(mDataMutex);
        // Only clear if we still own the data we wrote - otherwise the
        // next minute tick advanced the ledger after our snapshot and
        // we must keep the dirty flag set.
        const DailyMetrics& cur = mLedger.metrics();
        if (cur.steps           == mScratchMetrics.steps           &&
            cur.floorsUp        == mScratchMetrics.floorsUp        &&
            cur.floorsDown      == mScratchMetrics.floorsDown      &&
            cur.activityMinutes == mScratchMetrics.activityMinutes &&
            cur.hrvWindowCount  == mScratchMetrics.hrvWindowCount  &&
            std::memcmp(cur.hrPerMinute, mScratchMetrics.hrPerMinute,
                        sizeof(mScratchMetrics.hrPerMinute)) == 0)
        {
            mLedger.clearDirty();
        }
    }
}

void Service::handleResetAll()
{
    LOG_INFO("Reset all\n");

    mStorage.eraseAll();

    bool            clockValid = false;
    const DailyDate today      = DailyDate::fromTm(readClock(clockValid));

    // Re-anchor the delta-acc baseline to whatever the source is
    // reporting right now. The source is monotonic and never reset,
    // so we cannot "zero" it; instead the ledger forgets the historical
    // last_seen so the next minute tick credits zero (current -
    // current = 0) and the fresh day starts from a clean slate.
    DailyLedger::Snapshot snap{};
    snap.steps           = mSource.stepsSinceBoot();
    mSource.floorsSinceBoot(snap.floorsUp, snap.floorsDown);
    snap.activityMinutes = mSource.activityMinutesSinceBoot();
    snap.avgHr           = 0.0f;
    snap.hrvWindows      = mSource.hrvWindowsSinceBoot(snap.lastHrv);

    {
        OS::MutexCS cs(mDataMutex);
        mLedger.resetTo(today, snap, clockValid);
        mHrCacheValid = false;
    }

    DailyRecord empty{};
    mObserver.notify(&Callback::onDailyValuesChange, empty);
}

// ============================================================================
// RPC slot dispatch
// ============================================================================

void Service::handleRpc()
{
    switch (mRpc.kind) {
        case RpcKind::MSD:
            handleMsdToggle(mRpc.payload.msd.active);
            break;
        case RpcKind::GET_STORED:
            handleGetStored(mRpc.payload.getStored.date,
                            mRpc.payload.getStored.result);
            break;
        case RpcKind::GET_STORED_HR:
            handleGetStoredHr(mRpc.payload.getStoredHr.date);
            break;
        case RpcKind::FLUSH:
            handleFlush();
            break;
        case RpcKind::RESET_ALL:
            handleResetAll();
            break;
    }

    // Wake the caller. The result (if any) is already in mRpc.
    mRpcDone.set(kRpcDoneFlag);
}

void Service::handleMsdToggle(bool active)
{
    if (active) {
        // Force on-disk durability before storage goes read-only.
        handleFlush();
        mStorage.setReadOnly(true);
        mMsdActive = true;
        LOG_INFO("MSD on - storage read-only\n");
    } else {
        // The user may have edited / replaced archive files via MSD
        // while we were read-only; the cached HR matrix is no longer
        // trustworthy for any past date.
        {
            OS::MutexCS cs(mDataMutex);
            mHrCacheValid = false;
        }
        mStorage.setReadOnly(false);
        mMsdActive = false;
        // sleep_hist.bin may have been seeded from the computer.
        mSleepHistLoaded     = false;
        mSleepYesterdayHrKey = 0;
        LOG_INFO("MSD off - storage writable\n");
    }
}

void Service::handleGetStored(const std::tm& date, DailyRecord& outResult)
{
    const DailyDate wantDate = DailyDate::fromTm(date);

    // Match against the ledger's day, not the wall clock: while the
    // clock is unset it reads 2000-01-01 but the ledger holds the
    // restored day.
    {
        OS::MutexCS cs(mDataMutex);
        if (mLedger.date().sameDay(wantDate)) {
            outResult = composeRecordLocked();
            return;
        }
    }

    // Returns zero-filled record on miss.
    mStorage.loadRecord(date, outResult);
}

void Service::handleGetStoredHr(const std::tm& date)
{
    const DailyDate wantDate = DailyDate::fromTm(date);

    // Another caller may have already populated the cache for this
    // date while we were queued behind mRpcMutex - skip the file load.
    {
        OS::MutexCS cs(mDataMutex);
        if (mHrCacheValid && mHrCacheDate.sameDay(wantDate)) {
            return;
        }
        // Mark the cache invalid before we start writing into it -
        // any concurrent reader on the BLE / UI stack will skip the
        // cache and queue behind us on mRpcMutex.
        mHrCacheValid = false;
    }

    const bool ok = mStorage.loadHrSeries(date, mHrCache);

    // Commit. Mutex acquire/release publishes the writes we just made
    // to mHrCache.cells to subsequent readers.
    OS::MutexCS cs(mDataMutex);
    if (ok) {
        mHrCacheDate  = wantDate;
        mHrCacheValid = true;
    }
    // else: mHrCacheValid stays false; getStoredHrSeries returns zeros.
}

DailyRecord Service::composeRecordLocked() const
{
    return mLedger.composeRecord(mClock.now());
}

} // namespace DailyHealth
