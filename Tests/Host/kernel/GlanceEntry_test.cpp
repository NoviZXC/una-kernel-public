/**
 * Host unit tests for the compact glance format (App::GlanceEntry,
 * App::GlanceList, App::GlanceRef) and App::NothrowVec.
 *
 * Each glance is one block of exactly the controls it uses, shared by every
 * list that shows it, and a list is one pointer per glance; no allocation on
 * these paths throws. These tests pin that: the sizes, that lists
 * share entries rather than copy them, that the count frees each block with
 * its last holder (also across threads), and that every allocation that can
 * fail does so cleanly, leaving nothing held.
 */

#include <cstdint>
#include <cstring>
#include <string>
#include <thread>
#include <vector>

#include <gtest/gtest.h>

#include "App/AppSorter.hpp"
#include "App/GlanceCache.hpp"
#include "Components/Shared/NothrowVec.hpp"
#include "GlanceTestHeap.hpp"

namespace {

using App::GlanceEntry;
using App::GlanceEntryRef;
using App::GlanceList;
using App::GlanceListRef;
using App::MakeGlanceName;
using GlanceTest::Heap;
using GlanceTest::Text;

GlanceEntryRef Entry(const char *name, uint32_t pid, uint8_t controls)
{
    std::vector<GlanceControl_t> c;
    for (uint8_t i = 0; i < controls; ++i) {
        c.push_back(Text(i, "v"));
    }
    return App::MakeGlanceEntry(name, pid, c.data(), controls, nullptr);
}

TEST(GlanceEntry, OneBlockOfExactlyTheControlsInUse)
{
    Heap heap;
    GlanceEntryRef e = Entry("Steps", 1, 3);
    ASSERT_TRUE(e);
    EXPECT_EQ(e->blockBytes(), sizeof(GlanceEntry) + 3 * sizeof(GlanceControl_t));
    EXPECT_EQ(heap.live(), 1);
    // The header: count, PID, 16-byte name, control count, pixels pointer.
    // 32 bytes on the watch (4-byte pointers), 40 here.
    EXPECT_EQ(sizeof(GlanceEntry), sizeof(void *) == 4 ? 32u : 40u);
}

TEST(GlanceEntry, ANameOnlyEntryHasNoControls)
{
    Heap heap;
    GlanceEntryRef e = MakeGlanceName("ICE", 0x5FA2D460u);
    ASSERT_TRUE(e);
    EXPECT_EQ(e->count(), 0);
    EXPECT_STREQ(e->name(), "ICE");
    EXPECT_EQ(e->pid(), 0x5FA2D460u);
    EXPECT_EQ(e->blockBytes(), sizeof(GlanceEntry));
}

TEST(GlanceEntry, TheNameIsBoundedAndHeldInTheEntry)
{
    Heap heap;
    std::string name = "A name far longer than sixteen";
    GlanceEntryRef e = MakeGlanceName(name.c_str(), 1);
    name.assign(name.size(), 'x');      // the source changes
    ASSERT_TRUE(e);
    EXPECT_EQ(std::strlen(e->name()), App::kNameLen - 1);
    EXPECT_EQ(std::string(e->name()), "A name far long");
}

TEST(GlanceRef, CountsHoldersAndFreesWithTheLast)
{
    Heap heap;
    GlanceEntryRef a = Entry("A", 1, 1);
    EXPECT_EQ(a->refs(), 1u);
    {
        GlanceEntryRef b = a;
        GlanceEntryRef c;
        c = b;
        EXPECT_EQ(a->refs(), 3u);
        GlanceEntryRef d = std::move(c);
        EXPECT_FALSE(c);
        EXPECT_EQ(a->refs(), 3u) << "a move adds no holder";
    }
    EXPECT_EQ(a->refs(), 1u);
    EXPECT_EQ(heap.live(), 1);
    a.reset();
    EXPECT_EQ(heap.live(), 0);
}

TEST(GlanceRef, SelfAssignmentKeepsTheBlock)
{
    Heap heap;
    GlanceEntryRef a = Entry("A", 1, 1);
    GlanceEntryRef &alias = a;
    a = alias;
    ASSERT_TRUE(a);
    EXPECT_EQ(a->refs(), 1u);
}

// Two threads (the Backend and the GUI) taking and dropping holders of the
// same entry: the atomic count ends where it began and frees exactly once.
TEST(GlanceRef, HoldersOnTwoThreads)
{
    Heap heap;
    GlanceEntryRef shared = Entry("Shared", 1, 2);
    auto churn = [&shared]() {
        for (int i = 0; i < 100000; ++i) {
            GlanceEntryRef local = shared;
            GlanceEntryRef other = local;
            (void)other->count();
        }
    };
    std::thread t1(churn);
    std::thread t2(churn);
    t1.join();
    t2.join();
    EXPECT_EQ(shared->refs(), 1u);
    shared.reset();
    EXPECT_EQ(heap.live(), 0);
}

TEST(GlanceList, OnePointerPerGlanceAndTheEntriesShared)
{
    Heap heap;
    GlanceEntryRef steps = Entry("Steps", 1, 3);
    GlanceEntryRef ice = MakeGlanceName("ICE", 2);
    const int entries = heap.live();

    GlanceList::Builder b(2);
    ASSERT_TRUE(b.ok());
    EXPECT_TRUE(b.push(steps));
    EXPECT_TRUE(b.push(ice));
    EXPECT_FALSE(b.push(steps)) << "no room past its capacity";
    GlanceListRef list = b.publish();
    ASSERT_TRUE(list);
    EXPECT_EQ(heap.live(), entries + 1) << "one block for the list, none for the entries";
    EXPECT_EQ(list->blockBytes(), sizeof(GlanceList) + 2 * sizeof(GlanceEntryRef));
    ASSERT_EQ(list->size(), 2u);
    EXPECT_EQ(&(*list)[0], steps.get()) << "the same entry, not a copy";
    EXPECT_EQ(steps->refs(), 2u);

    GlanceListRef kept = list;      // the GUI's kept list
    list.reset();
    EXPECT_EQ(steps->refs(), 2u);
    kept.reset();
    EXPECT_EQ(steps->refs(), 1u) << "the list's holders went with it";
    EXPECT_EQ(heap.live(), entries);
}

TEST(GlanceList, ANullEntryIsNotListed)
{
    Heap heap;
    GlanceList::Builder b(1);
    EXPECT_FALSE(b.push(nullptr));
    EXPECT_EQ(b.size(), 0u);
}

TEST(GlanceList, AnUnpublishedListFreesItsHolders)
{
    Heap heap;
    GlanceEntryRef e = Entry("E", 1, 1);
    {
        GlanceList::Builder b(4);
        b.push(e);
        EXPECT_EQ(e->refs(), 2u);
    }
    EXPECT_EQ(e->refs(), 1u);
    EXPECT_EQ(heap.live(), 1);
}

TEST(GlanceList, NoRoomForTheListIsSurvived)
{
    Heap heap;
    GlanceEntryRef e = Entry("E", 1, 1);
    heap.failAll();
    GlanceList::Builder b(11);
    EXPECT_FALSE(b.ok());
    EXPECT_FALSE(b.push(e));
    EXPECT_EQ(b.begin(), b.end());
    EXPECT_FALSE(b.publish());
    EXPECT_EQ(e->refs(), 1u);
}

TEST(GlanceList, AnEmptyListIsAList)
{
    Heap heap;
    GlanceList::Builder b(0);
    ASSERT_TRUE(b.ok());
    GlanceListRef list = b.publish();
    ASSERT_TRUE(list);
    EXPECT_TRUE(list->empty());
}

// The Backend sorts the pointers before it publishes: the user's order, then
// the rest alphabetically, as the Sorter orders every app list.
TEST(GlanceList, SortedByTheUsersOrderThenByName)
{
    Heap heap;
    const std::vector<std::string> order = {"Steps", "Battery"};
    GlanceList::Builder b(4);
    b.push(MakeGlanceName("ice", 1));
    b.push(MakeGlanceName("Battery", 2));
    b.push(MakeGlanceName("Floors", 3));
    b.push(MakeGlanceName("Steps", 4));
    App::Sorter(order).sort(b.begin(), b.end(), [](const GlanceEntryRef &g) { return g->name(); });
    GlanceListRef list = b.publish();
    ASSERT_EQ(list->size(), 4u);
    EXPECT_STREQ((*list)[0].name(), "Steps");
    EXPECT_STREQ((*list)[1].name(), "Battery");
    EXPECT_STREQ((*list)[2].name(), "Floors");
    EXPECT_STREQ((*list)[3].name(), "ice");
}

TEST(NothrowVec, GrowsAndKeepsOrder)
{
    Heap heap;
    App::NothrowVec<int> v;
    for (int i = 0; i < 20; ++i) {
        ASSERT_TRUE(v.push_back(i));
    }
    ASSERT_EQ(v.size(), 20u);
    v.erase(v.begin() + 3);
    EXPECT_EQ(v.size(), 19u);
    EXPECT_EQ(v[3], 4);
    EXPECT_EQ(v[18], 19);
}

TEST(NothrowVec, AFailedGrowthKeepsWhatItHad)
{
    Heap heap;
    App::NothrowVec<GlanceEntryRef> v;
    GlanceEntryRef e = Entry("E", 1, 1);
    ASSERT_TRUE(v.reserve(2));
    ASSERT_TRUE(v.push_back(e));
    ASSERT_TRUE(v.push_back(e));
    heap.failAll();
    EXPECT_FALSE(v.push_back(e));
    EXPECT_EQ(v.emplace_back(), nullptr);
    EXPECT_FALSE(v.reserve(100));
    ASSERT_EQ(v.size(), 2u);
    EXPECT_EQ(v[1], e);
    EXPECT_EQ(e->refs(), 3u) << "the refused one was never taken";
}

TEST(NothrowVec, MovesWithoutCopying)
{
    Heap heap;
    App::NothrowVec<GlanceEntryRef> a;
    GlanceEntryRef e = Entry("E", 1, 1);
    ASSERT_TRUE(a.push_back(e));
    App::NothrowVec<GlanceEntryRef> b = std::move(a);
    EXPECT_TRUE(a.empty());
    ASSERT_EQ(b.size(), 1u);
    EXPECT_EQ(e->refs(), 2u);
    b = App::NothrowVec<GlanceEntryRef>();
    EXPECT_EQ(e->refs(), 1u);
}

} // namespace
