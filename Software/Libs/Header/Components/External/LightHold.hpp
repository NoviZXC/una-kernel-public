/**
 ******************************************************************************
 * @file    LightHold.hpp
 * @brief   Keeps a backlight request from cutting a longer one short.
 ******************************************************************************
 *
 ******************************************************************************
 */

#ifndef __COMPONENT_LIGHT_HOLD_HPP
#define __COMPONENT_LIGHT_HOLD_HPP

#include <cstdint>

/**
 * @brief   Decides whether a new backlight request restarts the off-timer.
 *
 *          Every source of light asks for its own time: a button and the
 *          wrist gesture for the Backlight timeout, a notification for its
 *          own setting, an error for 750 ms. The timer is restarted by each
 *          request, so a short one arriving while a long one runs used to
 *          end the light early: a notification lit for 10 s went dark after
 *          5 when the wrist turned to read it. A request that would end
 *          before the light already promised is now left out.
 *
 *          Times are in one unit of the caller's choice (kernel ticks in
 *          Backlight); the arithmetic survives the counter wrapping.
 */
class LightHold {

public:

    /**
     * @brief   A request to light for 'timeout' from 'now'.
     * @param   now: current time.
     * @param   timeout: how long this request wants the light, > 0.
     * @param   running: the off-timer is running (the light is on and will
     *          go off by itself).
     * @retval  'true' - restart the timer with 'timeout'. 'false' - the
     *          light already lasts longer than that, leave the timer alone.
     */
    bool request(uint32_t now, uint32_t timeout, bool running)
    {
        const uint32_t end = now + timeout;

        if (running && static_cast<int32_t>(mEnd - end) > 0) {
            return false;
        }

        mEnd = end;
        return true;
    }

private:

    // When the running timer turns the light off. Only meaningful while the
    // timer runs, which the caller reports.
    uint32_t mEnd = 0;

};

#endif /* __COMPONENT_LIGHT_HOLD_HPP */
