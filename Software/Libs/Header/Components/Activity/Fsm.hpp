/**
 ******************************************************************************
 * @file    Fsm.hpp
 * @brief   Activity finite state machine for the Daily Health subsystem.
 *
 *          Drives sensor activation policy based on touch/motion/steps/HR
 *          features. Talks to the data layer only via IFeatureSource and
 *          ISensorControl - has no knowledge of concrete sensor drivers.
 *
 *  ============================================================================
 *  STATE OVERVIEW
 *  ============================================================================
 *
 *  Per-state sensor map and timer-based transitions. "burst" means
 *  periodic-on for a short probe (see tickHrProbe and skHrProbe*Ms);
 *  "continuous" means held on while the state is active.
 *
 *  +---------------+--------------------------------------------------------+
 *  | State         | Sensors                                                |
 *  +---------------+--------------------------------------------------------+
 *  | IDLE          | all OFF (entry pass - disconnects everything, then    |
 *  |               | unconditionally advances to UNWORN on the next tick). |
 *  +---------------+--------------------------------------------------------+
 *  | UNWORN        | Touch ON, Motion ON                                   |
 *  |               | Pedo / HR / Floor OFF                                 |
 *  |               | (No contact => no use for steps or HR.)                |
 *  +---------------+--------------------------------------------------------+
 *  | STATIONARY    | Touch ON, Motion ON, Pedo ON                          |
 *  |               | HR burst (period skHrPeriodStationaryMs ~ 5 min,      |
 *  |               |   probe skHrProbeMin..skHrProbeMaxMs ~ 20-45 s,       |
 *  |               |   adaptive early-exit on isHrValidLastMinute)         |
 *  |               | Floor OFF                                             |
 *  +---------------+--------------------------------------------------------+
 *  | LIGHT_ACTIVE  | Touch ON, Motion ON, Pedo ON                          |
 *  |               | HR burst (period skHrPeriodLightActiveMs ~ 2 min,     |
 *  |               |   same probe sizing as STATIONARY)                    |
 *  |               | Floor OFF                                             |
 *  +---------------+--------------------------------------------------------+
 *  | ACTIVE        | Touch ON, Motion ON, Pedo ON,                         |
 *  |               | HR continuous, Floor ON                               |
 *  +---------------+--------------------------------------------------------+
 *
 *  The ActivityTracker (active-minutes aggregator) is not part of this
 *  state map: it runs continuously inside FeatureCenter, fed by the
 *  same motion + step streams the FSM already needs.
 *
 *  ============================================================================
 *  TRANSITIONS
 *  ============================================================================
 *
 *  Symbols:
 *    touch       = mFeatures.touchRaw()
 *    motion      = mFeatures.motionRaw()
 *    !touched(N) = !mFeatures.isActuallyTouched()  AND in-state >= N s
 *    noMotion(N) = mFeatures.isNoMotion(N seconds)
 *    isMotion(N) = mFeatures.isMotion(N seconds)
 *    steps       = mFeatures.stepsLastMinute()
 *    hrValid     = mFeatures.isHrValidLastMinute()
 *
 *  IDLE          -> UNWORN         : unconditional after IDLE-enter pass.
 *
 *  UNWORN        -> STATIONARY     : touch && motion.
 *
 *  STATIONARY    -> UNWORN         : !touched(60)  OR
 *                                   touch && noMotion(15*60) && steps==0
 *                                                 && !hrValid       (fake-touch).
 *  STATIONARY    -> LIGHT_ACTIVE   : touch && (isMotion(30) || steps > 0).
 *
 *  LIGHT_ACTIVE  -> UNWORN         : !touched(60)  OR
 *                                   touch && noMotion(180) && steps==0
 *                                                 && !hrValid       (fake-touch).
 *  LIGHT_ACTIVE  -> STATIONARY     : touch && noMotion(180) && steps==0
 *                                                 && hrValid (settled).
 *  LIGHT_ACTIVE  -> ACTIVE         : touch && steps >= 20.
 *
 *  ACTIVE        -> UNWORN         : !touched(60)  OR
 *                                   touch && noMotion(180) && steps==0
 *                                                 && !hrValid       (fake-touch).
 *  ACTIVE        -> LIGHT_ACTIVE   : touch && steps < 20 && in-state >= 120 s
 *                                   (covers slow-down and full stop).
 *
 *  ============================================================================
 *  WAKE-UP
 *  ============================================================================
 *
 *  Activity::Service ticks the FSM on a coarse periodic timer (~30 s). Touch
 *  and motion *rising* edges from FeatureCenter post an extra tick via
 *  IFsmTrigger so wear-detect transitions feel immediate. Falling
 *  edges and step events ride the next periodic tick - none of the
 *  transitions above shorten on a falling edge.
 ******************************************************************************
 */

#ifndef COMPONENT_ACTIVITY_FSM_HPP
#define COMPONENT_ACTIVITY_FSM_HPP

#include <array>
#include <cstdint>
#include <cstddef>

#include "Activity/FsmInterfaces.hpp"

namespace Activity
{

class Fsm
{
public:
    enum class State : uint8_t
    {
        IDLE = 0,      // All sensors off
        UNWORN,        // Watch not on wrist
        STATIONARY,    // On wrist, no movement
        LIGHT_ACTIVE,  // On wrist, occasional movement
        ACTIVE,        // Walking or significant activity
        COUNT
    };

    Fsm(IFeatureSource& features, ISensorControl& sensors);

    /**
     * @brief Reset state machine to IDLE without touching sensors.
     *
     * The next @ref tick from IDLE will run the IDLE-enter handler
     * (disconnects all sensors) and then advance to UNWORN. Useful when
     * the owner re-initialises the subsystem and wants a clean slate.
     */
    void reset();

    /**
     * @brief Run one FSM cycle. Must be called from a single task
     *        (the Daily Health Manager thread).
     */
    void tick();

    State current() const { return mState; }

private:
    using Handler = State (Fsm::*)();

    IFeatureSource&  mFeatures;
    ISensorControl&  mSensors;

    State    mState;
    uint32_t mStateTimestamp;
    bool     mStateInit;
    uint32_t mHRMeasurementStartTime;

    static const std::array<Handler, static_cast<size_t>(State::COUNT)> kStateTable;

    State stateIdle();
    State stateUnworn();
    State stateStationary();
    State stateLightActive();
    State stateActive();

    bool isTimeInState(uint32_t sec) const;

    /**
     * @brief Periodic HR probe scheduler.
     *
     * Manages connect/disconnect of the HR sensor for states where HR
     * is sampled in bursts (STATIONARY, LIGHT_ACTIVE) instead of being
     * continuously on. The probe runs for at least @ref skHrProbeMinMs
     * (PPG settle time) and is cut short the moment the tracker reports
     * a valid trailing-minute window - typically saving 15-25 s per
     * burst when the SensorLayer already keeps PPG warm. A hard cap of
     * @ref skHrProbeMaxMs guards against the rare case where validity
     * never converges.
     *
     * @param periodMs  Time between burst starts.
     */
    void tickHrProbe(uint32_t periodMs);

    /// Burst cadence per state - cheaper periods where the user is
    /// less likely to want a fresh reading right now.
    static constexpr uint32_t skHrPeriodStationaryMs   = 5u * 60u * 1000u;
    static constexpr uint32_t skHrPeriodLightActiveMs  = 2u * 60u * 1000u;

    /// Adaptive HR probe duration: at least the PPG settle time, at
    /// most a hard cap. Inside the window the probe stops as soon as
    /// IFeatureSource::isHrValidLastMinute() reports valid data.
    ///
    /// Note on granularity: the probe is only re-evaluated on FSM
    /// ticks (skFsmTickMs in Manager, currently 30 s). The effective
    /// stop boundary is therefore quantised - a probe whose ideal
    /// stop falls between two ticks runs until the next one. Worst
    /// case actual probe duration is roughly skHrProbeMaxMs +
    /// fsm_tick_period; not worth adding a dedicated timer for, but
    /// keep it in mind if the cadence is ever changed.
    static constexpr uint32_t skHrProbeMinMs = 20u * 1000u;
    static constexpr uint32_t skHrProbeMaxMs = 45u * 1000u;

public:
    /**
     * Overnight HRV windows (STATIONARY only). A window opens when:
     *  - the local time is in [skHrvNightStartMin, skHrvNightEndMin),
     *  - there has been no motion for skHrvQuietSec,
     *  - no HR probe is running (the two use different optical profiles),
     *  - and skHrvPeriodMs has passed since the last window opened.
     * It closes when the kernel reports the window (one per 3 min of
     * PPG), after skHrvWindowMaxMs at the latest, or when the state is
     * left. While it is open the 5-minute HR probe is paused.
     */
    static constexpr int32_t  skHrvNightStartMin = 22 * 60;
    static constexpr int32_t  skHrvNightEndMin   = 8 * 60;
    // One window per 10 min, as on the test night of 6-7 Dec, which gave
    // valid windows through the night (3 min still then). 5 min still
    // keeps a short pause while awake in bed from opening one.
    static constexpr uint32_t skHrvQuietSec      = 5u * 60u;
    static constexpr uint32_t skHrvPeriodMs      = 10u * 60u * 1000u;
    static constexpr uint32_t skHrvWindowMaxMs   = 4u * 60u * 1000u;
    /// After a window opens, the wear checks that rely on optical touch
    /// and HR are suspended this long: the HRV profile reports neither
    /// the way the HR profile does. Movement still ends the window.
    static constexpr uint32_t skHrvWearGraceMs   = 6u * 60u * 1000u;

    /// True if @p minuteOfDay (-1 = clock not set) is in the night range.
    /// In test mode any set time counts.
    static bool isHrvNight(int32_t minuteOfDay);

    /**
     * TEST BUILD: windows at any hour once the clock is set, after
     * skHrvTestQuietSec still, at most one per skHrvTestPeriodMs - so a
     * window can be checked during the day, sitting at a desk.
     */
    static void setHrvTestMode(bool on) { sHrvTestMode = on; }
    static constexpr uint32_t skHrvTestQuietSec  = 3u * 60u;
    static constexpr uint32_t skHrvTestPeriodMs  = 10u * 60u * 1000u;

private:
    /// Open or close the overnight HRV window; called from STATIONARY.
    /// Returns true while a window is open.
    bool tickHrvWindow();
    /// Close the HRV window if one is open (leaving STATIONARY).
    void endHrvWindow();

    uint32_t mHrvWindowStartTime = 0;
    bool     mHrvEverOpened      = false;
    uint32_t mHrvWindowsAtStart  = 0;
    static inline bool sHrvTestMode = false;
    /// Why the last tick did not open a window (trace only).
    uint8_t  mHrvBlock           = 0xFF;

    /// True while a window is open or skHrvWearGraceMs after it opened.
    bool inHrvWearGrace() const;

    /// Test build 8. Time of the last tick that saw a valid HR. The
    /// fake-touch exit of STATIONARY used isHrValidLastMinute(), which is
    /// false from one minute after each 5-minute probe: a wearer who lay
    /// still for 15 min was read as an unworn watch even though every
    /// probe was valid (seen two or three times a night). It now needs
    /// skHrUnconfirmedMs without any valid probe, i.e. three in a row.
    static constexpr uint32_t skHrUnconfirmedMs = 15u * 60u * 1000u;
    uint32_t mHrConfirmedTime = 0;
    bool     mHrEverConfirmed = false;
    bool     isHrUnconfirmed() const;
};

} // namespace Activity

#endif // COMPONENT_ACTIVITY_FSM_HPP
