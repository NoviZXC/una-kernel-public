#include <gui/topmenufind_screen/TopMenuFindView.hpp>
#include <texts/TextKeysAndLanguages.hpp>
#include <touchgfx/hal/HAL.hpp>

TopMenuFindView::TopMenuFindView()
{

}

void TopMenuFindView::setupScreen()
{
    TopMenuFindViewBase::setupScreen();

    buttons.setL1(Buttons::NONE);
    buttons.setL2(Buttons::NONE);
    buttons.setR1(Buttons::NONE);
    buttons.setR2(Buttons::WHITE);

    // The designer starts the text on "RINGING". Wait for the backend to
    // report that an alert reached a phone before showing it.
    setPhoneReached(false);
}

void TopMenuFindView::setPhoneReached(bool phoneReached)
{
    text.invalidate();

    if (phoneReached) {
        // Back to the layout the designer gives the screen: "RINGING" through
        // the wildcard, centred under the icon.
        text.setTypedText(touchgfx::TypedText(T_TMP_SEMIBOLD_25));
        text.setPosition(kTextX, kTextY, kTextWidth, kTextHeight);
    } else {
        // Two lines in a smaller face, so the area grows to fit them and is
        // centred again under the icon.
        text.setTypedText(touchgfx::TypedText(T_TEXT_WAITING_FOR_BR_CONNECTION));
        text.resizeToCurrentText();
        text.setX((HAL::DISPLAY_WIDTH - text.getWidth()) / 2);
    }

    text.invalidate();
}

void TopMenuFindView::tearDownScreen()
{
    TopMenuFindViewBase::tearDownScreen();
}

void TopMenuFindView::handleKeyEvent(uint8_t key)
{
    if (key == Gui::Config::Button::L1) {

    }

    if (key == Gui::Config::Button::L2) {

    }

    if (key == Gui::Config::Button::R1) {

    }

    if (key == Gui::Config::Button::R2) {
        application().gotoTopMenuScreenNoTransition();
    }
}