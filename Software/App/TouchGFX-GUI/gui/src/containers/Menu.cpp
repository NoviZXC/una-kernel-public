#include <gui/containers/Menu.hpp>
#include <touchgfx/TypedText.hpp>
#include <touchgfx/hal/HAL.hpp>

namespace {

/// Radius from the screen's centre that text stays inside. The side bar's arc
/// (SideBarBigBase: radius 112, line width 8.5, centred on the screen) is drawn
/// over the wheel, so its inner edge, 112 - 8.5 / 2 = 107.75, is the limit.
/// Less 2 px for the anti-aliased edges of the letters and the arc. Keep in
/// step with VISIBLE_RADIUS in gen_time_zone_table.py.
constexpr int32_t kVisibleRadius = 105;

}  // namespace


Menu::Menu() : 
    mAnimationEndCb(this, &Menu::scrollWheelAnimationEndCb)
{
    
}

void Menu::initialize()
{
    MenuBase::initialize();

    // Default buttons state
    buttons.setL1(Buttons::NONE);
    buttons.setL2(Buttons::NONE);
    buttons.setR1(Buttons::AMBER);
    buttons.setR2(Buttons::WHITE);

    for (int i = 0; i < skMaxNumberOfItems; i++) {
        mSelItems[i].initialize();
        mNotSelItems[i].initialize();
    }

    wheel.setAnimationEndedCallback(mAnimationEndCb);
}

void Menu::invalidate()
{
    for (int i = 0; i < wheel.getNumberOfItems(); i++) {
        wheel.itemChanged(i);
    }
    wheel.invalidate();
}

void Menu::setNumberOfItems(int16_t numberOfItems)
{
    if (numberOfItems <= skMaxNumberOfItems) {
        // A circular wheel repeats items to fill the slots above/below the
        // centre; with a single item that renders as duplicate entries. Only
        // wrap when there is more than one item.
        wheel.setCircular(numberOfItems > 1);
        wheel.setNumberOfItems(numberOfItems);
        sideBar.setCount(numberOfItems);
    }
}

int16_t Menu::getNumberOfItems()
{
    return wheel.getNumberOfItems();
}

void Menu::setTitle(TypedTextId msgId)
{
    title.set(msgId);
}

void Menu::showTitle(bool state)
{
    title.setVisible(state);
    title.invalidate();
}

void Menu::setBackground(BitmapId iconId)
{
    backgroung.setBitmap(touchgfx::Bitmap(iconId));
    backgroung.invalidate();
}

void Menu::showBackground(bool state)
{
    backgroung.setVisible(state);
    backgroung.invalidate();
}

void Menu::showListContent(bool state)
{
    wheel.setVisible(state);
    sideBar.setVisible(state);
    backgroung.setVisible(state);
    wheel.invalidate();
    sideBar.invalidate();
    backgroung.invalidate();
}

void Menu::setInfoMsg(TypedTextId msgId)
{
    if (msgId != TYPED_TEXT_INVALID) {
        Unicode::snprintf(infoBuffer, INFO_SIZE, "%s", touchgfx::TypedText(msgId).getText());
        info.setVisible(true);
    } else { 
        info.setVisible(false);
    }
    info.invalidate();
}

void Menu::setInfoMsg(uint16_t count, TypedTextId msgId)
{
    Unicode::snprintf(infoBuffer, INFO_SIZE, "%u %s", count, touchgfx::TypedText(msgId).getText());
    info.setVisible(true);
    info.invalidate();
}

void Menu::setInfoMsg(const touchgfx::Unicode::UnicodeChar *msg)
{
    if (msg != nullptr && msg[0] != 0) {
        Unicode::snprintf(infoBuffer, INFO_SIZE, "%s", msg);
        info.setVisible(true);
    } else {
        info.setVisible(false);
    }
    info.invalidate();
}

void Menu::setInfoMsgColor(touchgfx::colortype color)
{
    info.setColor(color);
    info.invalidate();
}

Buttons &Menu::getButtons()
{
    return buttons;
}

void Menu::selectNext()
{
    if (wheel.getNumberOfItems() <= 1) {
        return;
    }

    int16_t p = wheel.getSelectedItem() + 1;
    wheel.animateToItem(p, Gui::Config::kMenuAnimationSteps);
    sideBar.animateToId(p, Gui::Config::kMenuAnimationSteps);
}

void Menu::selectPrev()
{
    if (wheel.getNumberOfItems() <= 1) {
        return;
    }

    int16_t p = wheel.getSelectedItem() - 1;
    wheel.animateToItem(p, Gui::Config::kMenuAnimationSteps);
    sideBar.animateToId(p, Gui::Config::kMenuAnimationSteps);
}

void Menu::selectItem(int16_t itemIndex)
{
    if (wheel.getNumberOfItems() <= 1) {
        return;
    }

    wheel.animateToItem(itemIndex, 0);
    sideBar.setActiveId(wheel.getSelectedItem());
}

void Menu::snapToItem(int16_t itemIndex)
{
    wheel.animateToItem(itemIndex, 0);   // 0 steps = instant, no scroll-in
    sideBar.setActiveId(wheel.getSelectedItem());
}

uint16_t Menu::getSelectedItem()
{
    return wheel.getSelectedItem();
}

bool Menu::centreRowFits(const touchgfx::Unicode::UnicodeChar *text, TypedTextId font)
{
    if (text == nullptr || font == TYPED_TEXT_INVALID) {
        return true;
    }
    const touchgfx::Font *f = touchgfx::TypedText(font).getFont();

    // The selected row on the screen, and one line of text centred in it, as
    // MenuItemSelected places it (alignTextY).
    const int32_t rowY = getAbsoluteRect().y + wheel.getY() + wheel.getSelectedItemOffset();
    const int32_t rowHeight = wheel.getDrawableSize();
    const int32_t lineHeight = f->getHeight();
    const int32_t top = rowY + (rowHeight - lineHeight) / 2;
    const int32_t bottom = top + lineHeight;

    // The line's edge farthest from the screen's centre sets the width.
    const int32_t centreY = touchgfx::HAL::DISPLAY_HEIGHT / 2;
    const int32_t dTop = top > centreY ? top - centreY : centreY - top;
    const int32_t dBottom = bottom > centreY ? bottom - centreY : centreY - bottom;
    const int32_t d = dTop > dBottom ? dTop : dBottom;
    if (d >= kVisibleRadius) {
        return false;
    }

    // Centred text of width w reaches w / 2 from the centre line; at height d
    // the circle reaches sqrt(R^2 - d^2). Squared and doubled, no sqrt needed:
    // w^2 <= 4 * (R^2 - d^2).
    const int32_t w = f->getStringWidth(text);
    return w * w <= 4 * (kVisibleRadius * kVisibleRadius - d * d);
}

ScrollWheelWithSelectionStyle &Menu::getWheel()
{
    return wheel;
}

MenuItemSelected *Menu::getSelectedItem(int16_t itemIndex)
{
    if (itemIndex < skMaxNumberOfItems) {
        return &mSelItems[itemIndex];
    }

    return nullptr;
}

MenuItemNotSelected *Menu::getNotSelectedItem(int16_t itemIndex)
{
    if (itemIndex < skMaxNumberOfItems) {
        return &mNotSelItems[itemIndex];
    }

    return nullptr;
}

void Menu::wheelUpdateItem(MenuItemNotSelected &item, int16_t itemIndex)
{
    item = mNotSelItems[itemIndex];
}

void Menu::wheelUpdateCenterItem(MenuItemSelected &item, int16_t itemIndex)
{
    item = mSelItems[itemIndex];
}

void Menu::scrollWheelAnimationEndCb()
{

}
