#ifndef SETTINGSCLOCKFORMATVIEW_HPP
#define SETTINGSCLOCKFORMATVIEW_HPP

#include <gui_generated/settingsclockformat_screen/SettingsClockFormatViewBase.hpp>
#include <gui/settingsclockformat_screen/SettingsClockFormatPresenter.hpp>

/**
 * The clock settings' shared picker: the time format, the date order, or the
 * time zone. The time zone is picked in two steps on the same wheel: Auto or
 * a region, then a city in that region.
 */
class SettingsClockFormatView : public SettingsClockFormatViewBase
{
public:
    SettingsClockFormatView();
    virtual ~SettingsClockFormatView() {}
    virtual void setupScreen();
    virtual void tearDownScreen();

    /** @brief Build the picker for the time format (false) or the date order (true). */
    void configure(bool dateMode);
    /** @brief Highlight the option at @p index (enum value of the active mode). */
    void setSelection(int16_t index);

    /**
     * @brief Build the time zone picker, on the region list, with the region
     *        of @p zone (an index in TimeZoneTable) or Auto highlighted.
     */
    void configureTimeZone(int16_t zone);

protected:
    enum class Mode : uint8_t {
        TIME_FORMAT,
        DATE_ORDER,
        TIME_ZONE,
    };

    /// No region chosen yet: the region list is showing.
    static constexpr int16_t kNoRegion = -1;

    Mode mMode = Mode::TIME_FORMAT;
    int16_t mZone = -1;           ///< The saved zone, highlighted when its list shows.
    int16_t mRegion = kNoRegion;  ///< Region whose cities are showing.

    /// Auto, then the regions.
    void showRegions(int16_t selected);
    /// The cities of mRegion.
    void showCities(int16_t selected);
    /// Set the item at @p index of the wheel to an ASCII label.
    void setItemLabel(int16_t index, const char *label);
    void setItemLabel(int16_t index, TypedTextId label);

    virtual void handleKeyEvent(uint8_t key) override;
};

#endif // SETTINGSCLOCKFORMATVIEW_HPP
