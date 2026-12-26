/**
 ******************************************************************************
 * @file    PixArtHrvSession.cpp
 * @brief   Heart-rate-variability window on PixArt's HRV algorithm.
 ******************************************************************************
 */

#define LOG_MODULE_PRX      "PixArtHrv"
#define LOG_MODULE_LEVEL    LOG_LEVEL_INFO
#include "Logger.h"

#include "PixArtHrvSession.hpp"
#include "Hrv/DebugLog.hpp"

#include <algorithm>
#include <cstdio>
#include <cstdlib>

extern "C" {
#include "pxialg_hrv_v3.h"
}

namespace Hardware {

namespace {
/// Touch status the driver reports for no skin contact
constexpr uint8_t kTouchStatusOff = 2;
/// HHRVProcess() takes the time since the previous sample, in ms: it adds
/// these up between two detected beats and reports the sum as the R-R
/// interval. Found by running libuna_vendor.a in an emulator on synthetic
/// PPG with known intervals; absolute time made the reported intervals grow
/// with the window, and seconds scaled them by 1/1000.
constexpr float kSamplePeriodMs = 1000.0f / PixArtHrvSession::skSampleRateHz;
} // namespace

bool PixArtHrvSession::open()
{
    const int size = HHRVGetMemorySize(/*enable_lhr*/ 0,
                                       static_cast<int>(skMaxWindowSeconds),
                                       static_cast<int>(skSampleRateHz));
    if (size <= 0) {
        LOG_ERROR("HHRVGetMemorySize failed: %d\n", size);
        Hrv::dbg("PixArt HRV mem size failed %d", size);
        return false;
    }

    mpAlgBuffer = std::malloc(static_cast<size_t>(size));
    if (mpAlgBuffer == nullptr) {
        LOG_ERROR("HRV buffer malloc failed (%d bytes)\n", size);
        Hrv::dbg("PixArt HRV malloc %d failed", size);
        return false;
    }

    // HHRVOpen() returned 1 on success in the emulator.
    if (HHRVOpen(mpAlgBuffer) < 0) {
        LOG_ERROR("HHRVOpen failed\n");
        Hrv::dbg("PixArt HRV open failed");
        std::free(mpAlgBuffer);
        mpAlgBuffer = nullptr;
        return false;
    }

    LOG_INFO("HRV window open: version %d, %d bytes\n", HHRVGetVersion(), size);
    Hrv::dbg("PixArt HRV open v%d %d B", HHRVGetVersion(), size);
    mOpen = true;
    mSamples = 0;
    mUntouchedSamples = 0;
    mRrCount = 0;
    return true;
}

void PixArtHrvSession::process(const uint32_t *ppgData, uint32_t ppgLength,
                               uint8_t channelNum, uint8_t isTouched)
{
    if (ppgData == nullptr || channelNum == 0) {
        return;
    }
    if (!mOpen && !open()) {
        return;  // The next batch tries again
    }

    const bool touched = (isTouched < kTouchStatusOff);

    for (uint32_t i = 0; i < ppgLength; ++i) {
        const uint32_t sample = ppgData[i * channelNum];  // channel 0
        HHRVProcess(touched ? 1 : 0, static_cast<float>(sample), kSamplePeriodMs);
        // One interval per detected beat. The batch buffer
        // (HHRVGetRRINum/HHRVGetRRIBuf) stayed empty in the emulator.
        if (HHRVGetOnlineRRIReportFlag() && mRrCount < skMaxRr) {
            mRr[mRrCount++] = HHRVGetOnlineRRI();
        }
        ++mSamples;
        if (!touched) {
            ++mUntouchedSamples;
        }
    }
}

Hrv::RrWindowStats PixArtHrvSession::finish()
{
    Hrv::RrWindowStats stats{};
    if (!mOpen) {
        return stats;
    }

    // PixArt's own figure, logged next to ours (0 in the emulator).
    const float pxRmssd = HHRVGetRMSSD();

    stats = Hrv::computeRrStats(mRr, mRrCount);

    // Mostly off the wrist: whatever was measured is not a night's HRV.
    if (mSamples == 0 || mUntouchedSamples * 2u > mSamples) {
        stats.valid = false;
    }

    LOG_INFO("HRV window: %u s, %u R-R, kept %u%%, RMSSD %u.%u ms (PixArt %d ms), valid %u\n",
             static_cast<unsigned>(mSamples / skSampleRateHz),
             static_cast<unsigned>(stats.beats),
             static_cast<unsigned>(stats.keptPct),
             static_cast<unsigned>(stats.rmssdX10 / 10u),
             static_cast<unsigned>(stats.rmssdX10 % 10u),
             static_cast<int>(pxRmssd),
             static_cast<unsigned>(stats.valid));
    Hrv::dbg("HRV win %us untouched %us rr %u kept %u%% rmssd %u meanRr %u valid %u",
             static_cast<unsigned>(mSamples / skSampleRateHz),
             static_cast<unsigned>(mUntouchedSamples / skSampleRateHz),
             static_cast<unsigned>(stats.beats),
             static_cast<unsigned>(stats.keptPct),
             static_cast<unsigned>(stats.rmssdX10 / 10u),
             static_cast<unsigned>(stats.meanRrMs),
             static_cast<unsigned>(stats.valid));

    // Test build 5b: the raw intervals of the window, in ms, 18 to a line,
    // to check the artefact filter and the time resolution offline.
    {
        constexpr size_t kPerLine = 18;
        char   line[kPerLine * 5u + 1u];
        size_t used = 0;
        for (size_t i = 0; i < mRrCount; ++i) {
            const float v  = mRr[i];
            unsigned    ms = 0;
            if (v >= 9999.0f) {
                ms = 9999u;
            } else if (v > 0.0f) {
                ms = static_cast<unsigned>(v + 0.5f);
            }
            const int n = std::snprintf(line + used, sizeof(line) - used, "%u ", ms);
            if (n > 0 && static_cast<size_t>(n) < sizeof(line) - used) {
                used += static_cast<size_t>(n);
            }
            if ((i % kPerLine) == kPerLine - 1u || i + 1u == mRrCount) {
                Hrv::dbg("RR %s", line);
                used = 0;
            }
        }
    }

    HHRVClose();
    std::free(mpAlgBuffer);
    mpAlgBuffer = nullptr;
    mOpen = false;
    mSamples = 0;
    mUntouchedSamples = 0;
    mRrCount = 0;
    return stats;
}

} // namespace Hardware
