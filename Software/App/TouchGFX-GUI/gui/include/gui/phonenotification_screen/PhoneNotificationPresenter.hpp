#ifndef PHONENOTIFICATIONPRESENTER_HPP
#define PHONENOTIFICATIONPRESENTER_HPP

#include <gui/model/ModelListener.hpp>
#include <mvp/Presenter.hpp>

using namespace touchgfx;

class PhoneNotificationView;

class PhoneNotificationPresenter : public touchgfx::Presenter, public ModelListener
{
public:
    PhoneNotificationPresenter(PhoneNotificationView& v);

    /**
     * The activate function is called automatically when this screen is "switched in"
     * (ie. made active). Initialization logic can be placed here.
     */
    virtual void activate();

    /**
     * The deactivate function is called automatically when this screen is "switched out"
     * (ie. made inactive). Teardown functionality can be placed here.
     */
    virtual void deactivate();

    virtual ~PhoneNotificationPresenter() {}

    virtual void onUsbConnect() override { }    // Ignore USB

    virtual void onPhoneNotificationNew(std::shared_ptr<PhoneNotification> notification) override;
    virtual void onPhoneNotificationListChanged(const std::vector<std::shared_ptr<PhoneNotification>> &list) override;
    virtual void onPhoneNotificationRemoved(uint32_t uid, bool all) override;
    virtual void onWristRaise() override;
    virtual void onNotificationFacing(bool facing) override;

    void play(PhoneNotification::Category category);

    void stopPlay();

    void close();

    /// Marks every stored message as shown, so none pops up after this one.
    void markAllShown();

    void setDetailsUid(uint32_t uid);
    void openSleepReport();

    void posAction(const std::shared_ptr<PhoneNotification> &notification);

    void negAction(const std::shared_ptr<PhoneNotification> &notification);

    uint32_t getTimePassMs(uint32_t notificationRxTimeMs);

    /// How long the active call has been on, as the watch saw it.
    uint32_t callElapsedMs(const PhoneNotification &call);

    /// Leave the call screen; the call stays off it until it changes state.
    void dismissCall(const std::shared_ptr<PhoneNotification> &call);

    /**
     * @brief  The notifications that arrived as one burst (within 30 s of
     *         each other, see NotifApps::SelectBurst), oldest first. Calls and
     *         notifications already read are left out.
     * @return Number written to out (at most NotifApps::kBurstMax).
     */
    size_t getBurst(std::shared_ptr<PhoneNotification> *out);


private:
    PhoneNotificationPresenter();

    PhoneNotificationView& view;
    bool mIsCall = false;
};

#endif // PHONENOTIFICATIONPRESENTER_HPP
