/**
 ******************************************************************************
 * @file    JsonFileStorage.cpp
 * @brief   IDailyStorage implementation backed by FS + JSON / binary CRC.
 *
 *          The recovery payload carries (DailyDate + DailyMetrics).
 *          DailyDate is serialised explicitly because DailyMetrics does
 *          not embed it; together they describe a single day's state.
 ******************************************************************************
 */

#include "DailyHealth/JsonFileStorage.hpp"

#define LOG_MODULE_PRX      "DH.Storage"
#define LOG_MODULE_LEVEL    LOG_LEVEL_INFO
#include "Logger.h"

#include <cstdio>
#include <cstring>

#include "Directory.hpp"
#include "ScopeGuard.hpp"
#include "Crc/Crc32.hpp"
#include "SDK/JSON/JsonStreamWriter.hpp"
#include "SDK/JSON/JsonStreamReader.hpp"

namespace DailyHealth
{

JsonFileStorage::JsonFileStorage(const char* dirPath, const char* tmpFilePath)
    : mDirPath(dirPath)
    , mTmpFilePath(tmpFilePath)
    , mReadOnly(false)
{
    static_assert(sizeof(DailyDate) == 8, "DailyDate layout drifted");
}

// ============================================================================
// Path helpers
// ============================================================================

void JsonFileStorage::buildArchiveDirPath(int year, int mon)
{
    std::snprintf(mBuffer, sizeof(mBuffer), "%s%04u%02u/",
                  mDirPath,
                  static_cast<unsigned>(year),
                  static_cast<unsigned>(mon));
}

void JsonFileStorage::buildArchiveFilePath(int year, int mon, int mday)
{
    std::snprintf(mBuffer, sizeof(mBuffer),
                  "%s%04u%02u/dh_%04u%02u%02u.json",
                  mDirPath,
                  static_cast<unsigned>(year),
                  static_cast<unsigned>(mon),
                  static_cast<unsigned>(year),
                  static_cast<unsigned>(mon),
                  static_cast<unsigned>(mday));
}

// ============================================================================
// Daily archive (JSON)
// ============================================================================

bool JsonFileStorage::writeRecordJson(const char* path,
                                      const DailyRecord& r,
                                      const DailyHrMatrix& hr,
                                      const Hrv::HrvWindow* hrv,
                                      uint8_t hrvCount)
{
    mFile.setPath(path);

    if (!mFile.open(true, true)) {
        LOG_ERROR("Failed to open archive file for write: %s\n", path);
        return false;
    }

    auto sg = MakeScopeGuard([this]() {
        mFile.close();
    });

    SDK::JsonStreamWriter writer(mBuffer, sizeof(mBuffer));

    writer.startMap();
    writer.add("dailySteps",           r.steps);
    writer.add("dailyFloorsUp",        r.floorsUp);
    writer.add("dailyFloorsDown",      r.floorsDown);
    writer.add("dailyActivityMinutes", r.activityMinutes);
    writer.add("restingHeartRate",     r.restingHeartRate);
    writer.add("averageHeartRate",     r.averageHeartRate);
    // HRV, in ms. nightHrvRmssd is 0 when the night had fewer than two
    // valid windows. Each hrvWindows entry is
    // [minute of day, RMSSD ms, mean R-R ms, % of beats kept]; an RMSSD
    // of 0 marks a window that ran but was too noisy to use.
    writer.add("nightHrvRmssd", static_cast<float>(r.nightHrvRmssdX10) / 10.0f);
    writer.startArray("hrvWindows");
    if (hrv == nullptr) {
        hrvCount = 0;
    } else if (hrvCount > DailyMetrics::kMaxHrvWindows) {
        hrvCount = DailyMetrics::kMaxHrvWindows;
    }
    for (uint8_t i = 0; i < hrvCount; ++i) {
        const Hrv::HrvWindow& w = hrv[i];
        writer.startArray();
        writer.add(w.minuteOfDay);
        writer.add(static_cast<float>(w.rmssdX10) / 10.0f);
        writer.add(w.meanRrMs);
        writer.add(w.keptPct);
        writer.endArray();
    }
    writer.endArray();
    // hrPerMinute is the last key so loadRecord can stop early when the
    // scalars it cares about have all been seen.
    writer.startArray("hrPerMinute");
    for (uint8_t h = 0; h < 24; ++h) {
        for (uint8_t m = 0; m < 60; ++m) {
            writer.add(hr.cells[h][m]);
        }
    }
    writer.endArray();
    writer.endMap();

    if (writer.isError()) {
        LOG_ERROR("Failed to serialise daily record JSON\n");
        return false;
    }

    size_t bw = 0;
    if (!mFile.write(mBuffer, std::strlen(mBuffer), bw)) {
        LOG_ERROR("Failed to write daily record\n");
        return false;
    }

    LOG_DEBUG("Daily record written: %s\n", path);
    return true;
}

bool JsonFileStorage::readRecordJson(const char* path, DailyRecord& out)
{
    mFile.setPath(path);

    if (!mFile.exist()) {
        return false;
    }

    const size_t len = mFile.size();
    if (len == 0 || len > sizeof(mBuffer)) {
        if (len > 0) {
            LOG_ERROR("Buffer too small for daily record (%u bytes)\n",
                      static_cast<unsigned>(len));
        }
        return false;
    }

    if (!mFile.open()) {
        LOG_ERROR("Failed to open daily record: %s\n", path);
        return false;
    }

    auto sg = MakeScopeGuard([this]() {
        mFile.close();
    });

    size_t br = 0;
    if (!mFile.read(mBuffer, len, br) || br == 0) {
        return false;
    }

    SDK::JsonStreamReader r(mBuffer, len);
    if (!r.validate()) {
        LOG_ERROR("Daily record JSON invalid: %s\n", path);
        return false;
    }

    r.get("dailySteps",           out.steps);
    r.get("dailyFloorsUp",        out.floorsUp);
    r.get("dailyFloorsDown",      out.floorsDown);
    r.get("dailyActivityMinutes", out.activityMinutes);
    r.get("restingHeartRate",     out.restingHeartRate);
    r.get("averageHeartRate",     out.averageHeartRate);
    // Absent in archives written before HRV was recorded: stays 0.
    out.nightHrvRmssdX10 = 0;
    float nightHrv = 0.0f;
    if (r.get("nightHrvRmssd", nightHrv) && nightHrv > 0.0f && nightHrv < 6553.5f) {
        out.nightHrvRmssdX10 = static_cast<uint16_t>(nightHrv * 10.0f + 0.5f);
    }
    return true;
}

bool JsonFileStorage::readHrSeriesJson(const char* path, DailyHrMatrix& out)
{
    mFile.setPath(path);

    if (!mFile.exist()) {
        return false;
    }

    const size_t len = mFile.size();
    // strict '<' here (rather than the '<=' used by readRecordJson) so we
    // always have one slot left for an explicit NUL terminator, which the
    // strstr() scan below relies on.
    if (len == 0 || len >= sizeof(mBuffer)) {
        return false;
    }

    if (!mFile.open()) {
        LOG_ERROR("Failed to open daily record: %s\n", path);
        return false;
    }

    auto sg = MakeScopeGuard([this]() {
        mFile.close();
    });

    size_t br = 0;
    if (!mFile.read(mBuffer, len, br) || br == 0) {
        return false;
    }
    // strstr() below needs a NUL terminator. The size check above
    // guarantees len < sizeof(mBuffer), so this slot is in bounds.
    mBuffer[len] = '\0';

    // Validate first so we never inline-parse a corrupt buffer.
    SDK::JsonStreamReader r(mBuffer, len);
    if (!r.validate()) {
        LOG_ERROR("Daily record JSON invalid: %s\n", path);
        return false;
    }

    // Locate the hrPerMinute array. JsonStreamReader's element-by-element
    // access is O(N) per lookup, so 1440 calls would be O(N^2) on a 6 KB
    // buffer; a single strstr + manual digit walk keeps it linear.
    static constexpr char kKey[] = "\"hrPerMinute\":[";
    const char* end = mBuffer + len;
    const char* p   = std::strstr(mBuffer, kKey);
    if (p == nullptr) {
        return false;
    }
    p += sizeof(kKey) - 1;

    constexpr size_t kCount = 24u * 60u;
    uint8_t* dst = &out.cells[0][0];
    size_t   i   = 0;

    while (i < kCount && p < end) {
        while (p < end && (*p == ' ' || *p == '\t' ||
                           *p == '\n' || *p == '\r' || *p == ','))
        {
            ++p;
        }
        if (p >= end || *p == ']') {
            break;
        }

        unsigned val = 0;
        while (p < end && *p >= '0' && *p <= '9') {
            val = val * 10u + static_cast<unsigned>(*p - '0');
            ++p;
        }
        dst[i++] = (val > 255u) ? 255u : static_cast<uint8_t>(val);
    }

    if (i != kCount) {
        LOG_WARNING("hrPerMinute had %u entries, expected %u\n",
                    static_cast<unsigned>(i),
                    static_cast<unsigned>(kCount));
        return false;
    }
    return true;
}

bool JsonFileStorage::loadRecord(std::tm date, DailyRecord& out)
{
    out = DailyRecord{};

    if (mReadOnly) {
        return false;
    }

    buildArchiveFilePath(date.tm_year + 1900,
                         date.tm_mon + 1,
                         date.tm_mday);

    return readRecordJson(mBuffer, out);
}

bool JsonFileStorage::loadHrSeries(std::tm date, DailyHrMatrix& out)
{
    out = DailyHrMatrix{};

    if (mReadOnly) {
        return false;
    }

    buildArchiveFilePath(date.tm_year + 1900,
                         date.tm_mon + 1,
                         date.tm_mday);

    return readHrSeriesJson(mBuffer, out);
}

bool JsonFileStorage::saveRecord(std::tm date,
                                 const DailyRecord& summary,
                                 const DailyHrMatrix& hr,
                                 const Hrv::HrvWindow* hrv,
                                 uint8_t hrvCount)
{
    if (mReadOnly) {
        return false;
    }

    buildArchiveDirPath(date.tm_year + 1900, date.tm_mon + 1);

    if (!FS::Directory::Create(mBuffer)) {
        LOG_ERROR("Failed to create archive dir: %s\n", mBuffer);
        return false;
    }

    buildArchiveFilePath(date.tm_year + 1900,
                         date.tm_mon + 1,
                         date.tm_mday);

    return writeRecordJson(mBuffer, summary, hr, hrv, hrvCount);
}

// ============================================================================
// Today's HRV windows: {mDirPath}hrv_live.json
// {"date":"YYYYMMDD","hrvWindows":[[minute, rmssd, meanRr, keptPct], ...]}
// Rewritten whenever a window is booked; the archive stays the record.
// ============================================================================

bool JsonFileStorage::saveHrvLive(std::tm date, const Hrv::HrvWindow* hrv,
                                  uint8_t hrvCount)
{
    if (mReadOnly) {
        return false;
    }
    if (hrv == nullptr) {
        hrvCount = 0;
    } else if (hrvCount > DailyMetrics::kMaxHrvWindows) {
        hrvCount = DailyMetrics::kMaxHrvWindows;
    }

    std::snprintf(mBuffer, sizeof(mBuffer), "%shrv_live.json", mDirPath);
    mFile.setPath(mBuffer);
    if (!mFile.open(true, true)) {
        LOG_ERROR("Failed to open hrv_live.json for write\n");
        return false;
    }
    auto sg = MakeScopeGuard([this]() {
        mFile.close();
    });

    char day[9];
    std::snprintf(day, sizeof(day), "%04u%02u%02u",
                  static_cast<unsigned>(date.tm_year + 1900) % 10000u,
                  static_cast<unsigned>(date.tm_mon + 1) % 100u,
                  static_cast<unsigned>(date.tm_mday) % 100u);

    SDK::JsonStreamWriter writer(mBuffer, sizeof(mBuffer));
    writer.startMap();
    writer.add("date", day);
    writer.startArray("hrvWindows");
    for (uint8_t i = 0; i < hrvCount; ++i) {
        const Hrv::HrvWindow& w = hrv[i];
        writer.startArray();
        writer.add(w.minuteOfDay);
        writer.add(static_cast<float>(w.rmssdX10) / 10.0f);
        writer.add(w.meanRrMs);
        writer.add(w.keptPct);
        writer.endArray();
    }
    writer.endArray();
    writer.endMap();
    if (writer.isError()) {
        LOG_ERROR("Failed to serialise hrv_live.json\n");
        return false;
    }

    size_t bw = 0;
    return mFile.write(mBuffer, std::strlen(mBuffer), bw);
}

bool JsonFileStorage::appendHrvDebug(const char* text, size_t len)
{
    if (mReadOnly || text == nullptr || len == 0) {
        return false;
    }
    // Start over past this size, so a forgotten test build cannot fill
    // the disk. 4 MB holds several weeks; at 192 KB the file restarted
    // about every two days and took the night's battery trace with it.
    constexpr size_t kMaxSize = 4u * 1024u * 1024u;

    std::snprintf(mBuffer, sizeof(mBuffer), "%shrv_debug.txt", mDirPath);
    mFile.setPath(mBuffer);
    if (!mFile.open(true, false)) {
        return false;
    }
    auto sg = MakeScopeGuard([this]() {
        mFile.close();
    });
    if (mFile.size() > kMaxSize) {
        mFile.close();
        if (!mFile.open(true, true)) {
            return false;
        }
    } else if (!mFile.seek(mFile.size())) {
        return false;
    }
    size_t bw = 0;
    return mFile.write(text, len, bw);
}

namespace {
void motionDayPath(char* buf, size_t len, const char* dir, const std::tm& d)
{
    std::snprintf(buf, len, "%smpm_%04u%02u%02u.bin", dir,
                  static_cast<unsigned>(d.tm_year + 1900) % 10000u,
                  static_cast<unsigned>(d.tm_mon + 1) % 100u,
                  static_cast<unsigned>(d.tm_mday) % 100u);
}
} // namespace

bool JsonFileStorage::saveMotionDay(std::tm date, const uint8_t* cells, size_t n)
{
    if (mReadOnly || cells == nullptr || n == 0) {
        return false;
    }
    motionDayPath(mBuffer, sizeof(mBuffer), mDirPath, date);
    mFile.setPath(mBuffer);
    if (!mFile.open(true, true)) {
        LOG_ERROR("Failed to open motion day for write\n");
        return false;
    }
    auto sg = MakeScopeGuard([this]() {
        mFile.close();
    });
    size_t bw = 0;
    return mFile.write(reinterpret_cast<const char*>(cells), n, bw) && bw == n;
}

bool JsonFileStorage::loadMotionDay(std::tm date, uint8_t* cells, size_t n)
{
    if (cells == nullptr || n == 0) {
        return false;
    }
    motionDayPath(mBuffer, sizeof(mBuffer), mDirPath, date);
    mFile.setPath(mBuffer);
    if (!mFile.open()) {
        return false;
    }
    auto sg = MakeScopeGuard([this]() {
        mFile.close();
    });
    if (mFile.size() != n) {
        return false;
    }
    size_t br = 0;
    return mFile.read(reinterpret_cast<char*>(cells), n, br) && br == n;
}

bool JsonFileStorage::saveSleepHistory(const uint8_t* buf, size_t n)
{
    if (mReadOnly || buf == nullptr || n == 0) {
        return false;
    }
    std::snprintf(mBuffer, sizeof(mBuffer), "%ssleep_hist.bin", mDirPath);
    mFile.setPath(mBuffer);
    if (!mFile.open(true, true)) {
        LOG_ERROR("Failed to open sleep history for write\n");
        return false;
    }
    auto sg = MakeScopeGuard([this]() {
        mFile.close();
    });
    size_t bw = 0;
    return mFile.write(reinterpret_cast<const char*>(buf), n, bw) && bw == n;
}

bool JsonFileStorage::loadSleepHistory(uint8_t* buf, size_t cap, size_t& got)
{
    got = 0;
    if (buf == nullptr || cap == 0) {
        return false;
    }
    std::snprintf(mBuffer, sizeof(mBuffer), "%ssleep_hist.bin", mDirPath);
    mFile.setPath(mBuffer);
    if (!mFile.open()) {
        return false;
    }
    auto sg = MakeScopeGuard([this]() {
        mFile.close();
    });
    size_t n = mFile.size();
    if (n > cap) {
        n = cap;
    }
    return mFile.read(reinterpret_cast<char*>(buf), n, got) && got == n;
}

// ============================================================================
// In-progress recovery (binary + CRC32)
// ============================================================================
//
// Layout: [DailyDate date][DailyMetrics m][uint32_t crc32]
// crc32 covers the (date + m) bytes only.
//
// DailyDate has a fixed, layout-stable representation (see Types.hpp);
// DailyMetrics is plain-data so any padding the compiler inserts is
// consistent between save and load on the same target.

namespace {

constexpr size_t kRecDateSize  = sizeof(DailyDate);
constexpr size_t kRecMetSize   = sizeof(DailyMetrics);
constexpr size_t kRecCrcSize   = sizeof(uint32_t);
constexpr size_t kRecPayloadSz = kRecDateSize + kRecMetSize;
constexpr size_t kRecTotal     = kRecPayloadSz + kRecCrcSize;

// Before the HRV fields were appended to DailyMetrics, it ended at
// hrPerMinute, padded to its 4-byte alignment. A recovery file of that
// size is still accepted after an update, with no HRV windows, so the
// day in progress survives the first boot of the new firmware.
constexpr size_t kLegacyMetSize   = (offsetof(DailyMetrics, hrvWindowCount) + 3u) & ~size_t{3u};
constexpr size_t kLegacyPayloadSz = kRecDateSize + kLegacyMetSize;
constexpr size_t kLegacyTotal     = kLegacyPayloadSz + kRecCrcSize;
static_assert(kLegacyMetSize == 1452u, "Legacy DailyMetrics layout changed");

// The first HRV build kept at most kMaxHrvWindowsV1 windows. Its recovery
// file is accepted too, so the day in progress survives the update.
constexpr size_t kV1MetSize =
    (offsetof(DailyMetrics, hrvWindows)
     + DailyMetrics::kMaxHrvWindowsV1 * sizeof(Hrv::HrvWindow) + 3u) & ~size_t{3u};
constexpr size_t kV1PayloadSz = kRecDateSize + kV1MetSize;
constexpr size_t kV1Total     = kV1PayloadSz + kRecCrcSize;
static_assert(kV1Total != kRecTotal && kV1Total != kLegacyTotal,
              "Recovery file sizes must tell the layouts apart");

} // namespace

bool JsonFileStorage::saveCurrent(std::tm date, const DailyMetrics& m)
{
    if (mReadOnly) {
        return false;
    }

    static_assert(kRecTotal <= kBufferSize,
                  "DailyHealth recovery payload exceeds buffer size");

    const DailyDate dd = DailyDate::fromTm(date);

    std::memcpy(&mBuffer[0],             &dd, kRecDateSize);
    std::memcpy(&mBuffer[kRecDateSize],  &m,  kRecMetSize);

    const uint32_t crc =
        CRC32::calculate(reinterpret_cast<const uint8_t*>(mBuffer),
                         kRecPayloadSz);
    std::memcpy(&mBuffer[kRecPayloadSz], &crc, kRecCrcSize);

    mFile.setPath(mTmpFilePath);
    if (!mFile.open(true, true)) {
        LOG_ERROR("Failed to open recovery file for write\n");
        return false;
    }

    auto sg = MakeScopeGuard([this]() {
        mFile.close();
    });

    size_t bw = 0;
    if (!mFile.write(mBuffer, kRecTotal, bw)) {
        LOG_ERROR("Failed to write recovery payload\n");
        return false;
    }
    return true;
}

bool JsonFileStorage::loadCurrent(DailyMetrics& outMetrics, std::tm& outDate)
{
    if (!mFile.Exist(mTmpFilePath)) {
        return false;
    }

    static_assert(kRecTotal <= kBufferSize,
                  "DailyHealth recovery payload exceeds buffer size");

    mFile.setPath(mTmpFilePath);

    const size_t len = mFile.size();
    if (len != kRecTotal && len != kLegacyTotal && len != kV1Total) {
        LOG_WARNING("Recovery file size mismatch: have %u, expect %u\n",
                    static_cast<unsigned>(len),
                    static_cast<unsigned>(kRecTotal));
        return false;
    }
    const bool   legacy    = (len == kLegacyTotal);
    const bool   v1        = (len == kV1Total);
    const size_t metSize   = legacy ? kLegacyMetSize
                           : v1     ? kV1MetSize       : kRecMetSize;
    const size_t payloadSz = legacy ? kLegacyPayloadSz
                           : v1     ? kV1PayloadSz     : kRecPayloadSz;

    if (!mFile.open()) {
        LOG_ERROR("Failed to open recovery file\n");
        return false;
    }

    auto sg = MakeScopeGuard([this]() {
        mFile.close();
    });

    size_t br = 0;
    if (!mFile.read(mBuffer, len, br) || br != len) {
        return false;
    }

    uint32_t storedCrc = 0;
    std::memcpy(&storedCrc, &mBuffer[payloadSz], kRecCrcSize);

    const uint32_t crc =
        CRC32::calculate(reinterpret_cast<const uint8_t*>(mBuffer),
                         payloadSz);
    if (crc != storedCrc) {
        LOG_WARNING("Recovery file CRC mismatch\n");
        return false;
    }

    DailyDate dd{};
    std::memcpy(&dd,         &mBuffer[0],            kRecDateSize);
    outMetrics = DailyMetrics{};
    std::memcpy(&outMetrics, &mBuffer[kRecDateSize], metSize);
    if (legacy) {
        // The padding copied over the start of the HRV fields is zero in
        // a legacy file, but do not rely on it.
        outMetrics.hrvWindowCount = 0;
    }
    if (v1 && outMetrics.hrvWindowCount > DailyMetrics::kMaxHrvWindowsV1) {
        outMetrics.hrvWindowCount = DailyMetrics::kMaxHrvWindowsV1;
    }
    if (outMetrics.hrvWindowCount > DailyMetrics::kMaxHrvWindows) {
        outMetrics.hrvWindowCount = DailyMetrics::kMaxHrvWindows;
    }
    outDate = dd.toTm();
    return true;
}

// ============================================================================
// Erase / MSD / flush
// ============================================================================

bool JsonFileStorage::eraseCurrent()
{
    if (mReadOnly) {
        return false;
    }
    if (!FS::File::Exist(mTmpFilePath)) {
        return true;
    }
    return FS::File::Remove(mTmpFilePath);
}

bool JsonFileStorage::eraseAll()
{
    if (mReadOnly) {
        return false;
    }

    if (FS::File::Exist(mTmpFilePath)) {
        FS::File::Remove(mTmpFilePath);
    }
    if (FS::Directory::Exist(mDirPath)) {
        FS::Directory::RemoveRecursively(mDirPath, nullptr, false);
    }
    return true;
}

void JsonFileStorage::setReadOnly(bool readOnly)
{
    mReadOnly = readOnly;
}

} // namespace DailyHealth
