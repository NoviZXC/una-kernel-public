#ifndef MENUGLANCESCENTERITEM_HPP
#define MENUGLANCESCENTERITEM_HPP

#include <gui_generated/containers/MenuGlancesCenterItemBase.hpp>
#include <touchgfx/containers/Container.hpp>
#include <touchgfx/widgets/TextAreaWithWildcard.hpp>

class MenuGlancesCenterItem : public MenuGlancesCenterItemBase
{
public:
    MenuGlancesCenterItem();
    virtual ~MenuGlancesCenterItem() {}

    virtual void initialize();

    // Drawable cannot be added to two containers at the same time.
    // When there are no other items in the menu except Notifications,
    // the Drawable Notifications must be added to two items at the
    // same time, so we add it to each CenterItem instead of setting
    // it externally.
    void setNotifications(uint32_t count, const std::shared_ptr<PhoneNotification> &latest);

    /// Sleep-HRV glance (experimental): last night's RMSSD in tenths of a
    /// ms (0 = no value yet) and how many valid windows the night had.
    void setSleepHrv(uint16_t msX10, uint8_t valid, uint16_t asleepMin);

protected:
    bool mHrvReady = false;
    touchgfx::Container hrvBox;
    touchgfx::TextAreaWithOneWildcard hrvValue;
    touchgfx::TextAreaWithOneWildcard hrvUnit;
    touchgfx::TextAreaWithOneWildcard hrvNote;
    touchgfx::Unicode::UnicodeChar hrvValueBuf[8]{};
    touchgfx::Unicode::UnicodeChar hrvUnitBuf[4]{};
    touchgfx::Unicode::UnicodeChar hrvNoteBuf[24]{};

};

#endif // MENUGLANCESCENTERITEM_HPP
