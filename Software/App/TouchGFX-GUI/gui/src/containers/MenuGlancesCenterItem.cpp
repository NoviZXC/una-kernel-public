#include <gui/containers/MenuGlancesCenterItem.hpp>

MenuGlancesCenterItem::MenuGlancesCenterItem()
{

}

void MenuGlancesCenterItem::initialize()
{
    MenuGlancesCenterItemBase::initialize();
}

void MenuGlancesCenterItem::setNotifications(uint32_t count, const std::shared_ptr<PhoneNotification> &latest)
{
    if (!contains(notification)) {
        add(notification);
    }

    notification.setVisible(true);
    notification.setLatest(count, latest);
    notification.invalidate();
}
