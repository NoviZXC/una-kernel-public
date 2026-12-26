/**
 * @file FsmHrvWindow_test.cpp
 * @brief The Activity FSM opens overnight HRV windows only when the wearer
 *        is still, at night, and not while an HR probe runs; and always
 *        closes them when leaving STATIONARY.
 */

#include <gtest/gtest.h>

#include "Activity/Fsm.hpp"
#include "Activity/FsmInterfaces.hpp"

#include <array>

using Activity::Fsm;
using Activity::FsmSensor;

namespace {

struct FakeFeatures : Activity::IFeatureSource
{
    uint32_t now      = 1000;
    bool     touch    = true;
    bool     motion   = false;
    bool     sustained = true;  // false: a bump, motionRaw without isMotion(30)
    uint32_t quietSec = 0;     // seconds without motion
    uint32_t steps    = 0;
    bool     hrValid  = true;
    int32_t  minute   = 2 * 60;  // 02:00
    uint32_t hrv      = 0;

    uint32_t nowMs() const override { return now; }
    uint32_t stepsLastMinute() const override { return steps; }
    bool     isHrValidLastMinute() const override { return hrValid; }
    bool     isActuallyTouched() const override { return touch; }
    bool     isMotion(uint32_t sec) const override { return motion && sustained && sec > 0; }
    bool     isNoMotion(uint32_t sec) const override { return !motion && quietSec >= sec; }
    bool     touchRaw() const override { return touch; }
    bool     motionRaw() const override { return motion; }
    int32_t  localMinuteOfDay() const override { return minute; }
    uint32_t hrvWindowsSinceBoot() const override { return hrv; }
};

struct FakeSensors : Activity::ISensorControl
{
    std::array<bool, static_cast<size_t>(FsmSensor::COUNT)> on{};
    int hrvOpens = 0;

    void connect(FsmSensor s) override
    {
        if (s == FsmSensor::HRV && !on[static_cast<size_t>(s)]) {
            ++hrvOpens;
        }
        on[static_cast<size_t>(s)] = true;
    }
    void disconnect(FsmSensor s) override { on[static_cast<size_t>(s)] = false; }
    bool isConnected(FsmSensor s) override { return on[static_cast<size_t>(s)]; }
    bool hrv() const { return on[static_cast<size_t>(FsmSensor::HRV)]; }
    bool hr() const { return on[static_cast<size_t>(FsmSensor::HR)]; }
};

class FsmHrv : public ::testing::Test
{
protected:
    FakeFeatures f;
    FakeSensors  s;
    Fsm          fsm{f, s};

    void advance(uint32_t ms)
    {
        f.now      += ms;
        f.quietSec += ms / 1000u;
        fsm.tick();
    }

    /// IDLE -> UNWORN -> (moving) LIGHT_ACTIVE -> (still 3 min) STATIONARY.
    void reachStationary()
    {
        f.motion = true;   // UNWORN needs touch && motion
        fsm.tick();
        fsm.tick();
        f.motion   = false;
        f.quietSec = 200;
        f.now     += 30 * 1000;
        fsm.tick();
        ASSERT_EQ(fsm.current(), Fsm::State::STATIONARY);
    }

    /// STATIONARY with no HR probe in flight (entry closes the probe
    /// LIGHT_ACTIVE opened; the next one is due 5 min later).
    void reachStationaryWithNoProbe()
    {
        reachStationary();
        ASSERT_FALSE(s.hr());
    }
};

} // namespace

TEST(FsmHrvNight, NightRangeWrapsMidnight)
{
    EXPECT_TRUE(Fsm::isHrvNight(22 * 60));
    EXPECT_TRUE(Fsm::isHrvNight(0));
    EXPECT_TRUE(Fsm::isHrvNight(7 * 60 + 59));
    EXPECT_FALSE(Fsm::isHrvNight(8 * 60));
    EXPECT_FALSE(Fsm::isHrvNight(15 * 60));
    EXPECT_FALSE(Fsm::isHrvNight(-1));  // clock not set
}

TEST_F(FsmHrv, OpensAfterFiveQuietMinutesAtNight)
{
    reachStationaryWithNoProbe();
    f.quietSec = 4 * 60;
    advance(30 * 1000);   // 4.5 min quiet
    EXPECT_FALSE(s.hrv());

    advance(60 * 1000);   // 5.5 min quiet
    EXPECT_TRUE(s.hrv());
    EXPECT_FALSE(s.hr());
}

TEST_F(FsmHrv, NeverOpensInTheDaytimeOrWithoutAClock)
{
    reachStationaryWithNoProbe();
    f.quietSec = 60 * 60;

    f.minute = 14 * 60;
    advance(30 * 1000);
    EXPECT_FALSE(s.hrv());

    f.minute = -1;
    advance(30 * 1000);
    EXPECT_FALSE(s.hrv());
}

TEST_F(FsmHrv, ClosesWhenTheWindowIsReportedAndWaitsTenMinutes)
{
    reachStationaryWithNoProbe();
    f.quietSec = 20 * 60;
    advance(30 * 1000);
    ASSERT_TRUE(s.hrv());

    advance(90 * 1000);
    EXPECT_TRUE(s.hrv());   // no window reported yet

    f.hrv = 1;              // the kernel reported the 3-minute window
    advance(30 * 1000);
    EXPECT_FALSE(s.hrv());

    // HR probes resume; no new window for 10 min from the last opening
    // (2.5 min have passed since it opened).
    const uint32_t opened = f.now - 150 * 1000;
    while (f.now - opened < 9 * 60 * 1000) {
        advance(30 * 1000);
        EXPECT_FALSE(s.hrv());
        if (s.hr()) {
            advance(30 * 1000);  // let the probe end
        }
    }
    EXPECT_EQ(s.hrvOpens, 1);

    // Past 10 min, the next one opens once no probe is running.
    for (int i = 0; i < 8 && !s.hrv(); ++i) {
        advance(30 * 1000);
    }
    EXPECT_TRUE(s.hrv());
    EXPECT_EQ(s.hrvOpens, 2);
}

TEST_F(FsmHrv, HardCapClosesAWindowThatNeverReports)
{
    reachStationaryWithNoProbe();
    f.quietSec = 20 * 60;
    advance(30 * 1000);
    ASSERT_TRUE(s.hrv());

    for (int i = 0; i < 8; ++i) {
        advance(30 * 1000);
    }
    EXPECT_FALSE(s.hrv());
}

TEST_F(FsmHrv, MovementClosesTheWindowByLeavingStationary)
{
    reachStationaryWithNoProbe();
    f.quietSec = 20 * 60;
    advance(30 * 1000);
    ASSERT_TRUE(s.hrv());

    f.motion   = true;
    f.quietSec = 0;
    f.now     += 30 * 1000;
    fsm.tick();
    EXPECT_NE(fsm.current(), Fsm::State::STATIONARY);
    EXPECT_FALSE(s.hrv());
}

TEST_F(FsmHrv, DoesNotOpenWhileAnHrProbeRuns)
{
    reachStationaryWithNoProbe();
    s.on[static_cast<size_t>(FsmSensor::HR)] = true;  // a probe is running
    f.hrValid  = false;                                // and has no reading yet
    f.quietSec = 20 * 60;
    f.now     += 10 * 1000;
    fsm.tick();
    EXPECT_FALSE(s.hrv());
}

TEST_F(FsmHrv, TouchLossDuringTheWindowDoesNotEndIt)
{
    reachStationaryWithNoProbe();
    f.quietSec = 20 * 60;
    advance(30 * 1000);
    ASSERT_TRUE(s.hrv());

    // The HRV profile may stop reporting touch; the window runs on.
    f.touch = false;
    advance(90 * 1000);
    EXPECT_EQ(fsm.current(), Fsm::State::STATIONARY);
    EXPECT_TRUE(s.hrv());
}

TEST_F(FsmHrv, NoHrDuringTheWindowIsNotReadAsAFakeTouch)
{
    reachStationaryWithNoProbe();
    f.quietSec = 14 * 60;
    f.hrValid  = false;
    advance(30 * 1000);
    ASSERT_TRUE(s.hrv());
    advance(90 * 1000);     // past the 15-min fake-touch threshold
    EXPECT_EQ(fsm.current(), Fsm::State::STATIONARY);
}

TEST_F(FsmHrv, AnUnwornWatchStillLeavesStationaryAfterTheGrace)
{
    reachStationaryWithNoProbe();
    f.quietSec = 20 * 60;
    advance(30 * 1000);
    ASSERT_TRUE(s.hrv());

    f.touch = false;
    for (int i = 0; i < 20; ++i) {   // 10 min
        advance(30 * 1000);
    }
    EXPECT_NE(fsm.current(), Fsm::State::STATIONARY);
    EXPECT_FALSE(s.hrv());
}

// --- Test build 8: the fake-touch exit needs 15 min without a valid HR ------

TEST_F(FsmHrv, AStillWearerWithValidProbesStaysStationary)
{
    reachStationaryWithNoProbe();
    f.minute = 14 * 60;      // daytime: no HRV window, so no grace
    // Valid for one tick every 5 min, as a probe leaves it; 40 min still.
    for (int i = 0; i < 80; ++i) {
        f.hrValid = (i % 10) == 0;
        advance(30 * 1000);
        ASSERT_EQ(fsm.current(), Fsm::State::STATIONARY) << "tick " << i;
    }
}

TEST_F(FsmHrv, OneFailedProbeIsNotAnUnwornWatch)
{
    reachStationaryWithNoProbe();
    f.minute   = 14 * 60;
    f.quietSec = 20 * 60;
    f.hrValid  = true;
    advance(30 * 1000);
    f.hrValid  = false;
    for (int i = 0; i < 22; ++i) {   // 11 min without a valid reading
        advance(30 * 1000);
    }
    EXPECT_EQ(fsm.current(), Fsm::State::STATIONARY);
}

TEST_F(FsmHrv, FifteenMinutesWithoutValidHrIsAnUnwornWatch)
{
    reachStationaryWithNoProbe();
    f.minute   = 14 * 60;
    f.quietSec = 20 * 60;
    f.hrValid  = true;
    advance(30 * 1000);
    f.hrValid  = false;
    for (int i = 0; i < 30; ++i) {   // 15 min: still within the limit
        advance(30 * 1000);
    }
    EXPECT_EQ(fsm.current(), Fsm::State::STATIONARY);
    advance(30 * 1000);
    EXPECT_EQ(fsm.current(), Fsm::State::UNWORN);
}

TEST_F(FsmHrv, AWatchThatNeverHadAValidHrLeavesAfterFifteenQuietMinutes)
{
    // On a table with something against the sensor, then a bump.
    f.hrValid   = false;
    f.motion    = true;
    f.sustained = false;
    fsm.tick();              // IDLE -> UNWORN -> STATIONARY on touch + motion
    ASSERT_EQ(fsm.current(), Fsm::State::STATIONARY);
    f.minute   = 14 * 60;
    f.motion   = false;
    f.quietSec = 14 * 60;
    advance(30 * 1000);
    EXPECT_EQ(fsm.current(), Fsm::State::STATIONARY);
    advance(30 * 1000);
    EXPECT_EQ(fsm.current(), Fsm::State::UNWORN);
}

