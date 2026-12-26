/**
 ******************************************************************************
 * @file    PixArtHrvSession.hpp
 * @brief   Heart-rate-variability window on PixArt's HRV V3131 algorithm:
 *          opens the algorithm, feeds it the single-channel PPG of the HRV
 *          register profile, and at the end of the window reduces the R-R
 *          intervals it found to Hrv::RrWindowStats.
 *
 *          pxialg_hrv_v3.h has no documentation. The use below
 *          (sample-by-sample HHRVProcess() with the sample period in ms,
 *          one R-R interval read with HHRVGetOnlineRRI() whenever
 *          HHRVGetOnlineRRIReportFlag() is set) was worked out by running
 *          libuna_vendor.a in an ARM emulator on synthetic PPG with known
 *          intervals: RMSSD came out within 1-5 ms of the truth. Still to
 *          be checked on real PPG from the watch.
 ******************************************************************************
 */

#ifndef PIXART_HRV_SESSION_HPP
#define PIXART_HRV_SESSION_HPP

#include <cstddef>
#include <cstdint>

#include "Hrv/RrStats.hpp"

namespace Hardware {

class PixArtHrvSession
{
public:
    /// Sample rate of PAH831X_PPG_REG_SETTING_3.
    static constexpr uint32_t skSampleRateHz = 25;
    /// Longest window the algorithm's buffer is sized for.
    static constexpr uint32_t skMaxWindowSeconds = 300;

    /**
     * @brief   Feed one batch. The first batch after finish() opens a new
     *          window.
     * @param   ppgData     channelNum * ppgLength samples, channels interleaved;
     *                      only channel 0 is used
     * @param   isTouched   Touch status from the driver: 2 means no contact
     */
    void process(const uint32_t *ppgData, uint32_t ppgLength, uint8_t channelNum,
                 uint8_t isTouched);

    /// True while a window is open.
    bool isOpen() const { return mOpen; }

    /// Seconds of PPG fed into the open window.
    uint32_t seconds() const { return mSamples / skSampleRateHz; }

    /**
     * @brief   End the window, if one is open, release the algorithm's
     *          memory, and return its statistics. A window with no
     *          contact for most of its samples comes back invalid.
     */
    Hrv::RrWindowStats finish();

private:
    static constexpr size_t skMaxRr = 512;  // 5 min at 100 bpm, with margin

    void    *mpAlgBuffer = nullptr;
    bool     mOpen = false;
    uint32_t mSamples = 0;
    uint32_t mUntouchedSamples = 0;
    size_t   mRrCount = 0;
    float    mRr[skMaxRr] {};

    bool open();
};

} // namespace Hardware

#endif // PIXART_HRV_SESSION_HPP
