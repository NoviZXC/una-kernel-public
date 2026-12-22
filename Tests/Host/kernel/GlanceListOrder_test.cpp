/**
 * Host unit tests for App::GlanceListOrder -- which row of the Glances wheel
 * the user stays on when a new list arrives.
 *
 * These tests pin the rule: the user stays on the same app wherever the new
 * list puts it, and if that app has gone, on the same place, clamped to the
 * rows left.
 */

#include <algorithm>
#include <cstddef>
#include <cstdint>
#include <vector>

#include <gtest/gtest.h>

#include "Components/Shared/GlanceListOrder.hpp"

namespace {

namespace Order = App::GlanceListOrder;

// A published list of name-only entries with these pids, in this order.
App::GlanceListRef List(std::initializer_list<uint32_t> pids)
{
    App::GlanceList::Builder b(static_cast<uint16_t>(pids.size()));
    for (uint32_t pid : pids) {
        b.push(App::MakeGlanceName("G", pid));
    }
    return b.publish();
}

TEST(GlanceListOrder, NotificationsIsAlwaysTheFirstRow)
{
    EXPECT_EQ(Order::FindRow(List({}).get(), Order::kNotifications), 0);
    EXPECT_EQ(Order::FindRow(List({11, 22}).get(), Order::kNotifications), 0);
}

TEST(GlanceListOrder, GlancesFollowNotifications)
{
    const App::GlanceListRef list = List({11, 22, 33});
    EXPECT_EQ(Order::FindRow(list.get(), 11), 1);
    EXPECT_EQ(Order::FindRow(list.get(), 33), 3);
    EXPECT_EQ(Order::FindRow(list.get(), 44), -1);
}

// A glance appears above the selected one: the user stays on their app, one
// row further down, not on whatever moved into their old row.
TEST(GlanceListOrder, KeepsTheAppWhenOneIsAddedAbove)
{
    const App::GlanceListRef before = List({11, 33});
    const int16_t row = Order::FindRow(before.get(), 33);
    ASSERT_EQ(row, 2);
    EXPECT_EQ(Order::KeepRow(List({11, 22, 33}).get(), 33, row), 3);
}

TEST(GlanceListOrder, KeepsTheAppWhenOneGoesAbove)
{
    EXPECT_EQ(Order::KeepRow(List({22, 33}).get(), 33, 3), 2);
}

// The selected app itself goes: the same place, clamped to the rows left.
TEST(GlanceListOrder, AnAppThatGoesLeavesTheUserInPlace)
{
    EXPECT_EQ(Order::KeepRow(List({11, 33}).get(), 22, 2), 2);
    EXPECT_EQ(Order::KeepRow(List({11}).get(), 33, 3), 1);
    EXPECT_EQ(Order::KeepRow(List({}).get(), 33, 3), 0);
}

TEST(GlanceListOrder, NotificationsStaysNotifications)
{
    EXPECT_EQ(Order::KeepRow(List({11, 22, 33}).get(), Order::kNotifications, 0), 0);
}

TEST(GlanceListOrder, IdAtRowIsTheInverseOfFindRow)
{
    const App::GlanceListRef list = List({11, 22, 33});
    for (int16_t row = 0; row <= 3; ++row) {
        EXPECT_EQ(Order::FindRow(list.get(), Order::IdAtRow(list.get(), row)), row);
    }
    EXPECT_EQ(Order::IdAtRow(list.get(), 9), Order::kNotifications);
    EXPECT_EQ(Order::IdAtRow(List({}).get(), 1), Order::kNotifications);
}

// The order the glances are started in: glance indexes, nearest row `at`.
std::vector<size_t> Nearest(size_t n, size_t at)
{
    std::vector<size_t> order;
    Order::ForEachNearestFirst(n, at, [&](size_t i) { order.push_back(i); });
    return order;
}

// From Notifications (row 0): the first glance below it, the last above it
// (the wheel wraps), and so on inwards.
TEST(GlanceListOrder, StartsFromNotificationsBothWays)
{
    EXPECT_EQ(Nearest(5, 0), (std::vector<size_t>{0, 4, 1, 3, 2}));
}

// From a remembered glance: that glance first, then its neighbours below and
// above, one step further each time, round the ring.
TEST(GlanceListOrder, StartsFromTheRememberedGlance)
{
    // Rows 0..10, at row 4 (glance 3): rows 4, 5, 3, 6, 2, 7, 1, 8, 0, 9, 10.
    EXPECT_EQ(Nearest(10, 4), (std::vector<size_t>{3, 4, 2, 5, 1, 6, 0, 7, 8, 9}));
    // The last glance: its neighbour below is Notifications, then the first.
    EXPECT_EQ(Nearest(4, 4), (std::vector<size_t>{3, 2, 0, 1}));
}

// The watch's case: 11 glances, room for 10. Whichever row the user is on,
// the one left out is the furthest from it round the wheel.
TEST(GlanceListOrder, TheGlanceLeftOutIsTheFurthest)
{
    const size_t n = 11;
    const size_t rows = n + 1;
    auto distance = [&](size_t a, size_t b) {
        const size_t fwd = (b + rows - a) % rows;
        return fwd < rows - fwd ? fwd : rows - fwd;
    };
    for (size_t at = 0; at < rows; ++at) {
        const auto order = Nearest(n, at);
        ASSERT_EQ(order.size(), n);
        size_t furthest = 0;    // over glance rows only: Notifications is never started
        for (size_t row = 1; row < rows; ++row) {
            furthest = std::max(furthest, distance(at, row));
        }
        EXPECT_EQ(distance(at, order.back() + 1), furthest) << "at row " << at;
        // And the order never steps back towards the user.
        for (size_t k = 1; k < order.size(); ++k) {
            EXPECT_LE(distance(at, order[k - 1] + 1), distance(at, order[k] + 1));
        }
    }
}

// Every glance once, for any size and any starting row, including a row past
// the end (an app gone since), which counts as Notifications.
TEST(GlanceListOrder, NearestFirstVisitsEveryGlanceOnce)
{
    for (size_t n = 0; n <= 12; ++n) {
        for (size_t at = 0; at <= n + 2; ++at) {
            auto order = Nearest(n, at);
            ASSERT_EQ(order.size(), n) << n << " " << at;
            std::vector<bool> seen(n, false);
            for (size_t i : order) {
                ASSERT_LT(i, n);
                EXPECT_FALSE(seen[i]);
                seen[i] = true;
            }
        }
    }
    EXPECT_EQ(Nearest(3, 9), Nearest(3, 0));
}

} // namespace
