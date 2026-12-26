/**
 ******************************************************************************
 * @file    AppManager.hpp
 * @brief
 ******************************************************************************
 *
 ******************************************************************************
 */

#ifndef __APP_MANAGER_HPP
#define __APP_MANAGER_HPP

#include <cstdint>
#include <cstddef>
#include <memory>

#include "App/MessageManager.hpp"
#include "App/Application.hpp"
#include "App/IconPool.hpp"
#include "Shared/NothrowVec.hpp"
#include "Interfaces/Components/IFileSystem.hpp"
#include "Interfaces/Components/IButtons.hpp"


namespace App
{

class Sorter;

/**
 * @brief Central application manager on the kernel side.
 *
 * Singleton class that manages all application.
 */
class Manager : public App::LifeCycleCallback,
                public Interface::IButtons::Callback
{

public:

    static Manager& GetInstance()
    {
        static Manager sInstance;
        return sInstance;
    }

    void attachCallback(App::LifeCycleCallback *pCallback) { mLifeCycleCb = pCallback; }

    void scan();

    bool addApp(std::shared_ptr<Interface::IFile> file);
    bool addAlias(std::shared_ptr<Interface::IFile> file);
    bool addAppsToRegistry();

    Application* findByPID(uint32_t pid);

    /**
     * @brief   The Clockface application with the given app ID.
     * @note    The type is part of the match, so an ID left over from an app
     *          that is no longer a face resolves to nothing rather than to
     *          the wrong app.
     * @param   appId: uappID of the wanted face; 0 selects the built-in face.
     * @retval  Pointer to the application, nullptr when it is not installed.
     */
    Application* findWatchFace(uint64_t appId);

    /**
     * @brief   The watch face whose GUI is loaded, or nullptr if none is.
     * @details Allocates nothing, unlike findAllByType(): it is asked for on
     *          the way to making room when memory has run out.
     */
    Application* findLoadedWatchFace();

    std::vector<Application*> findAllByType(App::Type t);
    std::vector<Application*> findAllAutorun();
    std::vector<Application*> findAllActive();
    std::vector<Application*> findAll();

    /**
     * @brief   Read one of an app's icons into a caller-provided buffer.
     * @param   app: the app to read from.
     * @param   normal: true for the 60 px icon, false for the 30 px one.
     * @param   dest: where to put it; untouched on failure.
     * @param   destSize: its size. A file claiming a larger icon is refused
     *          rather than allowed to run off the end.
     * @retval  true if the icon was read whole.
     * @note    Reads into @p dest rather than allocating: this is on the icon
     *          path, which runs at up to ten sets a second while a menu
     *          scrolls, and nothing here should be asking the heap for
     *          kilobytes that often.
     */
    bool readIcon(const App::Application *app, bool normal, uint8_t *dest, uint32_t destSize);

    std::vector<App::Item> getAppList(App::Type t);

    /**
     * @brief   Read one app's icons from its file.
     * @param   appId: the app to read; 0 or unknown yields nullptr.
     * @retval  The pair of icons, or nullptr if there is no such app.
     * @note    Two file reads and ~4.5 KB every call -- nothing is cached here.
     *          Ask only for what is about to be drawn, and hold the result for
     *          as long as it is on screen.
     */
    App::IconRef getIconSet(uint64_t appId);

    /**
     * @brief   The ids of the installed apps of one type.
     * @note    Listed by the same rule as getAppList().
     */
    std::vector<uint64_t> getAppIds(App::Type t);

    /**
     * @brief   How many glances a list can hold: the glance apps asked to
     *          start on this visit, or (@p atRest) every installed one.
     *          Only these can be in it, so a list is made exactly this size.
     */
    uint16_t glanceListCapacity(bool atRest) const;

    /**
     * @brief   Fill the glance list for the Glances screen.
     * @details One entry per glance app asked to start on this visit, chosen
     *          by App::SelectGlance(): what it sent, what it showed last time
     *          while it starts, or its name alone on the first visit. Entries
     *          that are live become the app's cached values. Every entry is
     *          shared, not copied: the list holds a pointer to each.
     * @note    Backend thread only: it reads and writes each app's cache.
     * @param   out: made with glanceListCapacity(false).
     * @retval  How many glances were left out: no memory for their names.
     */
    uint32_t getGlancesData(App::GlanceList::Builder &out);

    /**
     * @brief   Fill the glance list while the Glances screen is closed.
     * @details Every installed glance app, chosen by App::SelectGlanceAtRest():
     *          what it showed on the last visit, or its name alone. Sent at
     *          boot and after the USB drive closes, so the GUI holds a full
     *          list before the first visit and the screen opens with every
     *          row on its first frame.
     * @note    Backend thread only: it reads each app's cache.
     * @param   out: made with glanceListCapacity(true).
     * @retval  How many glances were left out: no memory for their names.
     */
    uint32_t getGlancesAtRest(App::GlanceList::Builder &out);

    void autoRun();

    void stopAll();

    /**
     * @brief   Ask every glance app to start its glance, nearest first.
     * @details In the wheel's order (@p order, as the lists are sorted),
     *          starting from the glance @p nearPid and working outwards both
     *          ways (App::GlanceListOrder::ForEachNearestFirst). In install
     *          order if there is no memory to sort them.
     * @note    The requests are sent without waiting. Each app takes its image
     *          slot later, on its own thread, so asking the nearest first
     *          makes them likelier, not certain, to get a slot when there are
     *          not enough for every glance.
     * @param   order: the sort of the glance lists.
     * @param   nearPid: the glance the screen opens on, or 0 for Notifications.
     */
    void startGlances(const App::Sorter &order, uint32_t nearPid);

    /**
     * @brief   Refused glances that may still be asked again on this visit:
     *          asked to start, refused, and asked again fewer than
     *          App::kGlanceRetriesPerVisit times.
     */
    uint32_t refusedGlances() const;

    /**
     * @brief   Ask up to @p max refused glances to start again, nearest
     *          @p nearPid first, in the same order as startGlances().
     * @retval  How many were asked.
     */
    uint32_t retryRefusedGlances(const App::Sorter &order, uint32_t nearPid, uint32_t max);
    void stopGlances();

    /**
     * @brief   Free the instance of every app that has nothing loaded and
     *          nothing pending. See Application::releaseIfIdle().
     * @note    Backend thread only.
     */
    void releaseIdleApps();

private:

    Manager();
    virtual ~Manager();

    // Prevent copying
    Manager(const Manager&) = delete;
    Manager& operator=(const Manager&) = delete;

    // Message lifecycle manager
    App::MessageManager mMessageManager;

    std::vector<App::Application> mApps;

    /// The glance apps in the wheel's order, and the row of @p nearPid in it
    /// (0 for Notifications or an app not there). False if there was no
    /// memory to list them.
    bool sortedGlances(const App::Sorter &order, uint32_t nearPid,
                       App::NothrowVec<App::Application *> &out, size_t &at);

    /// Refused, and may still be asked again on this visit.
    static bool mayRetryGlance(const App::Application &app);

    App::LifeCycleCallback *mLifeCycleCb;

    /// srvPID of the app that currently owns the single home-widget slot, or 0
    /// if none. Last-START-wins; only the owner's UPDATE/STOP take effect; the
    /// slot is cleared when the owner's service stops (onSrvStop).
    uint32_t mWidgetOwnerPid = 0;

    /// Serializes the widget slot: the ownership decision AND the forward to the
    /// Backend are done together under this lock, because the four widget hooks
    /// run on different apps' service threads. Held only across the (bounded)
    /// enqueue into the GUI event queue, so it never blocks unboundedly.
    OS::Mutex mWidgetMutex;

    /// GUI Frame tick timer
    OS::Timer<Manager> mGuiTickTimer;

    /// GLANCE Frame tick timer
    OS::Timer<Manager> mGlanceTickTimer;

    /// Ticks glances that are still settling (see GlanceTiming::kSettlePeriodMs).
    /// Runs alongside the 1 Hz timer rather than in place of it, and stops
    /// itself once no glance is settling.
    OS::Timer<Manager> mGlanceSettleTimer;

    /// Makes each decision to start or stop a glance timer one step with the
    /// state it was made from. Apps start their glances on their own threads
    /// while the timers stop themselves on the timer daemon. Held only around
    /// those decisions. Taken before, never while holding, mAppLifecycleMutex.
    OS::Mutex mGlanceTimerMutex;

    /// Whether each glance timer was last started (true) or stopped (false),
    /// under mGlanceTimerMutex. Decided from these rather than from
    /// isRunning(): a stop called from a timer's own callback is queued until
    /// the callback returns, and isRunning() does not see it, so a glance that
    /// started meanwhile would find the timer running and not start it.
    /// Start and stop commands are carried out in the order they were
    /// queued, which is the order of the decisions made under the lock.
    bool mGlanceTickOn = false;
    bool mGlanceSettleOn = false;

    /// Guards every cross-thread deref of Application::mApp: the tick/button
    /// dispatch runs on the timer-daemon and DebounceDaemon threads while
    /// create()/destroy() run on the Backend thread. Shared by all apps.
    ///
    /// Taken with osWaitForever (OS::MutexCS) everywhere, which cannot hang
    /// because the hold time is always bounded and the lock is deadlock-free:
    ///  - Bounded hold: under the lock we only assign/swap the mApp pointer
    ///    (create/destroy) or run one dispatch -- a queue push capped at
    ///    DualAppComm::SEND_TIMEOUT_MS plus a non-blocking (timeout 0) pool
    ///    allocate. The heavy work (new/init in create, deinit/thread-join/
    ///    delete in destroy) is done OUTSIDE the lock, so no holder ever blocks
    ///    on an unbounded operation while holding it.
    ///  - No deadlock cycle: this is always the outermost lock. It is never
    ///    acquired while holding the message pool / queue / AppInstance::mMutex,
    ///    and the threads that drain those (the app's own GUI/service threads)
    ///    never take this one -- so there is no reverse ordering.
    ///  - Non-recursive-safe: dispatch calls the raw AppInstance methods, not
    ///    the lock-taking Application wrappers, so the lock is never re-entered.
    OS::Mutex mAppLifecycleMutex;


    bool appExists(const App::Info &info) const;

    /// Whether an app belongs in a list shown to the user: the file it was
    /// found in, and the code it runs, are both still there.
    static bool isListable(const App::Application &app);

    /// A glance's row before it has shown anything: its name, and its PID as
    /// its identity. One entry per app, made the first time and kept; null
    /// if there is no memory for it (logged).
    static App::GlanceEntryRef glancePlaceholder(App::Application &app);
    App::Application* contains(const App::Application* ptr);

    void guiTickTimCb(void *arg);
    void glanceTickTimCb(void *arg);
    void glanceSettleTimCb(void *arg);

    bool isGuiTimerRequired();
    bool isGlanceTimerRequired();
    bool isGlanceSettleTimerRequired(uint32_t nowMs);

    // LifeCycleCallback
    virtual void onSrvStart(App::Application *app) override;
    virtual void onSrvStop(App::Application *app) override;
    virtual void onGuiStart(App::Application *app) override;
    virtual void onGuiStop(App::Application *app) override;
    virtual void onIdle(App::Application *app) override;
    virtual void onGuiResume(App::Application *app) override;
    virtual void onGuiSuspend(App::Application *app) override;
    virtual void onGlanceRun(App::Application *app) override;
    virtual void onGlanceStop(App::Application *app) override;
    virtual void onGlanceUpdate(App::Application *app) override;
    virtual void onGuiResumeRequest(App::Application *app) override;
    virtual void onGuiStartFailed(App::Application *app) override;
    virtual void onCapabilities(App::Application *app, const App::Capabilities &caps) override;
    virtual void onNewActivity(App::Application *app) override;
    virtual void onWidgetStart(App::Application *app) override;
    virtual void onWidgetUpdate(App::Application *app, const App::WidgetContent &content) override;
    virtual void onWidgetStop(App::Application *app) override;
    virtual bool onSleepModeRequest(App::Application *app, bool on) override;

    virtual void onPress(Interface::IButtons::Id id) override;
    virtual void onRelease(Interface::IButtons::Id id) override;
    virtual void onClick(Interface::IButtons::Id id) override;
    virtual void onLongPress(Interface::IButtons::Id id) override;
    virtual void onHold_1s(Interface::IButtons::Id id) override;
    virtual void onHold_5s(Interface::IButtons::Id id) override;
    virtual void onHold_10s(Interface::IButtons::Id id) override;

};

} // namespace App2

#endif // __APP_MANAGER_HPP
