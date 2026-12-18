/**
 ******************************************************************************
 * @file    SleepHolds.hpp
 * @brief   Which apps hold the watch's sleep mode on.
 ******************************************************************************
 * An app holds sleep mode with REQUEST_SLEEP_MODE_SET on, and releases it with
 * the same request off or by stopping for any reason. Sleep mode stays on
 * while any app holds it (see SleepMode::applyHolds). This is only the set of
 * holders, by uapp id; the backend owns it and touches it from its own thread.
 *
 * A fixed table: a few apps at most will ever want this at once, and a full
 * table refuses the request rather than allocate.
 *
 * Plain data with no clock, lock or thread, so the host tests can drive it.
 ******************************************************************************
 */

#ifndef SLEEP_MODE_SLEEP_HOLDS_HPP
#define SLEEP_MODE_SLEEP_HOLDS_HPP

#include <cstdint>

namespace SleepMode
{

class Holds
{
public:
    /// Apps that can hold sleep mode at the same time.
    static constexpr uint8_t kMax = 8;

    /**
     * @brief   Take @p appId's hold.
     * @retval  'true' if the app holds it now, including when it already did;
     *          'false' only when the table is full.
     */
    bool add(uint64_t appId)
    {
        if (contains(appId)) {
            return true;
        }
        if (mCount >= kMax) {
            return false;
        }
        mIds[mCount++] = appId;
        return true;
    }

    /**
     * @brief   Release @p appId's hold.
     * @retval  'true' if it had one.
     */
    bool remove(uint64_t appId)
    {
        for (uint8_t i = 0; i < mCount; ++i) {
            if (mIds[i] == appId) {
                mIds[i] = mIds[--mCount];
                return true;
            }
        }
        return false;
    }

    bool contains(uint64_t appId) const
    {
        for (uint8_t i = 0; i < mCount; ++i) {
            if (mIds[i] == appId) {
                return true;
            }
        }
        return false;
    }

    /**
     * @brief   Release every hold whose app @p isRunning says has stopped.
     * @param   isRunning: called with each holder's uapp id.
     * @retval  How many holds were released.
     */
    template <typename F>
    uint8_t releaseStopped(F isRunning)
    {
        uint8_t released = 0;
        for (uint8_t i = 0; i < mCount; ) {
            if (isRunning(mIds[i])) {
                ++i;
            } else {
                mIds[i] = mIds[--mCount];
                ++released;
            }
        }
        return released;
    }

    void clear() { mCount = 0; }

    uint8_t count() const { return mCount; }
    bool any() const { return mCount != 0; }

private:
    uint64_t mIds[kMax] {};
    uint8_t  mCount = 0;
};

} // namespace SleepMode

#endif // SLEEP_MODE_SLEEP_HOLDS_HPP
