#include <gui/topmenufind_screen/TopMenuFindView.hpp>
#include <texts/TextKeysAndLanguages.hpp>

TopMenuFindView::TopMenuFindView()
    : mDesignerTextRect(text.getRect())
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
        text.setPosition(mDesignerTextRect.x, mDesignerTextRect.y,
                mDesignerTextRect.width, mDesignerTextRect.height);
    } else {
        // Two lines in a smaller face, so the area grows to fit them. Centred
        // on the designer's area both ways, so it does not grow down toward
        // the bezel and the bottom button, but never over the icon.
        text.setTypedText(touchgfx::TypedText(T_TEXT_WAITING_FOR_BR_CONNECTION));
        text.resizeToCurrentText();
        text.setX(mDesignerTextRect.x
                + (mDesignerTextRect.width - text.getWidth()) / 2);

        const int16_t iconBottom = icon.getY() + icon.getHeight();
        int16_t y = mDesignerTextRect.y
                + (mDesignerTextRect.height - text.getHeight()) / 2;
        if (y < iconBottom) {
            y = iconBottom;
        }
        text.setY(y);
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