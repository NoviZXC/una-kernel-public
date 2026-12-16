#include <gui/containers/MenuGlancesItem.hpp>
#include <gui/containers/GlanceOrbitFx.hpp>
#include <gui/containers/OrbitTiers.hpp>

MenuGlancesItem::MenuGlancesItem()
{

}

void MenuGlancesItem::initialize()
{
    MenuGlancesItemBase::initialize();
    applyOrbitStyle();
}

void MenuGlancesItem::setName(TypedTextId id)
{
    Unicode::snprintf(textBuffer, TEXT_SIZE, "%s", touchgfx::TypedText(id).getText());
    text.invalidate();
}

// One line in the tier's font, the same height whatever the name, so the text
// is placed once, here, for every name it will show.
void MenuGlancesItem::applyOrbitStyle()
{
    const OrbitTiers::LabelTier &tier = OrbitTiers::pickTier(1.0f);
    const touchgfx::TypedText font(tier.fontCentred);
    const int16_t h = static_cast<int16_t>(font.getFont()->getHeight());
    text.setTypedText(font);
    text.setColor(tier.color);
    text.setPosition(GlanceOrbitFx::kNameX, static_cast<int16_t>((getHeight() - h) / 2),
                     GlanceOrbitFx::kNameW, h);
}

void MenuGlancesItem::setName(const char* name)
{
    Unicode::fromUTF8(reinterpret_cast<const uint8_t*>(name), textBuffer, TEXT_SIZE);
    text.invalidate();
}