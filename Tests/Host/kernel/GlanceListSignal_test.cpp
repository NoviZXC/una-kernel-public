/**
 * Host unit tests for App::GlanceListSignal -- what turns glance apps' reports
 * into lists for the Glances screen.
 *
 * Two things can go wrong, and they pull in opposite directions. Lists can
 * pile up: the GUI takes one backend event per frame, so every extra list in
 * its queue is a frame of stale data and a slot the user's input needs. Or a
 * report can be lost: an app sends its first real value, nothing asks for a
 * list, and the screen shows the placeholder until something else happens to
 * change. The single-threaded tests walk each step of the hand-off; the last
 * test runs it on real threads and checks both at once.
 */

#include <atomic>
#include <chrono>
#include <condition_variable>
#include <cstdint>
#include <deque>
#include <mutex>
#include <thread>
#include <vector>

#include <gtest/gtest.h>

#include "App/GlanceListSignal.hpp"

namespace {

using App::GlanceListSignal;

TEST(GlanceListSignal, FirstReportAsksForAList)
{
    GlanceListSignal s;
    EXPECT_TRUE(s.markDirty(s.visit()));
    EXPECT_TRUE(s.inFlight());
}

// Several apps reporting before the list is built: one list, not several.
TEST(GlanceListSignal, ReportsWhileInFlightAreCoalesced)
{
    GlanceListSignal s;
    ASSERT_TRUE(s.markDirty(s.visit()));
    EXPECT_FALSE(s.markDirty(s.visit()));
    EXPECT_FALSE(s.markDirty(s.visit()));
    s.beginBuild(s.visit());
    EXPECT_FALSE(s.markDirty(s.visit())) << "the list is still waiting for the GUI";
}

// Reported after the list was built: the GUI taking it asks for the next.
TEST(GlanceListSignal, ReportAfterTheBuildIsDeliveredNext)
{
    GlanceListSignal s;
    ASSERT_TRUE(s.markDirty(s.visit()));
    s.beginBuild(s.visit());
    EXPECT_FALSE(s.markDirty(s.visit()));
    EXPECT_TRUE(s.delivered(s.visit()));
    EXPECT_TRUE(s.inFlight());
    s.beginBuild(s.visit());
    EXPECT_FALSE(s.delivered(s.visit())) << "nothing new since the second build";
    EXPECT_FALSE(s.inFlight());
}

// Reported before the build read the data: that list already holds it.
TEST(GlanceListSignal, ReportBeforeTheBuildNeedsNoSecondList)
{
    GlanceListSignal s;
    ASSERT_TRUE(s.markDirty(s.visit()));
    EXPECT_FALSE(s.markDirty(s.visit()));
    s.beginBuild(s.visit());
    EXPECT_FALSE(s.delivered(s.visit()));
}

TEST(GlanceListSignal, ReportAfterDeliveryAsksAgain)
{
    GlanceListSignal s;
    ASSERT_TRUE(s.markDirty(s.visit()));
    s.beginBuild(s.visit());
    ASSERT_FALSE(s.delivered(s.visit()));
    EXPECT_TRUE(s.markDirty(s.visit()));
}

// A post dropped on a full queue is not the end of it: the state stays
// dirty, and the next report asks again.
TEST(GlanceListSignal, FailedPostIsRecoveredByTheNextReport)
{
    GlanceListSignal s;
    ASSERT_TRUE(s.markDirty(s.visit()));
    s.postFailed(s.visit());
    EXPECT_FALSE(s.inFlight());
    EXPECT_TRUE(s.dirty());
    EXPECT_TRUE(s.markDirty(s.visit()));
}

// A list built, then not sent: what it held is still unseen.
TEST(GlanceListSignal, ListNotSentStaysDirty)
{
    GlanceListSignal s;
    ASSERT_TRUE(s.markDirty(s.visit()));
    s.beginBuild(s.visit());
    EXPECT_FALSE(s.dirty());
    s.postFailed(s.visit());
    EXPECT_FALSE(s.inFlight());
    EXPECT_TRUE(s.dirty());
}

TEST(GlanceListSignal, ResetForgetsEverything)
{
    GlanceListSignal s;
    ASSERT_TRUE(s.markDirty(s.visit()));
    s.reset();
    EXPECT_FALSE(s.inFlight());
    EXPECT_FALSE(s.dirty());
    EXPECT_TRUE(s.markDirty(s.visit()));
}

// A new visit starts clean, and nothing named for the last one reaches it.
TEST(GlanceListSignal, ResetStartsANewVisit)
{
    GlanceListSignal s;
    const uint32_t first = s.visit();
    ASSERT_TRUE(s.markDirty(first));
    s.reset();
    EXPECT_NE(s.visit(), first);
}

// The last visit's list, taken by the GUI after the screen reopened, leaves
// the new visit's list in flight, so a report still waits for that one.
TEST(GlanceListSignal, OldListTakenLeavesTheNewVisitsInFlight)
{
    GlanceListSignal s;
    const uint32_t old = s.visit();
    ASSERT_TRUE(s.markDirty(old));
    s.beginBuild(old);
    EXPECT_FALSE(s.markDirty(old)) << "reported after the old list was built";

    s.reset();    // closed
    s.reset();    // open again
    const uint32_t now = s.visit();
    ASSERT_TRUE(s.markDirty(now));
    s.beginBuild(now);

    EXPECT_FALSE(s.delivered(old)) << "the old list asks for nothing";
    EXPECT_TRUE(s.inFlight()) << "the new list is still waiting";
    EXPECT_FALSE(s.markDirty(now)) << "so a report waits for it";
    EXPECT_TRUE(s.delivered(now)) << "and is sent when it is taken";
}

// A report made in the last visit and handled in this one changes nothing.
TEST(GlanceListSignal, OldReportChangesNothing)
{
    GlanceListSignal s;
    const uint32_t old = s.visit();
    s.reset();
    EXPECT_FALSE(s.markDirty(old));
    s.postFailed(old);
    EXPECT_FALSE(s.dirty());
    EXPECT_FALSE(s.inFlight());
    EXPECT_TRUE(s.markDirty(s.visit()));
}

// The hand-off on real threads: reporters standing in for glance apps, one
// Backend thread building lists, one GUI thread taking them. Checks that at
// most one list is ever in flight, and that once the reporters stop, the
// last list the GUI took holds the last report.
TEST(GlanceListSignal, ThreadedNeverPilesUpAndNeverLosesTheLastReport)
{
    constexpr int kReporters = 4;
    constexpr int kReportsEach = 2000;

    GlanceListSignal signal;
    std::atomic<uint32_t> version {0};      // the glance data, as a number
    std::atomic<int> inFlight {0};          // posted or queued for the GUI
    std::atomic<int> maxInFlight {0};
    std::atomic<uint32_t> lastSeen {0};
    std::atomic<bool> stop {false};
    bool guiHandling = false;               // a list taken, its delivery not done; under m

    std::mutex m;
    std::condition_variable cv;
    std::deque<int> backendQueue;           // posts asking for a build
    std::deque<uint32_t> guiQueue;          // built lists

    auto post = [&] {
        const int now = ++inFlight;
        int seen = maxInFlight.load();
        while (now > seen && !maxInFlight.compare_exchange_weak(seen, now)) {}
        std::lock_guard<std::mutex> lk(m);
        backendQueue.push_back(0);
        cv.notify_all();
    };

    std::thread backend([&] {
        std::unique_lock<std::mutex> lk(m);
        while (!stop) {
            if (backendQueue.empty()) {
                cv.wait_for(lk, std::chrono::milliseconds(1));
                continue;
            }
            backendQueue.pop_front();
            signal.beginBuild(signal.visit());
            guiQueue.push_back(version.load());
            cv.notify_all();
        }
    });

    std::thread gui([&] {
        for (;;) {
            uint32_t list;
            {
                std::unique_lock<std::mutex> lk(m);
                if (guiQueue.empty()) {
                    if (stop) {
                        return;
                    }
                    cv.wait_for(lk, std::chrono::milliseconds(1));
                    continue;
                }
                list = guiQueue.front();
                guiQueue.pop_front();
                guiHandling = true;
            }
            --inFlight;
            lastSeen = list;
            if (signal.delivered(signal.visit())) {
                post();
            }
            // Only now: until delivered() and its post are done, the signal can
            // look idle with one more list still to come.
            std::lock_guard<std::mutex> lk(m);
            guiHandling = false;
        }
    });

    std::vector<std::thread> reporters;
    for (int r = 0; r < kReporters; ++r) {
        reporters.emplace_back([&] {
            for (int i = 0; i < kReportsEach; ++i) {
                ++version;
                if (signal.markDirty(signal.visit())) {
                    post();
                }
            }
        });
    }
    for (auto &t : reporters) {
        t.join();
    }

    // Let the hand-off settle: nothing posted, queued, or in flight.
    const auto deadline = std::chrono::steady_clock::now() + std::chrono::seconds(10);
    for (;;) {
        bool idle;
        {
            std::lock_guard<std::mutex> lk(m);
            idle = backendQueue.empty() && guiQueue.empty() && !guiHandling && !signal.inFlight();
        }
        if (idle || std::chrono::steady_clock::now() > deadline) {
            break;
        }
        std::this_thread::sleep_for(std::chrono::milliseconds(1));
    }
    stop = true;
    cv.notify_all();
    backend.join();
    gui.join();

    EXPECT_LE(maxInFlight.load(), 1);
    EXPECT_EQ(inFlight.load(), 0);
    EXPECT_FALSE(signal.inFlight());
    EXPECT_EQ(lastSeen.load(), static_cast<uint32_t>(kReporters * kReportsEach))
        << "the last report never reached the GUI";
}

} // namespace
