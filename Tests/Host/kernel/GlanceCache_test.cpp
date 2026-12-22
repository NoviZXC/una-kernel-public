/**
 * Host unit tests for building a glance's entry from what its app sent
 * (App::MakeGlanceEntry).
 *
 * A glance app's icons live in the app's memory, and every stock glance
 * exits when the screen closes. A glance's entry outlives the app, in the
 * kernel's cache of its last values and in the list the GUI keeps between
 * visits, so nothing in it may point into the app. These tests stand in for
 * the app with buffers they then overwrite or free, and check that the entry
 * still holds the original pixels; that it holds exactly the controls in use;
 * that an icon that does not change is copied once, not on every update; that
 * an image the kernel cannot copy is dropped rather than left pointing
 * anywhere; and that a failed allocation gives a glance without its images,
 * or no new entry, never a reset.
 */

#include <cstdint>
#include <cstring>
#include <vector>

#include <gtest/gtest.h>

#include "App/GlanceCache.hpp"
#include "GlanceTestHeap.hpp"

namespace {

using App::GlanceBuildReport;
using App::GlanceEntry;
using App::GlanceEntryRef;
using App::GlancePixelsRef;
using App::MakeGlanceEntry;
using GlanceTest::Heap;
using GlanceTest::Image;
using GlanceTest::Text;

TEST(GlanceCache, ImagesPointAtTheKernelsCopyNotTheApp)
{
    Heap heap;
    std::vector<uint8_t> app(4 * 3, 0xAB);
    const GlanceControl_t sent[] = {Text(0, "Steps"), Image(1, 4, 3, app.data())};

    GlanceEntryRef e = MakeGlanceEntry("Steps", 7, sent, 2, nullptr);
    ASSERT_TRUE(e);
    ASSERT_EQ(e->count(), 2);
    const uint8_t *copy = e->ctrl(1).payload.image.buff;
    EXPECT_NE(copy, app.data());
    std::fill(app.begin(), app.end(), 0x00);    // the app's memory reused
    EXPECT_EQ(copy[0], 0xAB);
    EXPECT_EQ(copy[11], 0xAB);
    EXPECT_EQ(reinterpret_cast<uintptr_t>(copy) % 8, 0u) << "pixels are 8-byte aligned";
}

TEST(GlanceCache, HoldsExactlyTheControlsInUse)
{
    Heap heap;
    const GlanceControl_t sent[] = {Text(0, "a"), Text(1, "b"), Text(2, "c")};
    GlanceEntryRef e = MakeGlanceEntry("Floors", 9, sent, 3, nullptr);
    ASSERT_TRUE(e);
    EXPECT_EQ(e->count(), 3);
    EXPECT_EQ(e->blockBytes(), sizeof(GlanceEntry) + 3 * sizeof(GlanceControl_t));
    EXPECT_STREQ(e->name(), "Floors");
    EXPECT_EQ(e->pid(), 9u);
    EXPECT_STREQ(e->ctrl(2).payload.text.str, "c");
    EXPECT_FALSE(e->pixels()) << "no images, no pixel block";
    EXPECT_EQ(heap.live(), 1) << "one block for the whole glance";
}

TEST(GlanceCache, MoreThanTheMaximumIsCut)
{
    Heap heap;
    std::vector<GlanceControl_t> sent;
    for (uint32_t i = 0; i < App::kGlanceControlsMax + 5; ++i) {
        sent.push_back(Text(i, "x"));
    }
    GlanceEntryRef e = MakeGlanceEntry("Many", 1, sent.data(), static_cast<uint32_t>(sent.size()), nullptr);
    ASSERT_TRUE(e);
    EXPECT_EQ(e->count(), App::kGlanceControlsMax);
}

TEST(GlanceCache, AnUnchangedIconIsCopiedOnce)
{
    Heap heap;
    std::vector<uint8_t> app(5 * 5, 0x5A);
    const GlanceControl_t sent[] = {Image(3, 5, 5, app.data()), Text(4, "1")};

    GlanceEntryRef first = MakeGlanceEntry("Battery", 2, sent, 2, nullptr);
    ASSERT_TRUE(first);
    GlanceBuildReport report;
    GlanceEntryRef second = MakeGlanceEntry("Battery", 2, sent, 2, first->pixels(), &report);
    ASSERT_TRUE(second);
    EXPECT_TRUE(report.pixelsShared);
    EXPECT_EQ(second->pixels(), first->pixels());
    EXPECT_EQ(second->ctrl(0).payload.image.buff, first->ctrl(0).payload.image.buff);
    EXPECT_EQ(heap.live(), 3) << "two entries, one pixel block";
}

TEST(GlanceCache, AChangedIconIsCopiedAndTheOldOneKept)
{
    Heap heap;
    std::vector<uint8_t> app(2 * 2, 0xFF);
    const GlanceControl_t sent[] = {Image(0, 2, 2, app.data())};

    GlanceEntryRef first = MakeGlanceEntry("Sun", 3, sent, 1, nullptr);
    std::fill(app.begin(), app.end(), 0x00);
    GlanceBuildReport report;
    GlanceEntryRef second = MakeGlanceEntry("Sun", 3, sent, 1, first->pixels(), &report);
    ASSERT_TRUE(first);
    ASSERT_TRUE(second);
    EXPECT_FALSE(report.pixelsShared);
    EXPECT_NE(second->pixels(), first->pixels());
    EXPECT_EQ(second->ctrl(0).payload.image.buff[0], 0x00);
    EXPECT_EQ(first->ctrl(0).payload.image.buff[0], 0xFF) << "the old list must keep its pixels";
}

TEST(GlanceCache, ImagesThatCannotBeCopiedAreDropped)
{
    Heap heap;
    std::vector<uint8_t> big(App::kGlanceImageMaxBytes + 1, 0x22);
    const GlanceControl_t sent[] = {
        Image(0, 4, 4, nullptr),        // no pixels
        Text(1, "kept"),
        Image(2, 0, 9, big.data()),     // no area
        Image(3, 241, 61, big.data()),  // past the glance
    };
    GlanceBuildReport report;
    GlanceEntryRef e = MakeGlanceEntry("Odd", 4, sent, 4, nullptr, &report);
    ASSERT_TRUE(e);
    ASSERT_EQ(e->count(), 1);
    EXPECT_EQ(e->ctrl(0).id, 1u);
    EXPECT_FALSE(e->pixels()) << "nothing to own";
    EXPECT_EQ(report.imagesDropped, 3);
}

// The pixels are freed with the last entry holding them, and not before: the
// GUI's image holds its entry for as long as it draws from these pixels.
TEST(GlanceCache, PixelsLiveAsLongAsAnEntryHoldingThem)
{
    Heap heap;
    std::vector<uint8_t> app(3 * 3, 0x3C);
    const GlanceControl_t sent[] = {Image(1, 3, 3, app.data())};
    GlanceEntryRef drawn;   // what an ImageDrawable holds
    const uint8_t *pixels = nullptr;
    {
        GlanceEntryRef e = MakeGlanceEntry("HR", 5, sent, 1, nullptr);
        drawn = e;
        pixels = e->ctrl(0).payload.image.buff;
    }
    EXPECT_EQ(heap.live(), 2);
    EXPECT_EQ(pixels[8], 0x3C);
    drawn.reset();
    EXPECT_EQ(heap.live(), 0) << "entry and pixels freed with the last holder";
}

TEST(GlanceCache, NoRoomForTheImagesGivesTheGlanceWithoutThem)
{
    Heap heap;
    std::vector<uint8_t> app(10 * 10, 0x11);
    const GlanceControl_t sent[] = {Text(0, "72"), Image(1, 10, 10, app.data())};
    heap.failNext(0);   // the pixel block is asked for first
    GlanceBuildReport report;
    GlanceEntryRef e = MakeGlanceEntry("Live HR", 6, sent, 2, nullptr, &report);
    ASSERT_TRUE(e);
    EXPECT_TRUE(report.imagesFailed);
    ASSERT_EQ(e->count(), 1);
    EXPECT_EQ(e->ctrl(0).type, GLANCE_TYPE_TEXT);
    EXPECT_FALSE(e->pixels());
}

TEST(GlanceCache, NoRoomForTheEntryGivesNothingAndLeaksNothing)
{
    Heap heap;
    std::vector<uint8_t> app(10 * 10, 0x11);
    const GlanceControl_t sent[] = {Text(0, "72"), Image(1, 10, 10, app.data())};
    GlanceEntryRef last = MakeGlanceEntry("Live HR", 6, sent, 2, nullptr);
    const int before = heap.live();

    std::fill(app.begin(), app.end(), 0x22);    // a new icon: new pixels
    heap.failNext(1);   // the pixel block is made, the entry is refused
    GlanceBuildReport report;
    GlanceEntryRef fresh = MakeGlanceEntry("Live HR", 6, sent, 2, last->pixels(), &report);
    EXPECT_FALSE(fresh);
    EXPECT_TRUE(report.entryFailed);
    EXPECT_EQ(heap.live(), before) << "the new pixel block went with the failure";
    EXPECT_EQ(last->ctrl(1).payload.image.buff[0], 0x11) << "what it showed is untouched";
}

TEST(GlanceCache, NothingAtAllWhenTheHeapIsFull)
{
    Heap heap;
    heap.failAll();
    std::vector<uint8_t> app(4, 0x01);
    const GlanceControl_t sent[] = {Image(0, 2, 2, app.data())};
    EXPECT_FALSE(MakeGlanceEntry("Full", 1, sent, 1, nullptr));
    EXPECT_FALSE(App::MakeGlanceName("Full", 1));
    EXPECT_EQ(heap.live(), 0);
}

} // namespace
