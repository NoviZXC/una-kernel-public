#ifndef MENUGLANCESITEM_HPP
#define MENUGLANCESITEM_HPP

#include <gui_generated/containers/MenuGlancesItemBase.hpp>

class MenuGlancesItem : public MenuGlancesItemBase
{
public:
    MenuGlancesItem();
    virtual ~MenuGlancesItem() {}

    virtual void initialize();

    void setName(TypedTextId id);
    void setName(const char* name);

protected:
    /**
     * @brief Draw the name as the Track menu draws a row one step from the
     *        centre (OrbitTiers, distance 1).
     * @details The names gliding in the bands (GlanceOrbitFx) hand over to
     *          these rows when it settles, so they must match its last
     *          positions exactly: the same font, colour and rect, centred on
     *          the row the same way.
     */
    void applyOrbitStyle();
};

#endif // MENUGLANCESITEM_HPP
