/**
 ******************************************************************************
 * @file    SleepSchedule.hpp
 * @brief   Sleep mode: what it changes, and when the schedule switches it.
 ******************************************************************************
 * Sleep mode turns lift-to-wake off and mutes alerts; lift-to-wake also needs
 * the Gesture setting on. Sleep mode is switched by hand
 * from the top menu, or by a per-day schedule of sleep windows.
 *
 * The schedule acts on its own transitions only. Sleep mode follows it when the
 * schedule's answer changes -- a window starts or ends, the schedule is enabled,
 * or a window is edited across the current time -- and not otherwise. So a
 * change made by hand holds until the next time the schedule changes its mind.
 * WatchSettingsLocal::Sleep::scheduledActive records the last answer, and is
 * persisted with the rest, so a reboot inside a window does not count as one
 * starting.
 *
 * Apps can also hold sleep mode on (REQUEST_SLEEP_MODE_SET), for example for a
 * nap. Holds do not change what the user or the schedule wants; sleep mode is
 * on while either wants it or any app holds it, and Sleep::heldByApps marks
 * the case where only the holds keep it on. When the last hold goes, sleep
 * mode returns to what the user or the schedule wants, including a change made
 * meanwhile. Which apps hold it is the backend's (Backend::mSleepHolds); here
 * it is only "any" or "none".
 *
 * Pure functions over WatchSettingsLocal, so the host tests can drive them.
 ******************************************************************************
 */

#ifndef SLEEP_MODE_SLEEP_SCHEDULE_HPP
#define SLEEP_MODE_SLEEP_SCHEDULE_HPP

#include <cstdint>

// By relative path: the GUI simulator uses this too, and does not carry
// Components/Shared on its include path.
#include "../Shared/WatchSettingsLocal.hpp"

namespace SleepMode
{

using Sleep = WatchSettingsLocal::Sleep;

/**
 * @brief   Day index into Sleep::days from a struct tm weekday.
 * @param   tmWday: 0 for Sunday to 6 for Saturday, as std::tm::tm_wday.
 * @retval  0 for Monday to 6 for Sunday.
 */
constexpr uint8_t dayFromTmWday(int tmWday)
{
    return static_cast<uint8_t>((tmWday + 6) % 7);
}

/**
 * @brief   Whether a sleep window covers a local time.
 * @param   sleep: The windows; whether the schedule is enabled is not looked at.
 * @param   day: 0 for Monday to 6 for Sunday.
 * @param   minute: Minutes after local midnight, below Sleep::kMinutesPerDay.
 * @retval  'true' if today's window, or yesterday's running past midnight,
 *          covers the time.
 */
inline bool inWindow(const Sleep &sleep, uint8_t day, uint16_t minute)
{
    const Sleep::Window &today = sleep.days[day % Sleep::kDays];
    if (today.startMin < today.endMin) {
        if (minute >= today.startMin && minute < today.endMin) {
            return true;
        }
    } else if (today.startMin > today.endMin) {
        // Runs past midnight: today only holds the part before it.
        if (minute >= today.startMin) {
            return true;
        }
    }

    const Sleep::Window &yesterday =
            sleep.days[(day + Sleep::kDays - 1) % Sleep::kDays];
    return (yesterday.startMin > yesterday.endMin && minute < yesterday.endMin);
}

/**
 * @brief   Whether lift-to-wake should be running.
 * @retval  'true' when the Gesture setting is on and sleep mode is off.
 */
inline bool liftToWake(const WatchSettingsLocal &settings)
{
    return settings.backlight.gesture && !settings.sleep.active;
}

/**
 * @brief   Start or end sleep mode.
 * @details Starting mutes alerts, keeping what the mute was to put back at the
 *          end. Asking for the state it is already in changes nothing, so the
 *          mute kept at the start is not overwritten by one taken mid-sleep.
 * @retval  'true' if the settings changed.
 */
inline bool set(WatchSettingsLocal &settings, bool on)
{
    Sleep &sleep = settings.sleep;
    if (sleep.active == on) {
        return false;
    }

    if (on) {
        sleep.alertsMutedBefore = settings.alertMutedFlag;
        settings.alertMutedFlag = true;
    } else {
        settings.alertMutedFlag = sleep.alertsMutedBefore;
    }
    sleep.active = on;
    return true;
}

/**
 * @brief   Sleep mode as the user or the schedule last left it, apart from
 *          app holds.
 */
inline bool wanted(const WatchSettingsLocal &settings)
{
    return settings.sleep.active && !settings.sleep.heldByApps;
}

/**
 * @brief   Set what the user or the schedule wants, with the app holds.
 * @details Sleep mode is on when @p on is, or when @p held; heldByApps marks
 *          the second case alone. Going from held to wanted (or back) keeps
 *          the mute taken when sleep mode started, since it never ended.
 * @param   on: what the user or the schedule wants.
 * @param   held: whether any app holds sleep mode.
 * @retval  'true' if the settings changed.
 */
inline bool setWanted(WatchSettingsLocal &settings, bool on, bool held)
{
    bool changed = set(settings, on || held);

    const bool onlyHeld = held && !on;
    if (settings.sleep.heldByApps != onlyHeld) {
        settings.sleep.heldByApps = onlyHeld;
        changed = true;
    }
    return changed;
}

/**
 * @brief   Apply a change in the app holds: the first hold turns sleep mode
 *          on if it was off, the last one going puts back what the user or
 *          the schedule wants.
 * @retval  'true' if the settings changed.
 */
inline bool applyHolds(WatchSettingsLocal &settings, bool held)
{
    return setWanted(settings, wanted(settings), held);
}

/**
 * @brief   Let the schedule act at a local time.
 * @details Sleep mode follows the schedule only when the schedule's answer
 *          differs from the one it last gave. A disabled schedule answers
 *          "awake" but never ends sleep mode: turning it off leaves the state
 *          where it is, and the top menu switches it from there.
 *          A window that ends while an app holds sleep mode leaves it on
 *          until the hold goes.
 * @param   day: 0 for Monday to 6 for Sunday.
 * @param   minute: Minutes after local midnight.
 * @param   held: whether any app holds sleep mode.
 * @retval  'true' if the settings changed and want saving.
 */
inline bool evaluate(WatchSettingsLocal &settings, uint8_t day, uint16_t minute,
                     bool held = false)
{
    Sleep &sleep = settings.sleep;
    const bool want = sleep.schedule && inWindow(sleep, day, minute);
    if (want == sleep.scheduledActive) {
        return false;
    }

    sleep.scheduledActive = want;
    if (sleep.schedule) {
        setWanted(settings, want, held);
    }
    return true;
}

/**
 * @brief   Merge a copy of the settings from the GUI with the backend's own.
 * @details The GUI saves the whole struct, from a copy that may predate the
 *          backend's last change of sleep state. Sleep state and the alert
 *          mute that goes with it are the backend's, so they are kept from
 *          @p current: an unrelated save (the Gesture toggle, say) from a copy
 *          made before sleep mode muted alerts must not unmute them. The top
 *          menu's mute switch says what it wants with its own event
 *          (G2BEvent::AlertMuteSet). Everything else is taken from @p incoming.
 * @retval  The settings to save.
 */
inline WatchSettingsLocal mergeFromGui(const WatchSettingsLocal &current,
                                       const WatchSettingsLocal &incoming)
{
    WatchSettingsLocal merged = incoming;
    merged.sleep.active            = current.sleep.active;
    merged.sleep.scheduledActive   = current.sleep.scheduledActive;
    merged.sleep.alertsMutedBefore = current.sleep.alertsMutedBefore;
    merged.sleep.heldByApps        = current.sleep.heldByApps;
    merged.alertMutedFlag          = current.alertMutedFlag;
    return merged;
}

} // namespace SleepMode

#endif // SLEEP_MODE_SLEEP_SCHEDULE_HPP
