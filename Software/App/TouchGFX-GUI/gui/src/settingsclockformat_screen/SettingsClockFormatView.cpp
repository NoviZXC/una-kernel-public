#include <gui/settingsclockformat_screen/SettingsClockFormatView.hpp>
#include "Time/TimeZoneTable.hpp"

namespace {

/// A label's buffer, as long as the menu items' text buffers (TEXT_SIZE, 32);
/// the generator keeps labels shorter than that.
constexpr uint16_t kLabelSize = 32;

/// The selected row's font (MenuItemSelected's default), and the smaller one
/// a label that would not fit is drawn in. Keep in step with FONT and
/// FONT_SMALL in gen_time_zone_table.py.
constexpr TypedTextId kSelectedFont = T_TMP_SEMIBOLD_30;
constexpr TypedTextId kSelectedFontSmall = T_TMP_SEMIBOLD_25;

}  // namespace

SettingsClockFormatView::SettingsClockFormatView()
{

}

void SettingsClockFormatView::setupScreen() { SettingsClockFormatViewBase::setupScreen(); }

void SettingsClockFormatView::tearDownScreen() { SettingsClockFormatViewBase::tearDownScreen(); }

void SettingsClockFormatView::configure(bool dateMode)
{
    mMode = dateMode ? Mode::DATE_ORDER : Mode::TIME_FORMAT;

    menu.setTitle(T_TEXT_FORMAT_UC);
    menu.setInfoMsg(TYPED_TEXT_INVALID);

    // Both modes have exactly two options. The shared item count relies on
    // the two enums staying the same size.
    static_assert(static_cast<int>(WatchSettingsLocal::Clock::Format::FMT_COUNT)
                      == static_cast<int>(WatchSettingsLocal::Clock::DateOrder::DATE_ORDER_COUNT),
                  "Time-format and date-order pickers must have the same item count");
    menu.setNumberOfItems(WatchSettingsLocal::Clock::Format::FMT_COUNT);

    // Index 0 = FMT_24H / DATE_DMY, index 1 = FMT_12H / DATE_MDY.
    setItemLabel(0, dateMode ? T_TEXT_DD_MM : T_TEXT_24_HR);
    setItemLabel(1, dateMode ? T_TEXT_MM_DD : T_TEXT_12_HR);

    menu.invalidate();
}

void SettingsClockFormatView::setSelection(int16_t index) { menu.selectItem(index); }

void SettingsClockFormatView::configureTimeZone(int16_t zone)
{
    mMode = Mode::TIME_ZONE;
    mZone = zone;
    mRegion = kNoRegion;

    menu.setTitle(T_TEXT_TIME_ZONE_UC);

    const TimeZoneTable::Zone *picked = TimeZoneTable::get(zone);
    showRegions(picked != nullptr ? picked->region + 1 : 0);
}

void SettingsClockFormatView::showRegions(int16_t selected)
{
    mRegion = kNoRegion;
    menu.setInfoMsg(TYPED_TEXT_INVALID);

    // The generator keeps Auto and the regions within the wheel's items.
    const int16_t count = static_cast<int16_t>(TimeZoneTable::kRegionCount + 1);
    menu.setNumberOfItems(count);

    setItemLabel(0, T_TEXT_AUTO);
    for (int16_t r = 0; r < TimeZoneTable::kRegionCount; ++r) {
        setItemLabel(r + 1, TimeZoneTable::kRegions[r].label);
    }

    menu.invalidate();
    menu.snapToItem(selected);
}

void SettingsClockFormatView::showCities(int16_t selected)
{
    const TimeZoneTable::Region &region = TimeZoneTable::kRegions[mRegion];

    touchgfx::Unicode::UnicodeChar hint[kLabelSize]{};
    touchgfx::Unicode::strncpy(hint, region.label, kLabelSize - 1);
    menu.setInfoMsg(hint);

    menu.setNumberOfItems(static_cast<int16_t>(region.count));
    for (uint16_t i = 0; i < region.count; ++i) {
        setItemLabel(static_cast<int16_t>(i), TimeZoneTable::kZones[region.first + i].label);
    }

    menu.invalidate();
    menu.snapToItem(selected);
}

void SettingsClockFormatView::setItemLabel(int16_t index, const char *label)
{
    touchgfx::Unicode::UnicodeChar text[kLabelSize]{};
    touchgfx::Unicode::strncpy(text, label, kLabelSize - 1);

    MenuItemSelected *selected = menu.getSelectedItem(index);
    selected->config(text);
    menu.getNotSelectedItem(index)->config(text);

    // A long name (Santo Domingo, North America) would run under the side
    // bar's arc and off the round screen in the selected row's usual font, so
    // that row draws it one size smaller. The generator checks every label
    // fits in the smaller one.
    if (!menu.centreRowFits(text, kSelectedFont)) {
        selected->setMsgTypedTextId(kSelectedFontSmall);
    }
}

void SettingsClockFormatView::setItemLabel(int16_t index, TypedTextId label)
{
    menu.getSelectedItem(index)->config(label);
    menu.getNotSelectedItem(index)->config(label);
}

void SettingsClockFormatView::handleKeyEvent(uint8_t key)
{
    if (key == Gui::Config::Button::L1) {
        menu.selectPrev();
    }

    if (key == Gui::Config::Button::L2) {
        menu.selectNext();
    }

    if (key == Gui::Config::Button::R1) {
        const int16_t id = static_cast<int16_t>(menu.getSelectedItem());
        switch (mMode) {
            case Mode::TIME_FORMAT:
                presenter->saveFormat(static_cast<WatchSettingsLocal::Clock::Format>(id));
                application().gotoSettingsClockScreenNoTransition();
                break;

            case Mode::DATE_ORDER:
                presenter->saveDateOrder(static_cast<WatchSettingsLocal::Clock::DateOrder>(id));
                application().gotoSettingsClockScreenNoTransition();
                break;

            case Mode::TIME_ZONE:
                if (mRegion == kNoRegion && id == 0) {
                    presenter->saveTimeZone(TimeZoneTable::kAuto);
                    application().gotoSettingsClockScreenNoTransition();
                } else if (mRegion == kNoRegion) {
                    // Into the region's cities, on the saved zone if it is one of them.
                    mRegion = static_cast<int16_t>(id - 1);
                    const TimeZoneTable::Region &region = TimeZoneTable::kRegions[mRegion];
                    const bool inRegion = mZone >= region.first && mZone < region.first + region.count;
                    showCities(inRegion ? static_cast<int16_t>(mZone - region.first) : 0);
                } else {
                    // Saved once, on the city.
                    presenter->saveTimeZone(static_cast<int16_t>(TimeZoneTable::kRegions[mRegion].first + id));
                    application().gotoSettingsClockScreenNoTransition();
                }
                break;
        }
    }

    if (key == Gui::Config::Button::R2) {
        // Back without saving: from a region's cities to the regions, and
        // from there to the clock settings.
        if (mMode == Mode::TIME_ZONE && mRegion != kNoRegion) {
            showRegions(static_cast<int16_t>(mRegion + 1));
        } else {
            application().gotoSettingsClockScreenNoTransition();
        }
    }
}
