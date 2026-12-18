#include <gui/containers/GlanceOrbitFx.hpp>
#include <gui/containers/OrbitTiers.hpp>

#include <touchgfx/Color.hpp>
#include <touchgfx/TypedText.hpp>

#include <cmath>

using touchgfx::Rect;

GlanceOrbitFx::GlanceOrbitFx()
    : mStepDrawn(*this)
{
    setTouchable(false);
}

void GlanceOrbitFx::initialize()
{
    // The two name bands, in screen pixels. They stop short of the separator
    // lines (y 79 to 81 and 159 to 161), which stay visible and which no
    // name is drawn over. The bands run from x 37 to 196: at those heights
    // the side bar's rail curves in as far as x 34 and its handle's tip to
    // x 35, and the R1 and R2 marks start at x 206. A name is drawn in
    // kNameW, centred on x 120, and cut there if it is wider. The wheel's
    // area ends at y 198.
    mRegions[kTop].screen    = Rect(kBandLeft, kY, kBandRight - kBandLeft, 79 - kY);
    mRegions[kBottom].screen = Rect(kBandLeft, 162, kBandRight - kBandLeft, kY + kHeight - 162);

    const touchgfx::colortype black = touchgfx::Color::getColorFromRGB(0, 0, 0);
    for (Region& r : mRegions) {
        r.clip.setPosition(r.screen.x - kX, r.screen.y - kY, r.screen.width, r.screen.height);
        r.background.setPosition(0, 0, r.screen.width, r.screen.height);
        r.background.setColor(black);
        r.clip.add(r.background);
        for (int i = 0; i < kRows; ++i) {
            r.rows[i].setVisible(false);
            r.clip.add(r.rows[i]);
        }
        add(r.clip);
    }
    // Over both bands, so every redraw of them draws it.
    mStepDrawn.setPosition(0, 0, kWidth, kHeight);
    add(mStepDrawn);

    setVisible(false);
}

// The bands alone: the centre row between them is the wheel's, already on
// the new item, and is not redrawn for the scroll.
void GlanceOrbitFx::invalidateDrawn() const
{
    mRegions[kTop].clip.invalidate();
    mRegions[kBottom].clip.invalidate();
}

void GlanceOrbitFx::hide()
{
    setVisible(false);
    invalidateDrawn();
}

void GlanceOrbitFx::setName(int8_t offset, const touchgfx::Unicode::UnicodeChar* name)
{
    if (offset < -kReach || offset > kReach) {
        return;
    }
    static const touchgfx::Unicode::UnicodeChar kEmpty[1] = { 0 };
    touchgfx::Unicode::strncpy(mNames[offset + kReach], name ? name : kEmpty, kNameLen - 1);
    mNames[offset + kReach][kNameLen - 1] = 0;
}

void GlanceOrbitFx::setName(int8_t offset, const char* utf8)
{
    if (offset < -kReach || offset > kReach) {
        return;
    }
    touchgfx::Unicode::fromUTF8(reinterpret_cast<const uint8_t*>(utf8 ? utf8 : ""),
                                mNames[offset + kReach], kNameLen);
}

void GlanceOrbitFx::start(int8_t direction)
{
    mDirection = (direction < 0) ? -1 : 1;
    mStep = 1;
    mDrawnStep = 0;
    mTicksOnStep = 0;
    setVisible(true);
    layout();
    invalidateDrawn();
}

void GlanceOrbitFx::cancel()
{
    if (mStep == 0) {
        return;
    }
    mStep = 0;
    hide();
}

void GlanceOrbitFx::tick()
{
    if (mStep == 0) {
        return;
    }
    // Only once the current step has been on screen.
    mTicksOnStep++;
    if (mDrawnStep != mStep && mTicksOnStep < kMaxTicksPerStep) {
        return;
    }
    mTicksOnStep = 0;
    if (mStep + 1 < kSteps) {
        mStep++;
        layout();
        invalidateDrawn();
        return;
    }
    // The settled frame is the wheel's own.
    mStep = 0;
    hide();
}

// The middle row of each separator line (y 79 to 81, 159 to 161) splits
// the screen between the bands and the centre row, so every centre falls in
// exactly one of the three.
int GlanceOrbitFx::regionOf(int16_t centreY)
{
    if (centreY < kSplitTop) {
        return kTop;
    }
    return (centreY < kSplitBottom) ? kNone : kBottom;
}

float GlanceOrbitFx::progress(uint8_t step)
{
    const float n = kSteps;
    const float s = static_cast<float>(step);
    const float t = (s < n) ? s / n : 1.0f;
    return 1.0f - (1.0f - t) * (1.0f - t);
}

// OrbitMenu::layout(), for names only: every row placed whole from one
// fractional position, its font and colour from its distance to the centre.
// The position eases out (progress()), in step with the centre row's push.
void GlanceOrbitFx::layout()
{
    const float scroll = mDirection * progress(mStep);
    int used[kRegions] = {};
    for (int8_t k = -kReach; k <= kReach; ++k) {
        const float d = static_cast<float>(k) - scroll;
        const float ad = std::fabs(d);
        if (ad >= 2.0f) {
            continue;   // past the wheel's area
        }
        const OrbitTiers::LabelTier& tier = OrbitTiers::pickTier(ad);

        // Centred on the row exactly as MenuGlancesItem::applyOrbitStyle()
        // centres a resting name, so the hand-over at d = +/-1 is seamless.
        const touchgfx::TypedText font(tier.fontCentred);
        const int16_t h = static_cast<int16_t>(font.getFont()->getHeight());
        const int16_t rowTop = static_cast<int16_t>(std::lround(kCentreRowTop + d * kRowPitch));
        const Rect text(kNameX, static_cast<int16_t>(rowTop + (kRowPitch - h) / 2), kNameW, h);

        // The name in one band only: the one holding its vertical centre,
        // cut at the band's edges by its clip. A name centred in the centre
        // row is not drawn: a name never enters the centre, and the line
        // never runs through a word.
        const int r = regionOf(static_cast<int16_t>(text.y + text.height / 2));
        if (r == kNone) {
            continue;
        }
        Region& region = mRegions[r];
        if (!text.intersect(region.screen) || used[r] >= kRows) {
            continue;
        }
        touchgfx::TextAreaWithOneWildcard& row = region.rows[used[r]++];
        row.setWildcard(mNames[k + kReach]);
        row.setTypedText(font);
        row.setColor(tier.color);
        row.setPosition(text.x - region.screen.x, text.y - region.screen.y, text.width, text.height);
        row.setVisible(true);
    }
    for (int r = 0; r < kRegions; ++r) {
        for (int i = used[r]; i < kRows; ++i) {
            mRegions[r].rows[i].setVisible(false);
        }
    }
}

void GlanceOrbitFx::StepDrawn::draw(const Rect&) const
{
    mOwner.mDrawnStep = mOwner.mStep;
}
