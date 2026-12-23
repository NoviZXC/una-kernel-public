#include <gui/containers/MenuItemNotSelected.hpp>
#include <texts/TextKeysAndLanguages.hpp>

MenuItemNotSelected::MenuItemNotSelected()
{

}

void MenuItemNotSelected::initialize()
{
    MenuItemNotSelectedBase::initialize();

    reset();
    mMsgIdType = text.getTypedText().getId();
    mMsgIdTipType = textTip.getTypedText().getId();
    mTipColor = textTip.getColor();
}

void MenuItemNotSelected::config(TypedTextId msgId)
{
    reset();

    mMsgId = msgId;
    mStyle = STYLE_SIMPLE;
}

void MenuItemNotSelected::config(touchgfx::Unicode::UnicodeChar *msg)
{
    reset();

    if (msg != nullptr) {
        Unicode::snprintf(textBuffer, TEXT_SIZE, "%s", msg);
    }
    mStyle = STYLE_SIMPLE;
}

void MenuItemNotSelected::configTip(TypedTextId msgId, TypedTextId msgIdTip)
{
    reset();

    mMsgId = msgId;
    mMsgIdTip = msgIdTip;
    mStyle = STYLE_TIP;
}

void MenuItemNotSelected::configTip(touchgfx::Unicode::UnicodeChar *msg, touchgfx::Unicode::UnicodeChar *msgTip)
{
    reset();

    if (msg != nullptr) {
        Unicode::snprintf(textBuffer, TEXT_SIZE, "%s", msg);
    }
    if (msgTip != nullptr) {
        Unicode::snprintf(textTipBuffer, TEXTTIP_SIZE, "%s", msgTip);
    }
    mStyle = STYLE_TIP;
}

void MenuItemNotSelected::configTip(TypedTextId msgId, touchgfx::Unicode::UnicodeChar *msgTip)
{
    reset();

    mMsgId = msgId;
    if (msgTip != nullptr) {
        Unicode::snprintf(textTipBuffer, TEXTTIP_SIZE, "%s", msgTip);
    }
    mStyle = STYLE_TIP;
}

void MenuItemNotSelected::configTip(touchgfx::Unicode::UnicodeChar *msg, TypedTextId msgIdTip)
{
    reset();

    if (msg != nullptr) {
        Unicode::snprintf(textBuffer, TEXT_SIZE, "%s", msg);
    }
    mMsgIdTip = msgIdTip;
    mStyle = STYLE_TIP;
}

void MenuItemNotSelected::configIcon(BitmapId iconId, TypedTextId msgId)
{
    reset();

    mIconId = iconId;
    mMsgId = msgId;
    mStyle = STYLE_ICON;
}

void MenuItemNotSelected::configIcon(BitmapId iconId, touchgfx::Unicode::UnicodeChar *msg)
{
    reset();

    mIconId = iconId;
    if (msg != nullptr) {
        Unicode::snprintf(textBuffer, TEXT_SIZE, "%s", msg);
    }
    mStyle = STYLE_ICON;
}

void MenuItemNotSelected::setMsgTypedTextId(TypedTextId msgIdType)
{
    if (msgIdType != TYPED_TEXT_INVALID) {
        mMsgIdType = msgIdType;
    } else { 
        mMsgIdType = T_TMP_MEDIUM_18;
    }
}

void MenuItemNotSelected::setTipTypedTextId(TypedTextId msgIdType)
{
    if (msgIdType != TYPED_TEXT_INVALID) {
        mMsgIdTipType = msgIdType;
    } else {
        mMsgIdTipType = T_TMP_ITALIC_18;
    }
}

void MenuItemNotSelected::reset()
{
    mStyle = STYLE_SIMPLE;

    mMsgId = TYPED_TEXT_INVALID;
    mMsgIdType = T_TMP_MEDIUM_18;
    textBuffer[0] = 0;

    mMsgIdTip = TYPED_TEXT_INVALID;
    mMsgIdTipType = T_TMP_ITALIC_18;
    textTipBuffer[0] = 0;


    mIconId = BITMAP_INVALID;
}

void MenuItemNotSelected::setTipColor(touchgfx::colortype color)
{
    mTipColor = color;
}

void MenuItemNotSelected::updStyle()
{
    if (mMsgId != TYPED_TEXT_INVALID) {
        Unicode::snprintf(textBuffer, TEXT_SIZE, "%s", touchgfx::TypedText(mMsgId).getText());
    }

    if (mMsgIdTip != TYPED_TEXT_INVALID) {
        Unicode::snprintf(textTipBuffer, TEXTTIP_SIZE, "%s", touchgfx::TypedText(mMsgIdTip).getText());
    }

    if (mMsgIdType != TYPED_TEXT_INVALID) {
        text.setTypedText(touchgfx::TypedText(mMsgIdType));
    }

    if (mMsgIdTipType != TYPED_TEXT_INVALID) {
        textTip.setTypedText(touchgfx::TypedText(mMsgIdTipType));
    }

    if (mIconId != BITMAP_INVALID) {
        icon.setBitmap(touchgfx::Bitmap(mIconId));
    }

    textTip.setColor(mTipColor);

    switch (mStyle) {
        case STYLE_SIMPLE:
            text.setVisible(true);
            text.setWidth(getWidth());
            text.setX(0);
            textTip.setVisible(false);
            icon.setVisible(false);
            break;
        case STYLE_TIP:
            text.setVisible(true);
            text.setWidth(getWidth());
            text.setX(0);
            textTip.setVisible(true);
            icon.setVisible(false);
            break;
        case STYLE_ICON:
            text.setVisible(true);
            text.setWidth(100);
            text.setX(102);
            textTip.setVisible(false);
            icon.setVisible(true);
            break;
        default:
            break;
    };

    text.invalidate();
    textTip.invalidate();
    icon.invalidate();
}



MenuItemNotSelected &MenuItemNotSelected::operator=(const MenuItemNotSelected &other)
{
    if (this != &other) {
        mStyle = other.mStyle;

        mMsgId = other.mMsgId;
        mMsgIdType = other.mMsgIdType;
        Unicode::strncpy(textBuffer, other.textBuffer, TEXT_SIZE);

        mMsgIdTip = other.mMsgIdTip;
        mMsgIdTipType = other.mMsgIdTipType;
        Unicode::strncpy(textTipBuffer, other.textTipBuffer, TEXTTIP_SIZE);
        mTipColor = other.mTipColor;

        mIconId = other.mIconId;

        updStyle();
    }
    return *this;
}
