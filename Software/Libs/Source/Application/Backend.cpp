/**
 ******************************************************************************
 * @file    Backend.cpp
 * @brief   Backend. Main watch logic.
 ******************************************************************************
 *
 ******************************************************************************
 */

#include "Backend.hpp"
#include "SDK/SensorLayer/DataParsers/SensorDataParserAccelerometer.hpp"

#define LOG_MODULE_PRX      "Backend"
#define LOG_MODULE_LEVEL    LOG_LEVEL_INFO
#include "Logger.h"

#include <algorithm>

#include "System.hpp"
#include "Rtc.hpp"
#include "Power.hpp"
#include "ComponentFactory.hpp"
#include "AppSurface.hpp"
#include "Buzzer.hpp"
#include "Vibro.hpp"
#include "Backlight.hpp"
#include "HWButtons.hpp"
#include "SettingsManager.hpp"
#include "SettingsLocalManager.hpp"
#include "SettingsDebugManager.hpp"
#include "Pmic.hpp"
#include "SettingsAccessories.hpp"
#include "SDK/Messages/AccessoryMessages.hpp"
#include "App/Manager.hpp"
#include "App/AccessoryManager.hpp"
#include "Instances/InstanceActivityService.hpp"
#include "Instances/InstanceDailyHealthService.hpp"
#include "Debug/ActivityWatcher.hpp"
#include "Time/TimePorting.hpp"
#include "Time/CivilTime.hpp"
#include "Time/PhoneTime.hpp"
#include "File.hpp"

#include "Instances/InstanceI2C.hpp"
#include "Instances/InstanceSensorLayer.hpp"
#include "Instances/InstanceMagCal.hpp"
#include "Instances/InstanceMagCalRunner.hpp"
#include "SensorLayer/Core/SensorManager.hpp"

#include "App/AppSorter.hpp"
#include "App/AppSorterFreqUse.hpp"
#include "App/ImageHeap.hpp"

#include "flash_diskio.h"

#include "GpsAiroha.hpp"
#include "app_touchgfx.h"
#include "Crash/CrashDump.h"

#include "BleLogger.hpp"
#include "Loggers/SystemLogger.hpp"
#include "SleepMode/SleepSchedule.hpp"
#include "SDK/SensorLayer/SensorDataBatch.hpp"
#include "SDK/SensorLayer/DataParsers/SensorDataParserWristMotion.hpp"

#include <string>
#include <cstring>

namespace {

// The FatFs volume the USB drive exposes: UNA WATCH, USER_ROOT_DIR ("2:"),
// FLASH_DISK_USR in the disk layer.
constexpr uint8_t kUserVolume = 2;

// Push the user-configured moderate-intensity HR cutoff into the
// activity-minute tracker's HR path. The zone-1 upper bound
// (heartRateZones.thresholds[0], ~50% HRmax) is the WHO lower bound of
// moderate activity. Reads the just-saved/loaded value from the settings
// singleton, so callers only need to ensure the manager is current first.
// Called at boot and on every path that can change heartRateZones (BLE
// settings.json write, USB MSD disconnect).
void applyActivityHrThreshold()
{
    Instance::ActivityService::getInstance().getFeatureCenter()
        .setActivityHrThresholdBpm(
            Settings::Manager::GetInstance()
                .getSettings().heartRateZones.thresholds[0]);
}

} // namespace

void Backend::run()
{
    mGuiRxQueue.init("GuiRx");
    mGuiTxQueue.init("GuiTx");
    mTimeMutex.init("BackendTime", true);

    mMinuteTimer.init("MinuteTim", this, &Backend::minuteTimCallback, true, nullptr);
    mBleMonitorTimer.init("BleMonitorTim", this, &Backend::bleMonitorTimCallback, true, nullptr);
    mFindPhoneTimer.init("FindPhoneTim", this, &Backend::findPhoneTimCallback, false, nullptr);
    mMusicHoldTimer.init("MusicHoldTim", this, &Backend::musicHoldTimCallback, false, nullptr);

    WatchSettingsDebug settingsDebug = Settings::DebugManager::GetInstance().getSettings();
    if (settingsDebug.battCfg.logEnable) {
        // battCfg.period == 0 means "use the production default"; nonzero
        // overrides (handy for shorter R&D periods via the debug JSON).
        constexpr uint32_t kBatteryLogDefaultPeriodSec = 60;
        const uint32_t period = settingsDebug.battCfg.period
                              ? settingsDebug.battCfg.period
                              : kBatteryLogDefaultPeriodSec;
        mBatteryLogger = std::make_unique<Component::BatteryLogger>();
        mBatteryLogger->init(period);
    }

    mThread.init(LOG_MODULE_PRX, this, &Backend::thread, osPriorityNormal);
}

Backend::Backend()
    : mBleFileSystem(FS::FileSystem::GetInstance(), BLE_ROOT_DIR)
    , mAltitudeStorage(Driver::Rtc::GetInstance(),
                       RTC_BRK_REG_WATCH_ALTITUDE,
                       RTC_BRK_REG_WATCH_ALTITUDE_CRC)
    , mSettings(Settings::AppSorting::GetInstance().getSettings())
    , mWristWake(SDK::Sensor::Type::WRIST_MOTION, this)
    , mGlanceAccel(SDK::Sensor::Type::ACCELEROMETER, this, 50, 100)
{
}

void Backend::thread()
{
    LOG_INFO("Device ID %s\n", Driver::System::GetDeviceIdStr());

    HWButtons::GetInstance().attachCallback(this);
    ErrorMonitor::GetInstance().attachStatusCallback(this);

    // Restarted by software with the cable in (a `reset` from the USB CLI, a
    // kernel install): the drive stays closed unless
    // usbCfg.reopenAfterReset, and the watch comes up usable on the cable.
    // Only a software reset: a power-on with the cable in (a flat watch
    // plugged into a computer) or a watchdog restart behaves like a plug-in
    // and opens the drive, as without this hold. Held, rather than skipping
    // one event, so a host that configures the device late, or twice, is
    // covered too. Set before attaching to UsbDevice, so no notification can
    // get in first; cleared by an unplug or `usb drive on`.
    if (Driver::System::GetResetReason() == Driver::System::ResetReason::SOFTWARE &&
            Pmic::GetInstance().isUsbDetected() &&
            !Settings::DebugManager::GetInstance().getSettings().usbCfg.reopenAfterReset) {
        LOG_INFO("USB cable in after a software reset; drive held closed\n");
        mMsdHeld = true;
    }

    UsbDevice::GetInstance().attachCallback(this);

    // main() starts USB before this thread runs. With the cable already in
    // a host can configure the device before the line above, and that
    // onHostConfigured() went to no one: the volume never opened until the
    // cable was replugged. Catch up on it here. Only queued, so it is
    // handled after the apps below have started, as on a normal plug-in; if
    // the notification also arrives, MsdOpen's mMsdOpen check drops the
    // second one. The handler drops it while the drive is held (above).
    if (UsbDevice::GetInstance().isHostConfigured()) {
        LOG_INFO("USB host configured the device before Backend started\n");
        onHostConfigured();
    }

    ComponentFactory &factory = ComponentFactory::GetInstance();

    minuteTimCallback(nullptr);    // Start timer to update minutes

    DeviceInfo deviceInfo {};
    deviceInfo.name = Driver::System::GetModelNameStr();
    deviceInfo.manufacturer = Driver::System::GetManufacturerNameStr();
    deviceInfo.id = Driver::System::GetDeviceIdStr();
    deviceInfo.serialNumber = Driver::System::GetMcuUidStr();
    deviceInfo.swVersion = Driver::System::GetBuildVersionStr();
    sendEventToGui(B2GEvent::DevInfo{deviceInfo});

    //Settings
    WatchSettings settings = Settings::Manager::GetInstance().getSettings();
    sendEventToGui(B2GEvent::Settings{settings});

    WatchSettingsLocal settingsLocal = Settings::LocalManager::GetInstance().getSettings();
    sendEventToGui(B2GEvent::SettingsLocal{settingsLocal});
    applyTimeZone(settingsLocal.clock.timeZone);

    WatchSettingsDebug settingsDebug = Settings::DebugManager::GetInstance().getSettings();

    // External-accessory config (feature flag + remembered straps) for the
    // Settings -> Sensors screen.
    Settings::Accessories::GetInstance().load();
    sendAccessoryConfig();
    // Receive live acquisition status from the central link.
    if (Ble::AccessoryCentral *c = Ble::AccessoryCentral::instance()) {
        c->attachStatusCallback(this);
    }

    // Power
    Power::GetInstance().attachStatusCallback(this);

    // From here onUsbDetected(false) clears the boot hold on an unplug (see
    // there). An unplug before this went to no one if BCD had found no port,
    // and the hold would outlive the cable: the next plug-in would not open
    // the drive. Read the cable again now that both callbacks are wired up.
    if (mMsdHeld && !Pmic::GetInstance().isUsbDetected()) {
        LOG_INFO("USB cable gone during startup; hold cleared\n");
        mMsdHeld = false;
    }

    sendEventToGui(B2GEvent::BatteryLevel{ Power::GetInstance().getBatteryLevel()});
    sendEventToGui(B2GEvent::BatteryCharge{ Power::GetInstance().isCharging()});
    sendEventToGui(B2GEvent::ChargingBlocked{ Power::GetInstance().isChargingInhibited()});
    sendEventToGui(B2GEvent::UsbConnect{ Power::GetInstance().isUsbDetected()});



    // BLE
    Interface::IBle &ble = factory.getBle();

    if (factory.isBlePresent()) {
        ble.attachStatusCallback(this);

        char fullBleName[32] {};
        snprintf(fullBleName, sizeof(fullBleName), "%s %s",
                Driver::System::GetModelNameStr(),
                Driver::System::GetDeviceIdStr());
        ble.setName(fullBleName);

        loadCoreModuleInfo();

        pBleDeviceInformationService =
                new (std::nothrow) Ble::DeviceInformationService(ble,
                        Driver::System::GetManufacturerNameStr(),
                        Driver::System::GetModelNameStr(),
                        Driver::System::GetMcuUidStr(),
                        Driver::System::GetBuildVersionStr(),
                        mCoreModuleInfo.revision);

        pBleCurrentTimeService = new (std::nothrow) Ble::CurrentTimeService(ble, this, true);

        pBleBatteryService = new (std::nothrow) Ble::BatteryService(ble, this);

        pBleFileTransferService = new (std::nothrow) Ble::FileTransferService(ble, this, mBleFileSystem);

        pBleCustomCommandService = new (std::nothrow) Ble::CustomCommandService(ble, this);



        if (settingsDebug.bleCfg.useNUS) {
            pBleNordicUartService = new (std::nothrow) Ble::NordicUartService(ble, &BleLogger::GetInstance());
        } else {
            pBleNotificationService = new (std::nothrow) Ble::NotificationService(ble);
            pBleNotificationService->attachCallback(this);
            pBleNotificationService->enablePhoneNotification(settings.phone.notifications);
        }

        if (pBleCustomCommandService) {
            pBleMediaService = new (std::nothrow) Ble::MediaService(ble, *pBleCustomCommandService);
            pBleMediaService->attachCallback(this);
        }

        if (settingsDebug.bleCfg.useNUS && settingsDebug.logCfg.logToBLE &&
                pBleNordicUartService)
        {
            BleLogger::GetInstance().start(*pBleNordicUartService);
        }

        if (settingsDebug.bleCfg.useNUS && settingsDebug.fusionCfg.logToBLE &&
                pBleNordicUartService)
        {
            mAccelBleLogger.init(*pBleNordicUartService);
        }


        if (!ble.enable()) {
            ble.enable(); // Try again
        }

        ble.startAdvertising();

        // Start BLE monitor timer
        mBleMonitorTimer.start(skBleMonitorPeriodMs);

        sendEventToGui(B2GEvent::BleBond{ble.getBondedCount()});
    } else {
#if 1   // For debug only, just for skip startup screens
        sendEventToGui(B2GEvent::BleBond{1});
#endif
    }


    Instance::SensorLayer &sl = Instance::SensorLayer::getInstance();
    sl.init();

    // Activity service runs the FSM + sensor policy.
    Activity::Service& acs =
            Instance::ActivityService::getInstance().getService();
    acs.init();

    // Seed the activity-minute HR cutoff from the persisted HR zones;
    // kept in sync afterwards wherever heartRateZones can change.
    applyActivityHrThreshold();

    // No app runs yet, so no app holds sleep mode: one that only app holds
    // kept on before the restart goes back off. Then a window may have
    // started or ended while the watch was off. Then lift-to-wake, which
    // needs the sensor layer up.
    applySleepHolds();
    applySleepSchedule();
    updateLiftToWake();

    // DailyHealth pulls cumulative counters from Activity through
    // IActivityDataSource and computes per-day deltas. Sink sensors
    // (HRMetrics, DailyStepCounter, DailyFloorCounter,
    // DailyActivityTime) are already wired as DailyHealth::Service::Callback
    // subscribers in Instance::SensorLayer::init().
    DailyHealth::Service &dhs =
        Instance::DailyHealthService::getInstance().getService();
    dhs.init();
    dhs.attachCallback(this);

    // Update GUI with actual information
    onDailyValuesChange(dhs.getCurrentRecord());

#if 0
    // Debug helper that prints the IActivityDataSource snapshot every
    // ~10 s. Useful during bring-up.
    Debug::ActivityWatcher::getInstance().init();
#endif

    // Apps can only read the workouts folder, so it has to exist before any
    // runs; creating it also shows a USB user where workout files go.
    // mkdir() makes 2:/Workouts on the way and is a no-op once both exist.
    if (!FS::FileSystem::GetInstance().mkdir(WORKOUTS_SCHEDULE_DIR_PATH)) {
        LOG_ERROR("Failed to create %s\n", WORKOUTS_SCHEDULE_DIR_PATH);
    }

#if 1
    LOG_DEBUG("Scan apps\n");
    App::Manager &appmgr = App::Manager::GetInstance();
    appmgr.attachCallback(this);
    AppSurface::GetInstance().attachCallback(this);
    if (HWButtons::GetInstance().get(Interface::IButtons::Id::SW1) == false) {
        appmgr.scan();

        // Every installed glance by name, kept by the GUI until the first
        // visit: the screen opens with all its rows on its first frame
        // instead of waiting for the glance apps to be asked to start.
        sendGlancesAtRest("boot");

        // Loaded before the autorun services, so it is ready to draw the
        // moment the home screen asks for it, rather than being read off the
        // file system while the user waits. Not put on screen here: no screen
        // has said it is up yet.
        prepareWatchFace(Settings::LocalManager::GetInstance()
                .getSettings().watchfaceAppId);

        appmgr.autoRun();
    }

    Interface::IGps &gps = factory.getGps();

    Interface::IGps::EpoPeriod period = gps.getEpoFilePeriod();
    LOG_INFO("EPO period: GPS: %u-%u, GLO: %u-%u, GAL: %u-%u, BD: %u-%u, QZZS: %u-%u\n",
                period.gps.start, period.gps.end,
                period.glonass.start, period.glonass.end,
                period.galileo.start, period.galileo.end,
                period.beidou.start, period.beidou.end,
                period.qzss.start, period.qzss.end);
    gps.attachCallback(this);
    sendEpoTimeToGui(period);
#endif

    float altitude;
    if (mAltitudeStorage.get(altitude)) {
        Instance::SensorLayer::getInstance().getSensorBarometer().computeP0(altitude);
    }

    // Ahead of Booted, so the first screen that wants it already has it
    sendEventToGui(B2GEvent::AppSurfaceConfig{ AppSurface::GetInstance().getInfo() });

    // Ready to handle event from GUI
    sendEventToGui(B2GEvent::Booted{});

    factory.getBacklight().on(backlightTimeoutMs());

    ErrorMonitor::GetInstance().run();

    for (;;) {

        G2BEvent::Data data;
        if (receiveBackendEvent(data)) {
            evtHandler(data);
        }

    }
}

void Backend::minuteTimCallback(void *arg)
{
    (void)arg;

    time_t now = time(nullptr);
    std::tm localTime;
    if (localtime_r(&now, &localTime) == nullptr) {
        LOG_ERROR("failed to get localtime\n");
        return;
    }

    // Get time to the end of the minute
    uint32_t nextWaitTimeMs = 1000 * (60 - localTime.tm_sec);
    // The next check will be when the number of minutes changes.
    mMinuteTimer.start(nextWaitTimeMs);

    sendEventToGui(B2GEvent::Time {localTime});

    // Timer task: the settings belong to the backend thread.
    sendEventToBackend(G2BEvent::SleepScheduleCheck {});
}

uint32_t Backend::backlightTimeoutMs()
{
    return 1000u * Settings::LocalManager::GetInstance().getSettings().backlight.timeoutS;
}

void Backend::applySleepSchedule()
{
    // Before the first sync the RTC holds no real time, and acting on it would
    // start or end sleep at some arbitrary hour.
    if (!Driver::Rtc::GetInstance().isTimeSet()) {
        return;
    }

    // While the volume is open to a PC the settings file is the PC's. The
    // schedule acts on its answer changing, so the first minute after the
    // volume closes catches up on anything missed.
    if (mMsdOpen) {
        return;
    }

    time_t now = time(nullptr);
    std::tm localTime;
    if (localtime_r(&now, &localTime) == nullptr) {
        LOG_ERROR("failed to get localtime\n");
        return;
    }

    Settings::LocalManager &slm = Settings::LocalManager::GetInstance();
    WatchSettingsLocal settings = slm.getSettings();

    const uint16_t minute = static_cast<uint16_t>(localTime.tm_hour * 60 + localTime.tm_min);
    if (!SleepMode::evaluate(settings, SleepMode::dayFromTmWday(localTime.tm_wday), minute,
                             mSleepHolds.any())) {
        return;
    }

    LOG_INFO("Sleep schedule: %s%s\n", settings.sleep.active ? "asleep" : "awake",
             settings.sleep.heldByApps ? " (held by an app until it lets go)" : "");
    slm.saveSettings(settings);
    mSleepGuiStale = !sendEventToGui(B2GEvent::SettingsLocal {settings});
    updateLiftToWake();
}

void Backend::applySleepHolds()
{
    mSleepHoldCount.store(mSleepHolds.count());

    // While the volume is open to a PC the settings file is the PC's; the
    // holds are kept, and the first minute after it closes applies them.
    if (mMsdOpen) {
        return;
    }

    Settings::LocalManager &slm = Settings::LocalManager::GetInstance();
    WatchSettingsLocal settings = slm.getSettings();

    if (!SleepMode::applyHolds(settings, mSleepHolds.any())) {
        return;
    }

    LOG_INFO("Sleep mode %s (%u app hold%s)\n", settings.sleep.active ? "on" : "off",
             static_cast<unsigned>(mSleepHolds.count()), mSleepHolds.count() == 1 ? "" : "s");
    slm.saveSettings(settings);
    mSleepGuiStale = !sendEventToGui(B2GEvent::SettingsLocal {settings});
    updateLiftToWake();
}

bool Backend::releaseStoppedSleepHolds()
{
    if (!mSleepHolds.any()) {
        return false;
    }

    // An app that stopped while its stop report was dropped, or between the
    // report and now, still holds: look at what actually runs.
    const uint8_t released = mSleepHolds.releaseStopped(&Backend::isAppRunning);

    if (released != 0) {
        LOG_INFO("Sleep mode: %u hold%s released, app stopped\n",
                 static_cast<unsigned>(released), released == 1 ? "" : "s");
    }
    return released != 0;
}

bool Backend::isAppRunning(uint64_t appId)
{
    for (const App::Application *app : App::Manager::GetInstance().findAllActive()) {
        if (app->getAppID() == appId && (app->isSrvRun() || app->isGuiRun())) {
            return true;
        }
    }
    return false;
}

void Backend::updateLiftToWake()
{
    const bool want = SleepMode::liftToWake(Settings::LocalManager::GetInstance().getSettings());
    if (want == mWristWake.isConnected()) {
        return;
    }

    LOG_INFO("Lift to wake %s\n", want ? "on" : "off");
    if (want) {
        mWristWake.connect();
    } else {
        mWristWake.disconnect();
    }
}

void Backend::onSdlNewData(uint16_t                 handle,
                           const SDK::Sensor::Data* base,
                           uint16_t                 count,
                           uint16_t                 stride)
{
    if (count == 0) {
        return;
    }

    if (mGlanceAccel.matchesDriver(handle)) {
        SDK::Sensor::DataBatch data(base, count, stride);
        bool glance = false;
        for (uint16_t i = 0; i < count; ++i) {
            SDK::SensorDataParser::Accelerometer a(data[i]);
            float x = 0, y = 0, z = 0;
            if (a.getXYZ(x, y, z)) {
                glance = mGlance.feed(x, y, z, a.getTimestamp()) || glance;
            }
        }
        if (glance) {
            LOG_INFO("Notification glance\n");
            ComponentFactory::GetInstance().getBacklight().on(backlightTimeoutMs());
            sendEventToGui(B2GEvent::WristRaise {});
        }
        if (mGlance.facing() != mGlanceFacing) {
            mGlanceFacing = mGlance.facing();
            sendEventToGui(B2GEvent::NotificationFacing {mGlanceFacing});
        }
        return;
    }

    if (!mWristWake.matchesDriver(handle)) {
        return;
    }

    SDK::Sensor::DataBatch data(base, count, stride);
    if (SDK::SensorDataParser::WristMotion(data[0]).isDataValid()) {
        ComponentFactory::GetInstance().getBacklight().on(backlightTimeoutMs());
        sendEventToGui(B2GEvent::WristRaise {});
    }
}

void Backend::bleMonitorTimCallback(void *arg)
{
    Interface::IBle &ble = ComponentFactory::GetInstance().getBle();

    if (ble.isConnected()) {
        return;
    }

    if (ble.isAdvertise()) {
        return;
    }

    if (ble.isEnabled()) {
        if (!ble.isAlive()) {
            LOG_WARNING("BLE chip not responding, restarting\n");
            ble.disable();
            // Fall through to enable() on next timer tick
            return;
        }
        if (ble.isBonded()) {
            LOG_WARNING("Restart BLE advertising\n");
            ble.startAdvertising();
        }
        return;
    }

    LOG_WARNING("Restart BLE\n");
    if (ble.enable()) {
        bool isBonded = ble.isBonded();

        // Update bond state in GUI
        sendEventToGui(B2GEvent::BleBond {ble.getBondedCount()});

        if (isBonded) {
            ble.startAdvertising();
        }
    }

}

void Backend::findPhoneTimCallback(void *arg)
{
    (void)arg;

    // On the timer task, so a CCS send that waits for the BLE TX pool holds
    // up the timer task and not the backend thread.
    if (!mFindPhoneActive.load()) {
        return;
    }

    if (pBleCustomCommandService) {
        pBleCustomCommandService->sendEventFindPhoneAlert(true);
    }

    // The screen follows the subscription, not the send's result: a send can
    // also fail for a moment (e.g. the notification queue is full) while the
    // phone is listening, and that must not flip the screen to waiting.
    const bool reached = pBleCustomCommandService
            && pBleCustomCommandService->isEventSubscribed();

    // Only a change is sent, not every second. It is recorded whether or not
    // the GUI queue took it: a caller may report a drop but must not retry
    // (mGuiTxQueue), and the screen asks again each time it opens. If the
    // screen was reopened since the value was read, the exchange fails and
    // the next tick tells the new screen.
    int8_t told = mFindPhoneReached.load();
    const int8_t state = reached ? 1 : 0;
    if (state != told) {
        if (!sendEventToGui(B2GEvent::FindPhoneStatus {reached})) {
            LOG_WARNING("FindPhone: status dropped (GUI queue full)\n");
        }
        mFindPhoneReached.compare_exchange_strong(told, state);
    }

    // Rearm for the next alert, unless the screen closed or the phone
    // answered while this one was being sent.
    if (mFindPhoneActive.load() && !mFindPhoneTimer.start(kFindPhoneAlertPeriodMs)) {
        LOG_ERROR("FindPhone: could not rearm the alert timer\n");
    }
}

void Backend::stopFindPhoneTimer()
{
    if (mFindPhoneTimer.isRunning() && !mFindPhoneTimer.stop()) {
        LOG_ERROR("FindPhone: could not stop the alert timer\n");
    }
}

bool Backend::isBleFirmwareFile(std::string_view path)
{
    // "2:/Update/*.ota"
    auto isFwFile = [](std::string_view prefix,
            std::string_view suffix, std::string_view path) {

        return path.size() >= prefix.size() + suffix.size() &&
               path.substr(0, prefix.size()) == prefix &&
               path.substr(path.size() - suffix.size()) == suffix;
    };

    return isFwFile(UPDATE_DIR_PATH, OTA_FILE_EXTENSION, path);
}

bool Backend::isBleAppFile(std::string_view path)
{
    // "2:/Apps/*/*.uapp"
    auto isFwFile = [](std::string_view prefix,
            std::string_view suffix, std::string_view path) {

        return path.size() >= prefix.size() + suffix.size() &&
               path.substr(0, prefix.size()) == prefix &&
               path.substr(path.size() - suffix.size()) == suffix;
    };

    return isFwFile(APPS_DIR_PATH, APP_FILE_EXTENSION, path);
}

bool Backend::isBleSettingsFile(std::string_view path)
{
    // "2:/settings.json"
    return path == SETTINGS_FILE_FULL_PATH;
}

bool Backend::isBleEpoFile(std::string_view path)
{
    // "2:/GPS_EPO/*.DAT"
    auto isFwFile = [](std::string_view prefix,
            std::string_view suffix, std::string_view path) {

        return path.size() >= prefix.size() + suffix.size() &&
               path.substr(0, prefix.size()) == prefix &&
               path.substr(path.size() - suffix.size()) == suffix;
    };

    return isFwFile(GPS_EPO_FILE_DIR_PATH, PS_EPO_FILE_EXTENSION, path);
}

void Backend::sendEpoTimeToGui(Interface::IGps::EpoPeriod period)
{
    // find minimum end value
    uint32_t minH = UINT32_MAX;
    minH = period.gps.end < minH ? period.gps.end : minH;
    minH = period.glonass.end < minH ? period.glonass.end : minH;
    minH = period.galileo.end < minH ? period.galileo.end : minH;
    minH = period.beidou.end < minH ? period.beidou.end : minH;
    minH = period.qzss.end < minH ? period.qzss.end : minH;

    // convert to relative time
    std::time_t t = Interface::IGps::EpoPeriod::toTimeT(minH);
    time_t now = time(nullptr);

    uint32_t hoursLeft = 0;

    if (t > now) {
        hoursLeft = (t - now) / 3600;
    }
    sendEventToGui(B2GEvent::GpsEpoTime { hoursLeft });
}

bool Backend::receiveGuiEvent(B2GEvent::Data &data)
{
    if (!mGuiTxQueue.pop(data, 0)) {
        return false;
    }

    // On the GUI thread, as it takes the event. A glance list taken is the
    // moment the next one may be built: anything reported since this one was
    // built asks for it now, so the screen gets it on its next frame and never
    // has two lists waiting (see App::GlanceListSignal). A list sent at rest
    // was never in flight, so taking it says nothing about the visit's, and
    // a list from a visit that has ended says nothing about this one.
    const auto *glances = std::get_if<B2GEvent::UserAppGlanceList>(&data);
    if (glances && !glances->atRest && mGlanceList.delivered(glances->visit)) {
        if (!sendEventToBackend(G2BEvent::AppGlancesChanged{glances->visit})) {
            mGlanceList.postFailed(glances->visit);
        }
    }
    return true;
}

bool Backend::sendEventToBackend(const G2BEvent::Data &data)
{
    return mGuiRxQueue.push(data, 0);
}

void Backend::onFrame()
{
    // One frame, and nothing follows from it: the pixels are already on the
    // surface, and carrying them to the panel is the whole of the work. This
    // is why an app drawing slowly leaves the kernel with no beat to keep.
    TouchGFX_RequestFrame();
}

bool Backend::sendEventToGui(const B2GEvent::Data &data)
{
    // Queued before the frame is asked for, so the frame that answers cannot
    // arrive ahead of what it is being asked to carry.
    const bool pushed = mGuiTxQueue.push(data, 0);

    // Frames are not asked for one at a time in general: this is a no-op while
    // the kernel draws at its steady rate, and only bites on a screen where
    // nothing of the kernel's own moves and the beat has been stopped.
    TouchGFX_ForceFrame();

    return pushed;
}

bool Backend::receiveBackendEvent(G2BEvent::Data &data)
{
    return mGuiRxQueue.pop(data);
}


// GUI event handlers
void Backend::evtHandler(const G2BEvent::Data &data)
{
    std::visit([](const auto &event) {
        GetInstance().guiHandler(event);
    }, data);
}

void Backend::guiHandler(const G2BEvent::Shutdown &evt)
{
    LOG_INFO("Shutdown\n");
    App::Manager::GetInstance().stopAll();

    // Persist the in-progress day before the watch loses power.
    trendSave();
    Instance::DailyHealthService::getInstance().getService().flush();
    Instance::DailyHealthService::getInstance().getService().deinit();

    // Flush the final battery log record and close the file cleanly.
    // No-op if logging was disabled at boot (unique_ptr is null).
    mBatteryLogger.reset();

    Power::GetInstance().powerOff();
}

void Backend::guiHandler(const G2BEvent::BacklightCtrl &evt)
{
    if (evt.state) {
        ComponentFactory::GetInstance().getBacklight().on(evt.timeOn);
    } else {
        ComponentFactory::GetInstance().getBacklight().off();
    }
}

void Backend::guiHandler(const G2BEvent::BuzzerCtrl &evt)
{
    // A stop is not an alert, so it must pass even while muted: the flag can
    // already be set by the time a stop arrives -- the notification screen
    // emits one when it closes -- and dropping it would leave the hardware
    // running. Muting does not itself emit a stop.
    if (evt.num == 0) {
        Buzzer::GetInstance().stop();
        return;
    }

    WatchSettingsLocal settings = Settings::LocalManager::GetInstance().getSettings();

    if (!settings.alertMutedFlag) { // Alerts from GUI
        Buzzer::GetInstance().play(evt.notes, evt.num);
    }
}

void Backend::guiHandler(const G2BEvent::VibroCtrl &evt)
{
    if (evt.num == 0) {
        Vibro::GetInstance().stop();
        return;
    }

    WatchSettingsLocal settings = Settings::LocalManager::GetInstance().getSettings();

    // Muting covers haptics, not just sound -- matching the buzzer above and
    // the app-side REQUEST_VIBRO_PLAY handler in Application.cpp. Without this
    // the mute flag left phone-notification and low-battery alerts vibrating.
    if (!settings.alertMutedFlag) { // Alerts from GUI
        Vibro::GetInstance().playScaled(evt.notes, evt.num, 0, evt.gain);
    }
}

void Backend::guiHandler(const G2BEvent::BleStartPairing &evt)
{
    LOG_DEBUG("BleStartPairing\n");
    if (!ComponentFactory::GetInstance().getBle().pair()) {
        sendEventToGui(B2GEvent::BlePair { false });
    }
}

void Backend::guiHandler(const G2BEvent::BleAbortPairing &evt)
{
    LOG_DEBUG("BleAbortPairing\n");
    Interface::IBle& ble = ComponentFactory::GetInstance().getBle();

    if (ble.isConnected()) {
        ble.disconnect();
    } else {
        ble.stopAdvertising();  // Stop pairing advertising
    }
    if (ble.isBonded()) {
        ble.startAdvertising(); // Start normal advertising
    }
}

void Backend::guiHandler(const G2BEvent::BleUnpair &evt)
{
    LOG_DEBUG("BleUnpair\n");
    Interface::IBle& ble = ComponentFactory::GetInstance().getBle();
    ble.unpair();
    // Update bonding status
    sendEventToGui(B2GEvent::BleBond{ ble.getBondedCount() });
}

void Backend::guiHandler(const G2BEvent::BleStartFCC &evt)
{
    LOG_DEBUG("BleStartFCC. ch %u, frq %u MHz\n", evt.channel.number, evt.channel.frequency);

    mBleMonitorTimer.stop();

    Interface::IBle& ble = ComponentFactory::GetInstance().getBle();
    ble.startTxFCC(evt.channel.number);
}

void Backend::guiHandler(const G2BEvent::BleStopFCC &evt)
{
    LOG_DEBUG("BleStopFCC\n");
    Interface::IBle& ble = ComponentFactory::GetInstance().getBle();
    uint32_t packets = 0;
    ble.stopTxFCC(packets);

    // Restart BLE
    bleMonitorTimCallback(nullptr);
    // Restart BLE monitor timer
    mBleMonitorTimer.start(skBleMonitorPeriodMs);
}

namespace {
// The morning sleep report is posted as a notification made on the watch.
// Its uid sits far from the small, incrementing ids phones use.
constexpr uint32_t skLocalUidMask = 0xFFFF0000u;
constexpr uint32_t skSleepUidBase = 0x5EE90000u;
bool isLocalNotification(const std::shared_ptr<PhoneNotification>& n)
{
    return n && (n->getUid() & skLocalUidMask) == skSleepUidBase;
}
} // namespace

void Backend::guiHandler(const G2BEvent::PhoneNotificationPositiveAction &evt)
{
    LOG_DEBUG("PhoneNotificationPositiveAction\n");
    if (isLocalNotification(evt.notification)) {
        return;   // no phone behind it
    }
    if (pBleNotificationService) {
        pBleNotificationService->positiveAction(evt.notification);
    }
}

void Backend::guiHandler(const G2BEvent::PhoneNotificationNegativeAction &evt)
{
    LOG_DEBUG("PhoneNotificationNegativeAction\n");
    if (isLocalNotification(evt.notification)) {
        // A phone would confirm the clear with a removal; do it ourselves.
        sendEventToGui(B2GEvent::PhoneNotificationRemove {evt.notification->getUid(), false});
        return;
    }
    if (pBleNotificationService) {
        pBleNotificationService->negativeAction(evt.notification);
    }
}

void Backend::guiHandler(const G2BEvent::MediaRemoteCommand &evt)
{
    LOG_DEBUG("MediaRemoteCommand %u\n", evt.command);
    if (pBleMediaService) {
        pBleMediaService->sendRemoteCommand(evt.command);
    }
}

void Backend::guiHandler(const G2BEvent::FindPhone &evt)
{
    LOG_DEBUG("FindPhone %s\n", evt.enable ? "on" : "off");
    if (evt.enable) {
        // The first alert goes almost at once rather than a second from now,
        // and tells the screen whether a phone is there to hear it. It runs on
        // the timer task like the rest. A timer callback from a previous
        // session may still be running; the compare-exchange in
        // findPhoneTimCallback keeps it from undoing this reset.
        mFindPhoneReached.store(-1);
        mFindPhoneActive.store(true);

        if (!mFindPhoneTimer.start(kFindPhoneFirstAlertMs)) {
            mFindPhoneActive.store(false);
            sendEventToGui(B2GEvent::FindPhoneConfirmation {});
        }
    } else {
        mFindPhoneActive.store(false);
        stopFindPhoneTimer();
        if (pBleCustomCommandService) {
            pBleCustomCommandService->sendEventFindPhoneAlert(false);
        }
    }
}

void Backend::guiHandler(const G2BEvent::RequestEpo &evt)
{
    LOG_DEBUG("RequestEpo\n");

    Interface::IGps::EpoPeriod period = ComponentFactory::GetInstance().getGps().getEpoFilePeriod();
    sendEpoTimeToGui(period);
}

bool Backend::clearAppData(const char* path)
{
    FILINFO fno{};
    DIR     dir{};
    FRESULT fr = f_opendir(&dir, path);
    if (fr != FR_OK) {
        return false;
    }

    auto filter = [](const TCHAR* p, const FILINFO* fno) -> bool {
        (void) fno;

        const char* ext = strrchr(p, '.');

        if (ext && strcmp(ext, ".uapp") == 0) {
            return false;
        }

        return true;
    };

    std::string folderName;
    folderName.reserve(FF_MAX_LFN);

    bool status = true;
    for (;;) {
        fr = f_readdir(&dir, &fno);
        if (fr != FR_OK) {
            return false;
        }

        if (!fno.fname[0]) {
            break;
        }

//        if ((strcmp(fno.fname, ".") == 0) || (strcmp(fno.fname, "..") == 0)) {
//            continue;
//        }


        if (fno.fattrib & AM_DIR) {
            folderName  = path;
            folderName += fno.fname;

            status &= FS::Directory::RemoveRecursively(folderName.c_str(), filter, false);
        } else {
            // remove all files in Apps dir
            folderName  = path;
            folderName += fno.fname;
            FS::File::Remove(folderName.c_str());
        }
    }

    return status;
}

void Backend::guiHandler(const G2BEvent::ResetSettings &evt)
{
    LOG_DEBUG("ResetSettings\n");

    //// Disable USB access to the EMMC
    UsbDevice::GetInstance().deinit();

    //// Stop all applications
    App::Manager::GetInstance().stopAll();

    //// Reset DH and block until reboot
    Instance::DailyHealthService::getInstance().getService().resetAll();
    Instance::DailyHealthService::getInstance().getService().deinit();

    //// Stop battery logger so the current file is flushed and closed cleanly
    //// before the upcoming reboot. No-op if logging was disabled at boot.
    mBatteryLogger.reset();

    //// Clear GPS reference location
    ComponentFactory::GetInstance().getGps().setReferenceLocation(0, 0, 0);

    mAltitudeStorage.reset();

#if 0   // Not necessary
    //// Unpair BLE
    ComponentFactory::GetInstance().getBle().unpair();
#endif

    //// Remove all data in the apps folders first (system log stays open so any
    //// activity here is still captured).
    clearAppData(APPS_DIR_PATH);

    //// Flush and close the system log file before wiping the disk - otherwise
    //// FatFs cannot delete Logs/System/ while syslog_*.log is still open.
    //// No-op if system logging was disabled at boot.
    if (Component::SystemLogger::isStarted()) {
        Component::SystemLogger::GetInstance().stop();
    }

    //// Wipe the disk. All files and folders must be closed by this point -
    //// FatFs refuses to delete a directory while any file under it is open.
    //// Remove all except 'Apps' or 'apps' dir
    auto filter = [](const TCHAR *path, const FILINFO *fno) -> bool {
        const char* pFolder = APPS_DIR_PATH;
        size_t len = strlen(pFolder);
        if (len && pFolder[len - 1] == '/') --len;

        for (size_t i = 0; i < len; ++i) {
            unsigned char c1 = (unsigned char)tolower((unsigned char)path[i]);
            unsigned char c2 = (unsigned char)tolower((unsigned char)pFolder[i]);

            if (c1 != c2) return true;
            if (c1 == '\0') break;
        }
        return false;
    };
    FS::Directory::RemoveRecursively(USER_ROOT_DIR, filter, false);

    //// Create default settings
    Settings::Manager::GetInstance().setDefault();
    Settings::LocalManager::GetInstance().setDefault();

    //// Reboot
    OS::Delay(500);
    Power::GetInstance().reboot();
}

void Backend::guiHandler(const G2BEvent::Settings &evt)
{
    LOG_DEBUG("Settings\n");
    Settings::Manager &sm = Settings::Manager::GetInstance();
    sm.saveSettings(evt.settings);

    if (pBleNotificationService) {
        pBleNotificationService->enablePhoneNotification(sm.getSettings().phone.notifications);
    }

    applyActivityHrThreshold();   // HR zones may have changed
}

void Backend::guiHandler(const G2BEvent::SettingsLocal &evt)
{
    LOG_DEBUG("SettingsLocal\n");

    Settings::LocalManager &slm = Settings::LocalManager::GetInstance();

    const WatchSettingsLocal current = slm.getSettings();
    const bool faceChanged = current.watchfaceAppId != evt.settings.watchfaceAppId;

    // Against the zone applied rather than the saved one, so a GUI copy that
    // matches what is saved but not yet shown still applies it.
    {
        OS::MutexCS cs(mTimeMutex);
        if (evt.settings.clock.timeZone != mTimeZone) {
            applyTimeZone(evt.settings.clock.timeZone);
        }
    }

    // Sleep state is the backend's; the GUI's copy of it may be a step behind.
    slm.saveSettings(SleepMode::mergeFromGui(current, evt.settings));

    // An edited or newly enabled schedule may put now inside or outside a
    // window, and that counts as the schedule changing its mind.
    if (current.sleep.schedule != evt.settings.sleep.schedule
            || !std::equal(std::begin(current.sleep.days), std::end(current.sleep.days),
                           std::begin(evt.settings.sleep.days))) {
        applySleepSchedule();
    }

    if (current.backlight.gesture != evt.settings.backlight.gesture) {
        updateLiftToWake();
    }

    // Choosing a different face changes who should be drawing, which is the
    // other half of what the rule decides. Only on a change: this handler runs
    // for every local setting there is.
    if (faceChanged) {
        applyWatchFacePolicy();
    }
}

void Backend::guiHandler(const G2BEvent::AlertMuteSet &evt)
{
    LOG_INFO("Alerts %s by hand\n", evt.muted ? "muted" : "unmuted");

    Settings::LocalManager &slm = Settings::LocalManager::GetInstance();
    WatchSettingsLocal settings = slm.getSettings();
    if (settings.alertMutedFlag != evt.muted) {
        settings.alertMutedFlag = evt.muted;
        slm.saveSettings(settings);
    }

    // Answered even when nothing changed, so the GUI's copy ends up matching.
    mSleepGuiStale = !sendEventToGui(B2GEvent::SettingsLocal {settings});
}

void Backend::guiHandler(const G2BEvent::SleepModeSet &evt)
{
    LOG_INFO("Sleep mode %s by hand\n", evt.on ? "on" : "off");

    // Off by hand is the user's word over any app: it ends every hold, so
    // sleep mode goes off now and an app's later release changes nothing.
    if (!evt.on && mSleepHolds.any()) {
        LOG_INFO("Sleep mode off by hand ends %u app hold%s\n",
                 static_cast<unsigned>(mSleepHolds.count()), mSleepHolds.count() == 1 ? "" : "s");
        mSleepHolds.clear();
        mSleepHoldCount.store(0);
    }

    Settings::LocalManager &slm = Settings::LocalManager::GetInstance();
    WatchSettingsLocal settings = slm.getSettings();

    // Only the state: what the schedule last asked for is left alone, so the
    // change holds until the schedule next changes its mind.
    if (SleepMode::setWanted(settings, evt.on, mSleepHolds.any())) {
        slm.saveSettings(settings);
    }

    // Answered even when nothing changed, so the GUI's copy ends up matching.
    mSleepGuiStale = !sendEventToGui(B2GEvent::SettingsLocal {settings});
    updateLiftToWake();
}

void Backend::guiHandler(const G2BEvent::SleepScheduleCheck &evt)
{
    (void)evt;
    // Once a minute: catches a hold whose app's stop report was dropped, and
    // holds that changed while the volume was open.
    releaseStoppedSleepHolds();
    applySleepHolds();
    applySleepSchedule();
    trendTick();

    // A change the GUI's queue refused earlier: show the current state now.
    if (mSleepGuiStale) {
        mSleepGuiStale = !sendEventToGui(
                B2GEvent::SettingsLocal {Settings::LocalManager::GetInstance().getSettings()});
    }
}

void Backend::guiHandler(const G2BEvent::SleepHold &evt)
{
    if (evt.on) {
        // The request waited in the queue: an app that stopped meanwhile
        // found no hold to check on its way out, so it must not take one now.
        if (!isAppRunning(evt.appId)) {
            LOG_INFO("Sleep mode hold ignored: the app stopped before it was taken\n");
            return;
        }
        if (!mSleepHolds.add(evt.appId)) {
            LOG_WARNING("Sleep mode hold refused: %u apps already hold it\n",
                        static_cast<unsigned>(SleepMode::Holds::kMax));
        }
    } else {
        (void)mSleepHolds.remove(evt.appId);
    }
    applySleepHolds();
}

void Backend::guiHandler(const G2BEvent::SleepHoldCheck &evt)
{
    if (!mSleepHolds.contains(evt.appId)) {
        return;
    }
    if (releaseStoppedSleepHolds()) {
        applySleepHolds();
    }
}

void Backend::guiHandler(const G2BEvent::UserAppIdsReq &evt)
{
    B2GEvent::UserAppIds rsp {};
    rsp.type = evt.type;
    rsp.ids = std::make_shared<std::vector<uint64_t>>(
            App::Manager::GetInstance().getAppIds(evt.type));

    sendEventToGui(rsp);
}

void Backend::guiHandler(const G2BEvent::UserAppListReq &evt)
{
    LOG_DEBUG("UserAppListReq\n");
    App::Manager& appmgr = App::Manager::GetInstance();

    B2GEvent::UserAppList rsp {};
    rsp.type = evt.type;
    rsp.list = std::make_shared<std::vector<App::Item>>(appmgr.getAppList(evt.type));

    sortAppsByType(evt.type, *rsp.list);

    sendEventToGui(rsp);
}

void Backend::guiHandler(const G2BEvent::UserAppIconWindow &evt)
{
    App::Manager& appmgr = App::Manager::GetInstance();

    const uint8_t count = (evt.count < G2BEvent::UserAppIconWindow::kMax)
                        ? evt.count
                        : G2BEvent::UserAppIconWindow::kMax;

    B2GEvent::UserAppIcons rsp {};
    rsp.type  = evt.type;
    rsp.count = 0;

    // Built alongside the reply and swapped in at the end, so an id that is
    // still wanted keeps the set already in hand and everything else is
    // released -- the window is what is asked for, never a high-water mark.
    App::IconRef kept[App::kIconWindowMax];
    uint8_t keptCount = 0;

    for (uint8_t i = 0; i < count; ++i) {
        const uint64_t appId = evt.appIds[i];
        if (appId == 0) {
            continue;
        }

        // Already asked for earlier in this same window: one set, named twice.
        App::IconRef found;
        for (uint8_t k = 0; k < keptCount; ++k) {
            if (kept[k]->appId == appId) {
                found = kept[k];
                break;
            }
        }

        if (found) {
            if (rsp.count < B2GEvent::UserAppIcons::kMax) {
                rsp.icons[rsp.count++] = found;
            }
            continue;
        }

        // Already in the window this is replacing: reuse it rather than read
        // the same icons off the file system again.
        for (uint8_t h = 0; h < mIconWindowCount; ++h) {
            if (mIconWindow[h] && mIconWindow[h]->appId == appId) {
                found = mIconWindow[h];
                break;
            }
        }

        if (!found) {
            found = appmgr.getIconSet(appId);
        }

        if (!found) {
            continue;   // no such app, or no free slot; the menu draws the rest
        }

        if (keptCount < App::kIconWindowMax) {
            kept[keptCount++] = found;
        }

        if (rsp.count < B2GEvent::UserAppIcons::kMax) {
            rsp.icons[rsp.count++] = found;
        }
    }

    // Assigned rather than swapped: what leaves the window is released here,
    // and what stays is held by both for the moment in between.
    for (uint8_t i = 0; i < App::kIconWindowMax; ++i) {
        mIconWindow[i] = (i < keptCount) ? kept[i] : App::IconRef();
    }
    mIconWindowCount = keptCount;

    sendEventToGui(rsp);
}

/// Launch budget for a menu launch, inside the GUI's own 5 s launch timer.
static constexpr uint32_t skAppStartTimeoutMs = 3000;

/// How long a failed launch is given to unwind before the retry. Its service
/// exits as soon as it sees the stop, which is tens of milliseconds in the
/// field logs; this only matters for one that is slow to.
static constexpr uint32_t skFailedLaunchUnwindMs = 1000;

void Backend::guiHandler(const G2BEvent::UserAppStart &evt)
{
    LOG_DEBUG("AppStart [pid = 0x%08X]\n", evt.pid);
    App::Manager &mgr = App::Manager::GetInstance();
    App::Application *app = mgr.findByPID(evt.pid);
    if (!app) {
        // A stale icon for a .uapp that has since been deleted. Previously
        // this fell out of the bottom and the launcher sat there looking
        // like nothing had been pressed.
        LOG_WARNING("AppStart: no app for pid 0x%08X\n", evt.pid);
        sendEventToGui(B2GEvent::UserAppStartFailed {
                evt.pid, evt.attempt, App::LaunchFailure::NOT_FOUND });
        return;
    }

    bool started = app->run(skAppStartTimeoutMs);

    // Out of memory comes back within milliseconds - the image is refused as
    // it is placed - so a second attempt still fits inside the GUI's launch
    // timer. Any other failure is not one that unloading the face can fix.
    if (!started && app->getLaunchFailure() == App::LaunchFailure::OUT_OF_MEMORY
            && makeRoomForLaunch(*app)) {
        started = app->run(skAppStartTimeoutMs);
    }

    if (started) {
        // Confirm first. The GUI bounds a launch with a timer, and run()
        // has already spent most of that budget - a settings write before
        // the confirmation is charged to the same budget and can push the
        // launch past it, so the user is told it failed while it is starting.
        sendEventToGui(B2GEvent::UserAppStartReq {evt.pid, evt.attempt});

        // Both lists are offered the hit rather than one chosen by the
        // app's type: each tracks only the names its own menu listed, so
        // the list this app is not in ignores it -- and an app carrying
        // both type bits appears in both menus and belongs in both counts.
        App::SorterFreqUse activities(mSettings.activities);
        App::SorterFreqUse utilities(mSettings.utilities);

        // Sequenced deliberately: both must be offered the hit, so neither
        // call may be short-circuited away by the other's result.
        const bool activityBumped = activities.call(app->getName());
        const bool utilityBumped  = utilities.call(app->getName());

        if (activityBumped || utilityBumped) {
            Settings::AppSorting::GetInstance().saveSettings(mSettings);
        }
    } else {
        // Tell the GUI why, so it can say so. Without this the launcher
        // does nothing at all and the only record is a log line the user
        // never sees - which is the whole of the bug from their side.
        const App::LaunchFailure reason = app->getLaunchFailure();
        LOG_WARNING("AppStart failed [pid = 0x%08X], reason %u\n",
                evt.pid, static_cast<unsigned>(reason));
        sendEventToGui(B2GEvent::UserAppStartFailed {
                evt.pid, evt.attempt, reason});
    }
}

void Backend::guiHandler(const G2BEvent::UserAppGlancesStart &evt)
{
    LOG_DEBUG("UserAppGlancesStart\n");

    // Open before the apps are asked to start, so the first of them to report
    // is pushed, and as a new visit, which nothing from the last one can
    // reach.
    mGlanceList.reset();
    mGlancesOpen.store(true);

    // Only slots released from here on can let a refused glance start.
    mGlanceRetryGate.start(App::ImageHeap::releases());
    mGlanceNearPid = evt.nearPid;

    App::Manager& appmgr = App::Manager::GetInstance();
    appmgr.startGlances(App::Sorter(mSettings.glances), evt.nearPid);
}

void Backend::guiHandler(const G2BEvent::UserAppGlancesStop &evt)
{
    LOG_DEBUG("UserAppGlancesStop\n");

    mGlancesOpen.store(false);
    mGlanceList.reset();

    App::Manager& appmgr = App::Manager::GetInstance();
    appmgr.stopGlances();
}

// The GUI asks on opening, then once a second. Since glance apps' reports are
// pushed, the second-by-second ask is a fallback: it recovers a push lost to a
// full queue, for an app whose value then stops changing. It goes through the
// same signal as the pushes, so it never puts a second list in the GUI's
// queue: with one in flight it only makes sure another follows it.
void Backend::guiHandler(const G2BEvent::UserAppGlancesListReq &evt)
{
    LOG_DEBUG("UserAppListGlancesReq\n");

    // A request that reaches the Backend after the screen closed, or whose
    // start was lost to a full queue: no glance is asked to start, so the list
    // would be empty, and the GUI would keep it for the next visit.
    if (!mGlancesOpen.load()) {
        return;
    }

    // The GUI asks about once a second while the screen is open: the tick on
    // which a release that posted no GlancesRetry is still noticed.
    retryRefusedGlances();

    if (mGlanceList.markDirty(mGlanceList.visit())) {
        sendGlanceList("request");
    }
}

void Backend::guiHandler(const G2BEvent::GlancesRetry &evt)
{
    // Cleared first, as AppsIdle is: an app stopping while this runs posts
    // again rather than waiting for the next list request.
    mGlanceRetryPending.store(false);
    retryRefusedGlances();
}

void Backend::retryRefusedGlances()
{
    if (!mGlancesOpen.load()) {
        return;
    }

    App::Manager &appmgr = App::Manager::GetInstance();
    const uint32_t releases = App::ImageHeap::releases();
    const size_t used = App::ImageHeap::count();
    const size_t slots = App::ImageHeap::slots();
    const uint32_t freeSlots = static_cast<uint32_t>(used < slots ? slots - used : 0);

    // Taken every time, so a release nobody could use is dropped now and
    // never starts anything later.
    const uint32_t n = mGlanceRetryGate.take(releases, freeSlots, appmgr.refusedGlances());
    if (n == 0) {
        return;
    }

    appmgr.retryRefusedGlances(App::Sorter(mSettings.glances), mGlanceNearPid, n);
}

// Posted by onGlanceUpdate() or by the GUI taking the last list.
void Backend::guiHandler(const G2BEvent::AppGlancesChanged &evt)
{
    // A report from a visit that has since ended, the screen closed or open
    // again: whatever it asked of the signal was for that visit.
    if (!mGlancesOpen.load() || evt.visit != mGlanceList.visit()) {
        return;
    }
    sendGlanceList("push");
}

void Backend::sendGlanceList(const char *reason)
{
    App::Manager& appmgr = App::Manager::GetInstance();

    // The visit only changes on this thread, so it is the one this list is for.
    const uint32_t visit = mGlanceList.visit();

    // Before the data is read: anything reported from here on is either in
    // this list or asks for the next one.
    mGlanceList.beginBuild(visit);

    // One pointer per glance asked to start, taken without throwing; the
    // entries themselves are shared, not copied.
    App::GlanceList::Builder list(appmgr.glanceListCapacity(false));
    if (!list.ok()) {
        // Nothing in flight: the GUI keeps the list it has, and the next
        // report or ask tries again.
        mGlanceList.postFailed(visit);
        LOG_WARNING("Glance list (%s) not sent: no memory for it (%lu bytes)\n", reason,
                    static_cast<unsigned long>(App::GlanceList::BlockBytes(appmgr.glanceListCapacity(false))));
        return;
    }
    const uint32_t leftOut = appmgr.getGlancesData(list);
    sortGlances(list);

    B2GEvent::UserAppGlanceList rsp {};
    rsp.list = list.publish();
    rsp.visit = visit;

    if (!sendEventToGui(rsp)) {
        // Nothing in flight after all. What this list held is shown by the
        // next report or the GUI's next ask.
        mGlanceList.postFailed(visit);
        LOG_DEBUG("Glance list (%s) dropped: GUI queue full\n", reason);
    }
    if (leftOut > 0) {
        LOG_WARNING("Glance list (%s): %lu glance(s) left out, no memory for their names\n", reason,
                    static_cast<unsigned long>(leftOut));
    }
}

// Only while the screen is closed, and not through mGlanceList: nothing is in
// flight then, and a visit's lists keep their one-at-a-time rule untouched.
// The GUI keeps the newest list it is given (Model::mLastGlanceList), so this
// is what the next visit draws on its first frame.
void Backend::sendGlancesAtRest(const char *reason)
{
    App::Manager& appmgr = App::Manager::GetInstance();

    App::GlanceList::Builder list(appmgr.glanceListCapacity(true));
    if (!list.ok()) {
        // The first visit then opens on Notifications alone, and the rows
        // arrive with the visit's first list.
        LOG_WARNING("Glance list at rest (%s) not sent: no memory for it (%lu bytes)\n", reason,
                    static_cast<unsigned long>(App::GlanceList::BlockBytes(appmgr.glanceListCapacity(true))));
        return;
    }
    const uint32_t leftOut = appmgr.getGlancesAtRest(list);
    sortGlances(list);

    B2GEvent::UserAppGlanceList rsp {};
    rsp.atRest = true;
    rsp.list = list.publish();

    if (leftOut > 0) {
        LOG_WARNING("Glance list at rest (%s): %lu glance(s) left out, no memory for their names\n", reason,
                    static_cast<unsigned long>(leftOut));
    }
    if (!sendEventToGui(rsp)) {
        // The first visit then opens on Notifications alone, and the rows
        // arrive with the visit's first list.
        LOG_WARNING("Glance list at rest (%s) dropped: GUI queue full\n", reason);
    }
}

void Backend::guiHandler(const G2BEvent::UserAppPause &evt)
{
    LOG_DEBUG("AppPause [pid = 0x%08X]\n", evt.pid);
    App::Manager &mgr = App::Manager::GetInstance();
    App::Application *app = mgr.findByPID(evt.pid);
    if (app) {
        app->suspend();
    } else {
        // Send stop event if manager didn't find the app
        // just clear GUI list
        sendEventToGui(B2GEvent::UserAppStopped {evt.pid});
    }
}

void Backend::guiHandler(const G2BEvent::UserAppResume &evt)
{
    LOG_DEBUG("AppResume [pid = 0x%08X]\n", evt.pid);
    App::Manager &mgr = App::Manager::GetInstance();
    App::Application *app = mgr.findByPID(evt.pid);
    if (app) {
        app->resume();
        sendEventToGui(B2GEvent::UserAppCapabilities{evt.pid, app->getCapabilities()});
    } else {
        // Send stop event if manager didn't find the app
        // just clear GUI list
        sendEventToGui(B2GEvent::UserAppStopped {evt.pid});
    }
}

void Backend::guiHandler(const G2BEvent::UserAppStop &evt)
{
    App::Manager &mgr = App::Manager::GetInstance();

    if (evt.pid == 0) {
        LOG_DEBUG("AppStop. All\n");
        App::Manager::GetInstance().stopAll();
        LOG_DEBUG("Done\n");
    } else {
        LOG_DEBUG("AppStop [pid = 0x%08X]\n", evt.pid);
        App::Application *app = mgr.findByPID(evt.pid);
        if (app) {
            app->stop();
        }
    }
}

/// Load budget for the watch face, matching the one a menu launch gives an app.
static constexpr uint32_t skWatchFaceStartTimeoutMs = 3000;

/// Teardown budget for a face being dropped. The wait is what frees the
/// memory: a stop without one returns before the app has torn down, so the next
/// load would run on top of it. Only a wedged face gets anywhere near this, and
/// App::Application caps its own wait past that.
///
/// NOTE this wait is now ahead of the user rather than behind them. It used to
/// run after the incoming face was already on screen, because the face being
/// dropped was the one falling out of a three-face window and was never the one
/// showing. With one face resident the face being stopped IS the one being
/// stepped away from, so the stop has to complete before the next face can be
/// placed -- that is the whole point, since it is what lets the reload take
/// back the hole. In the healthy case it is tens of milliseconds. A wedged face
/// makes it the full budget here plus App::Application's own force-terminate
/// grace, and all of that is now time the user spends waiting for the next
/// face.
static constexpr uint32_t skWatchFaceStopTimeoutMs = 3000;

App::Application* Backend::watchFace()
{
    const uint64_t appId =
            Settings::LocalManager::GetInstance().getSettings().watchfaceAppId;

    return App::Manager::GetInstance().findWatchFace(appId);
}

void Backend::announceWatchFace(uint32_t guiPid)
{
    if (guiPid == mAnnouncedFacePid) {
        return;
    }

    // Remembered only once it has gone out. Recording it first would make a
    // send that failed indistinguishable from one that landed, and the test
    // above -- which is there to stop repeats -- would then stop the correction
    // as well: every later attempt would match and say nothing. Left unchanged,
    // the next time the rule is applied says it again.
    if (!sendEventToGui(B2GEvent::WatchFaceRunning{guiPid})) {
        LOG_ERROR("Watch face name dropped (GUI queue full)\n");
        return;
    }

    mAnnouncedFacePid = guiPid;
}

void Backend::applyWatchFacePolicy()
{
    App::Application *face = watchFace();

    if (!mHomeShown) {
        // Something else is on screen. The face is left loaded but stood down,
        // so nothing of its is on the surface and it stops being paced.
        //
        // This is also what keeps a face off a volume being handed to the
        // host: mass storage is reached from a screen that is not the home
        // screen, so the face is already down by the time the apps are
        // stopped.
        if (face != nullptr && face->isGuiRun()) {
            face->suspend();
        }

        // Left named. A face that is merely standing down is still the face,
        // and nothing is showing it meanwhile; withdrawing the name would cost
        // the home screen a frame of the built-in face on every way back in.
        // A face that is really gone says so itself, as WatchFaceStopped.
        return;
    }

    // Naming nought is a real answer, and the one every way of failing below
    // comes to: it says there is no face app, which is what leaves the home
    // screen its own clock.
    if (face == nullptr) {
        announceWatchFace(0);
        return;
    }

    // Loading is the one step worth waiting on, and the wait is why this can
    // be trusted: run() answers whether the app is really there, so a face
    // that has been deleted or will not load is found out here instead of
    // being named to a screen that would then have nothing to show. Skipped in
    // the ordinary case -- a face is loaded once and stood down between
    // visits, not started afresh on every one.
    if (!face->isGuiRun() && !face->run(skWatchFaceStartTimeoutMs)) {
        LOG_ERROR("Watch face [%s] failed to start\n", face->getName());
        announceWatchFace(0);
        return;
    }

    // Asked for, not waited on. This runs on every return to the home screen,
    // the most frequent transition there is, and a confirmed message would put
    // the Backend thread behind an app's dispatch loop on that path. It would
    // also prove little: the wait ends when the app instance has posted to the
    // app, not when the app has come forward.
    //
    // Nothing watches for the frame that follows either. An app has to draw
    // once within its first three seconds to prove it is alive, and is left
    // alone after that -- so a face that has already drawn owes the kernel
    // nothing, and what it puts on screen from here is its own business. A
    // screen decides from the surface owner and the frame counter rather than
    // from having been told.
    face->resume();

    announceWatchFace(face->getGuiPID());
}

void Backend::unloadWatchFacesExcept(uint64_t keepA, uint64_t keepB, uint64_t keepC)
{
    for (App::Application *face :
            App::Manager::GetInstance().findAllByType(App::Type::kClockface)) {
        const uint64_t id = face->getAppID();
        if (id == keepA || id == keepB || id == keepC) {
            continue;
        }
        if (!face->isGuiRun()) {
            continue;
        }

        LOG_INFO("Watch face [%s] unloaded\n", face->getName());
        face->stop(skWatchFaceStopTimeoutMs);
    }
}

namespace {

/// The face that would give way to @p app, or nullptr if there is none to
/// unload - the built-in face, or one already unloaded for an earlier app.
App::Application* WatchFaceToUnloadFor(App::Application &app)
{
    // A face cannot make room for a face: the space being asked for is the
    // face's own.
    if (app.isType(App::Type::kClockface)) {
        return nullptr;
    }

    // Allocation-free: this runs because memory has run out, and a vector of
    // candidates is a throwing allocation that would reset the watch instead.
    return App::Manager::GetInstance().findLoadedWatchFace();
}

} // namespace

bool Backend::unloadWatchFaceForRoom(App::Application &app)
{
    App::Application *face = WatchFaceToUnloadFor(app);
    if (face == nullptr) {
        return false;
    }

    LOG_INFO("[%s] did not fit; unloading watch face [%s]\n",
             app.getName(), face->getName());

    // Stopped directly rather than through unloadWatchFacesExcept(), which
    // collects every face into a vector first. Every loaded face, not just the
    // first: choosing a face in settings loads it before the old one goes, so
    // two can be resident for a while. A face that will not stop is found
    // again, and ends the loop rather than spinning on it.
    for (App::Application *last = nullptr; face != nullptr && face != last;
            face = App::Manager::GetInstance().findLoadedWatchFace()) {
        face->stop(skWatchFaceStopTimeoutMs);
        last = face;
    }
    return true;
}

bool Backend::makeRoomForLaunch(App::Application &app)
{
    // Checked before waiting, so a launch with no face to give way fails at
    // once rather than after the wait.
    if (WatchFaceToUnloadFor(app) == nullptr) {
        return false;
    }

    if (!app.waitUntilIdle(skFailedLaunchUnwindMs)) {
        LOG_WARNING("Launch of [%s] did not fit, and its failed attempt has not "
                    "unwound; not retrying\n", app.getName());
        return false;
    }

    return unloadWatchFaceForRoom(app);
}

void Backend::prepareWatchFace(uint64_t appId)
{
    preloadWatchFace(appId);

    // Named before any screen asks, so the home screen already knows whose
    // frames to expect and never has to draw the built-in face while it finds
    // out. Safe before the face is resumed: a screen decides what to draw from
    // the surface owner and the frame count, not from having been told.
    App::Application *face = App::Manager::GetInstance().findWatchFace(appId);
    announceWatchFace((face != nullptr && face->isGuiRun())
            ? face->getGuiPID() : 0);
}

void Backend::preloadWatchFace(uint64_t appId)
{
    App::Application *face = App::Manager::GetInstance().findWatchFace(appId);
    if (face == nullptr || face->isGuiRun()) {
        return;
    }

    if (!face->run(skWatchFaceStartTimeoutMs)) {
        LOG_ERROR("Watch face [%s] failed to load\n", face->getName());
    }
}

void Backend::guiHandler(const G2BEvent::WatchFacePreview &evt)
{
    // One watch face resident at a time.
    //
    // This used to keep a three-face window -- the shown face and both its
    // neighbours -- and unload what fell out of it AFTER placing the new one.
    // That order is what shreds the arena: each step loads above the faces it
    // is about to free, so every free leaves a hole under live data. Measured:
    // five load/unload events in three seconds, and a 201,628-byte
    // face loaded, unloaded and reloaded inside the same window, the reload
    // then failing with 1.3 MB free.
    //
    // The window is given up entirely. Nothing is preloaded, and the outgoing
    // faces go BEFORE the incoming one is placed, so a reload can take back the
    // hole it just left instead of being pushed above it.
    //
    // The cost is that every step through the picker pays a full stop-and-start
    // rather than a resume. Measured over 189 steps on hardware: 31 ms mean to
    // load and show, 80 ms worst case. The picker is not an everyday path, and
    // that is a price worth paying to stop the arena being cut to pieces by it.
    //
    // Passing showAppId three times keeps exactly one face. When showAppId is 0
    // -- the kernel's built-in face -- this stands every app face down, which is
    // what leaves the surface unowned so the screen draws its own.
    unloadWatchFacesExcept(evt.showAppId, evt.showAppId, evt.showAppId);

    App::Application *show = App::Manager::GetInstance().findWatchFace(evt.showAppId);
    uint32_t showPid = 0;

    if (show != nullptr) {
        if (!show->isGuiRun() && !show->run(skWatchFaceStartTimeoutMs)) {
            LOG_ERROR("Watch face [%s] failed to start\n", show->getName());
        } else {
            show->resume();
            showPid = show->getGuiPID();
        }
    }

    // Exactly one face may be on screen, and the surface takes frames from
    // whichever app last claimed it. Done after the resume above, so the new
    // face already holds the surface.
    //
    // This no longer has the face being stepped away from to deal with: the
    // unload at the top of this handler has already stopped and destroyed it,
    // and Application::suspend() returns immediately on !isCreated(). What is
    // left for this loop is the one case that unload skips -- a face that is
    // created but whose GUI is not running -- which it stands down rather than
    // leaving half up.
    for (App::Application *face :
            App::Manager::GetInstance().findAllByType(App::Type::kClockface)) {
        if (face->getAppID() != evt.showAppId) {
            face->suspend();
        }
    }

    announceWatchFace(showPid);

    // No preloading of the neighbours, and nothing left to unload: the window
    // is gone, so a step to either side pays the same stop-and-start this one
    // just did.
    //
}

void Backend::guiHandler(const G2BEvent::WatchFacePreviewEnd &evt)
{
    // First, for the same reason a step unloads before it loads. On a cancel
    // the face being kept is the one the user came in with, which a step has
    // already stood down -- so the one still resident here is the face last
    // previewed. Loading the kept face before that one goes would put it above
    // a block about to be freed, and leave the hole underneath: precisely the
    // allocate-before-free this change exists to remove, on the one path that
    // would still have had it.
    //
    // When the kept face is the one already showing -- the ordinary confirm --
    // this stands nothing down and prepareWatchFace finds it running, so the
    // common path is unaffected.
    unloadWatchFacesExcept(evt.keepAppId, 0, 0);

    // Loaded, not put on screen: this runs while the picker is on its way out,
    // and it is the home screen arriving that decides a face should draw. Doing
    // it here means the screen finds it ready instead of waiting on the file
    // system with nothing to show. On a cancel this is the face the user came
    // in with rather than the one last previewed.
    prepareWatchFace(evt.keepAppId);

    // The picker leaves a face resumed -- it was showing one a moment ago --
    // and the rule is what stands it down again. Without this a face goes on
    // drawing behind every screen the user visits next, and worse: it is
    // resumed with no screen showing it, so the next resume finds it already
    // up and quietly does nothing, while the surface is still handed over and
    // cleared underneath it. The name survives this: standing a face down does
    // not take it back.
    applyWatchFacePolicy();
}

void Backend::guiHandler(const G2BEvent::MsdOpen &evt)
{
    if (ErrorMonitor::GetInstance().isSet(SystemError::CABLE_CONNECTION)) {
        return;
    }

    LOG_INFO("MSD Opening\n");

    if (!evt.enable) {
        return;
    }

    // Held after `usb drive off` (closing the drive re-enumerates the device,
    // and the host configuring it again would otherwise reopen it straight
    // away) and after a software reset with the cable in (see thread()).
    if (mMsdHeld) {
        LOG_INFO("MSD held closed\n");
        return;
    }

    // A host that resets the bus and configures the device again before this
    // has run reports itself a second time; reopening would drop the volume
    // and re-enumerate it once more.
    if (mMsdOpen) {
        LOG_INFO("MSD already open\n");
        return;
    }
    mMsdOpen = true;

    // Before the delay and stopAll(), so the GUI has stopped offering a way
    // off the charging screen by the time the host can reach the volume.
    // Refused if the GUI cannot be told: it would go on offering that way off
    // while the host owns the volume. Replugging tries again.
    if (!sendEventToGui(B2GEvent::MsdState{true})) {
        mMsdOpen = false;
        LOG_ERROR("MSD open state dropped (GUI queue full); not opening MSD\n");
        return;
    }

    LOG_INFO("Reinit UsbDevice\n");

    OS::Delay(500);

    DailyHealth::Service& dhm = Instance::DailyHealthService::getInstance().getService();
    dhm.notifyMsdMode(true);

    App::Manager::GetInstance().stopAll();

    // The host and the watch must not both write the volume: each keeps its
    // own picture of which clusters are free, and the two end up handing out
    // the same ones. The logs are closed first so nothing they hold is lost;
    // after release() any other access fails instead of writing.
    if (!suspendFileLoggers()) {
        // Its writer is stuck in a file call and may write again once that
        // returns: no handover until it has finished. Replugging tries again.
        LOG_ERROR("System log busy; not opening MSD\n");
        guiHandler(G2BEvent::MsdClose{});
        return;
    }

    // Read before the release. It counts only unplugs whose onDisconnect() has
    // returned, and reinit() compares it with every unplug detected (under the
    // lock the unplug takes, before the notify): so one still being reported
    // now, or any later one, leaves mass storage off, and an unplug after the
    // enable finds it on and takes it off before taking the volume back.
    UsbDevice &usb = UsbDevice::GetInstance();
    const uint32_t unplugs = usb.getUnplugCount();
    if (!FS::FileSystem::GetInstance().release(kUserVolume)) {
        LOG_ERROR("Volume busy; not opening MSD\n");
        guiHandler(G2BEvent::MsdClose{});
        return;
    }

    usb.reinit(true, FLASH_DISK_USR, unplugs);

    // Left off: the cable is out, or was pulled since the count was read. If
    // the unplug's close has run already, nothing else would take the volume
    // back or bring the logs and apps back until the next unplug: close now,
    // as it does.
    if (!usb.isMscEnabled()) {
        LOG_WARNING("MSD not opened: cable removed during the open\n");
        guiHandler(G2BEvent::MsdClose{});
        return;
    }

    OS::Delay(100); // TOTO: Fix App manager
}

void Backend::guiHandler(const G2BEvent::MsdClose &evt)
{
    // Read first: a close that finds the drive already closed (the second of
    // an unplug's two closes, or one with no open before it) has nothing new
    // for the glance list below.
    const bool wasOpen = mMsdOpen;

    // An unplug and `usb drive off` have taken mass storage off and the volume
    // back already. This covers an open handled after the unplug that posted
    // this close, and an open that gave up: mass storage first, so the host
    // cannot reach the volume once it is taken back. Done again it would
    // re-enumerate the device, so only if it is on.
    UsbDevice::GetInstance().disableMscThen(
            [] { FS::FileSystem::GetInstance().reclaim(kUserVolume); });
    resumeFileLoggers();

    DailyHealth::Service& dhm = Instance::DailyHealthService::getInstance().getService();
    dhm.notifyMsdMode(false);

    App::Manager &mgr = App::Manager::GetInstance();

    // Same as at boot, on settings that were reloaded before this event was
    // posted: the selection may have been edited over MSD, so the face that
    // comes back is not necessarily the one that was stopped. Loaded only --
    // the screen on the way back is what puts it on the surface.
    prepareWatchFace(Settings::LocalManager::GetInstance()
            .getSettings().watchfaceAppId);

    mgr.autoRun();

    OS::Delay(100); // TOTO: Fix App manager

    // The glance order may have been edited over USB. The GUI's kept list is
    // what the next visit draws first, so it should be in the order the
    // kernel will send. Here, with the volume taken back and the settings
    // reloaded, and ahead of MsdState so the GUI has the list before it
    // leaves the charging screen.
    if (wasOpen && !mGlancesOpen.load()) {
        sendGlancesAtRest("usb closed");
    }

    mMsdOpen = false;
    sendEventToGui(B2GEvent::MsdState{false});

    // The settings were reloaded before this was posted, and the file may have
    // been edited over USB, sleep state included. Here rather than where they
    // were reloaded: that is the USB task, and the connection is this thread's.
    updateLiftToWake();
}

void Backend::guiHandler(const G2BEvent::ScreenFrameRate &evt)
{
    // Nothing is weighed against this any more. What an app draws announces
    // itself frame by frame, so the screen is the only standing claim there is.
    TouchGFX_EnableLowFrameRate(evt.rate == 0);
    LOG_DEBUG("Screen frame rate %u\n", static_cast<unsigned>(evt.rate));
}

void Backend::guiHandler(const G2BEvent::HomeScreenShown &evt)
{
    mHomeShown = evt.shown;
    applyWatchFacePolicy();
}

void Backend::guiHandler(const G2BEvent::WatchFaceStopped &evt)
{
    if (evt.guiPid != mAnnouncedFacePid) {
        // Not the one being drawn. Faces are loaded and unloaded around the
        // one on screen as a matter of course, and none of that is news.
        return;
    }

    // Stopped and already started again before this was read - unloaded to
    // make room, then put back when the room was not needed after all - so
    // the PID is the running face's own. Acting on it would take the face
    // off a screen that is showing it.
    App::Application *face = App::Manager::GetInstance().findByPID(evt.guiPid);
    if (face != nullptr && face->isGuiRun()) {
        return;
    }

    if (!mHomeShown) {
        // Nobody is showing it, and the name says which face the watch wears
        // rather than whether it happens to be loaded this second. Taking it
        // back here would cost a frame of the built-in face on the way back in
        // -- which is exactly what mass storage does: every app is stopped
        // while another screen is up, and the face is loaded again before the
        // home screen returns. A face that is gone for good is found out by
        // the rule the next time it is asked for, which names nothing.
        return;
    }

    // The face the GUI is drawing has stopped -- of its own accord, or because
    // it stopped answering and was terminated -- and there is no other way for
    // a screen to learn that. Said without starting it again: a face that dies
    // on its own would otherwise be restarted for as long as it kept dying.
    announceWatchFace(0);
}

void Backend::guiHandler(const G2BEvent::AppGuiDidNotFit &evt)
{
    App::Application *app = App::Manager::GetInstance().findByPID(evt.srvPid);

    // Checked again here, on the thread that sends the app its requests: the
    // service may have exited, or its GUI come up, since it was refused.
    if (app == nullptr || !app->isSrvRun() || app->isGuiRun()) {
        return;
    }

    if (!unloadWatchFaceForRoom(*app)) {
        return;
    }

    // Brought on screen exactly as the service's own request would have been.
    // Not retried again if it fails: the kernel's request reports nothing.
    if (!app->runGuiForService(skAppStartTimeoutMs)) {
        LOG_WARNING("[%s] GUI still did not fit with the watch face unloaded\n",
                    app->getName());

        // Nothing is going to take the face's place, so put it back: if the
        // home screen is up it would otherwise stay on the built-in face until
        // the next time it is left and returned to. Not while the request is
        // still in the app's queue - a start slower than the timeout - or the
        // face would take the room it is about to need; nor once the GUI is up
        // after all. The home screen puts the face back in either case.
        if (!app->hasPendingRequests() && !app->isGuiRun()) {
            applyWatchFacePolicy();
        }
    }
}

void Backend::guiHandler(const G2BEvent::AppsIdle &evt)
{
    // Cleared before the sweep, not after: an app that goes idle while this
    // runs must be able to post again, or it would wait for the next report
    // from somebody else.
    mAppsIdlePending.store(false);
    App::Manager::GetInstance().releaseIdleApps();
}

void Backend::guiHandler(const G2BEvent::PlayError &evt)
{
    if (evt.enable) {
        ComponentFactory::GetInstance().getBacklight().on(750);

        Interface::IVibro::Note vnotes[1] {};
        vnotes[0].effect = Interface::IVibro::ALERT_750MS_100;   // loop/pause: none
        Vibro::GetInstance().play(vnotes, 1);

        Interface::IBuzzer::Note bnotes[7];

        bnotes[0] = { 100, 3 };
        bnotes[1] = { 100, 1 };
        bnotes[2] = { 100, 3 };
        bnotes[3] = { 100, 1 };
        bnotes[4] = { 100, 3 };
        bnotes[5] = { 100, 1 };
        bnotes[6] = { 100, 3 };
        Buzzer::GetInstance().play(bnotes, 7);
    } else {
        Vibro::GetInstance().stop();
        Buzzer::GetInstance().stop();
    }
}

void Backend::guiHandler(const G2BEvent::AcknowledgeError &evt)
{
    // User dismissed the error screen. Acknowledge (hide) - the condition
    // stays active until its producer clears it.
    ErrorMonitor::GetInstance().acknowledge();
}

void Backend::guiHandler(const G2BEvent::AccessorySetMode &evt)
{
    WatchSettingsAccessories cfg = Settings::Accessories::GetInstance().getSettings();
    uint8_t mode = evt.mode;
    if (mode > static_cast<uint8_t>(WatchSettingsAccessories::Mode::ExternalOnly)) {
        mode = 0;
    }
    cfg.mode = static_cast<WatchSettingsAccessories::Mode>(mode);
    Settings::Accessories::GetInstance().saveSettings(cfg);
    LOG_INFO("accessory mode -> %u\n", static_cast<unsigned>(mode));
    sendAccessoryConfig();
    // Apply to any in-progress acquisition: Off stops it now; a mid-session
    // External&Wrist<->ExternalOnly switch re-applies the fallback policy.
    App::AccessoryManager::getInstance().applyModeChange(mode);
}

void Backend::guiHandler(const G2BEvent::AccessoryScanStart &evt)
{
    if (Ble::AccessoryCentral *c = Ble::AccessoryCentral::instance()) {
        c->startDiscoveryScan(this);
    }
}

void Backend::guiHandler(const G2BEvent::NotificationGlance &evt)
{
    if (evt.on == mGlanceAccel.isConnected()) {
        return;
    }
    mGlanceFacing = false;
    if (evt.on) {
        mGlance.reset();
        if (!mGlanceAccel.connect()) {
            LOG_WARNING("No accelerometer for notification glance\n");
        }
    } else {
        mGlanceAccel.disconnect();
    }
}

void Backend::guiHandler(const G2BEvent::MagFeedStart &evt)
{
    (void) evt;

    if (!mCompass.start()) {
        // Answered once with an invalid bearing, so the screen is not left
        // waiting.
        LOG_WARNING("No compass for the compass screen\n");
        sendEventToGui(B2GEvent::MagAzimuth{0.0f, false, 0.0f});
    }
}

void Backend::guiHandler(const G2BEvent::MagFeedStop &evt)
{
    (void) evt;

    // The screen is gone, so a run it started is asked to end; a run started
    // elsewhere is not.
    (void) Instance::MagCalRunner::cancel(*this);

    mCompass.stop();
}

void Backend::guiHandler(const G2BEvent::MagCalStart &evt)
{
    if (!Instance::MagCalRunner::start(*this, Instance::MagCalRunner::Mode::FIT,
                                       evt.seconds)) {
        // Refused: answered with the same event that ends a real run.
        sendEventToGui(B2GEvent::MagCalDone{false, false});
    }
}

// ============================================================================
// Glance details: steps, active minutes, battery (TrendLog) and sleep HRV
// ============================================================================

static constexpr const char* skTrendPath = "2:/DailyHealth/trend.bin";

namespace {
uint32_t trendSlotOf(const std::tm& t)
{
    return TrendLog::slotOf(t.tm_year + 1900, static_cast<uint32_t>(t.tm_mon + 1),
                            static_cast<uint32_t>(t.tm_mday),
                            static_cast<uint32_t>(t.tm_hour * 60 + t.tm_min));
}
} // namespace

void Backend::trendSave()
{
    if (!mTrendLoaded || mMsdOpen) {
        return;     // the volume belongs to the PC while it is open
    }
    FS::File f(skTrendPath);
    if (!f.open(true, true)) {
        LOG_WARNING("trend: cannot open for write\n");
        return;
    }
    size_t bw = 0;
    f.write(reinterpret_cast<const char*>(mTrend.raw()), TrendLog::rawSize(), bw);
    f.close();
}

void Backend::trendTick()
{
    Driver::Rtc &rtc = Driver::Rtc::GetInstance();
    DailyHealth::Service &dh = Instance::DailyHealthService::getInstance().getService();
    if (!rtc.isTimeSet() || !dh.isInitialized()) {
        return;
    }

    if (!mTrendLoaded) {
        if (mMsdOpen) {
            return;     // read it once the PC lets go of the volume
        }
        static uint8_t buf[TrendLog::rawSize()];
        FS::File f(skTrendPath);
        if (f.open()) {
            size_t br = 0;
            if (f.size() == sizeof(buf) && f.read(reinterpret_cast<char*>(buf), sizeof(buf), br) &&
                    br == sizeof(buf) && mTrend.restore(buf, sizeof(buf))) {
                LOG_INFO("trend: restored\n");
            }
            f.close();
        }
        mTrendLoaded = true;
    }

    const std::time_t now = time(nullptr);
    std::tm tm{};
    localtime_r(&now, &tm);

    bool exercise = false;
    for (App::Application* app : App::Manager::GetInstance().findAllActive()) {
        if (app != nullptr && app->isType(App::Type::kActivity)) {
            exercise = true;
            break;
        }
    }

    const DailyHealth::DailyRecord r = dh.getCurrentRecord();
    const bool opened = mTrend.tick(trendSlotOf(tm), r.steps, r.activityMinutes,
                                    Power::GetInstance().getBatteryLevel(),
                                    Power::GetInstance().isUsbDetected(), exercise);
    if (opened) {
        trendSave();
    }
}

void Backend::guiHandler(const G2BEvent::TrendRequest &evt)
{
    Driver::Rtc &rtc = Driver::Rtc::GetInstance();
    DailyHealth::Service &dh = Instance::DailyHealthService::getInstance().getService();
    const std::time_t now = time(nullptr);
    std::tm tm{};
    localtime_r(&now, &tm);
    const uint32_t nowSlot = trendSlotOf(tm);
    const bool ready = rtc.isTimeSet() && dh.isInitialized();

    if (evt.kind == G2BEvent::TREND_BATTERY) {
        B2GEvent::BattHistory out{};
        constexpr uint8_t kN = B2GEvent::BattHistory::kPoints;
        out.view = evt.view;
        const uint8_t per = evt.view == 0 ? 1 : 2;      // slots per point
        out.stepMinutes = static_cast<uint16_t>(per * 10);
        const uint32_t first = nowSlot - (kN * per - 1);
        out.firstMinute = static_cast<uint16_t>(((first * 10u) % 1440u));
        out.now = static_cast<uint8_t>(Power::GetInstance().getBatteryLevel() + 0.5f);
        for (uint8_t i = 0; i < kN; i++) {
            out.pct[i] = B2GEvent::BattHistory::kNone;
            out.flags[i] = 0;
            if (!ready) {
                continue;
            }
            for (uint8_t k = 0; k < per; k++) {
                const TrendLog::Slot* s = mTrend.find(first + i * per + k);
                if (s == nullptr) {
                    continue;
                }
                if (s->pctX2 != TrendLog::kNoPct) {
                    out.pct[i] = static_cast<uint8_t>(s->pctX2 / 2);
                }
                if (s->flags & TrendLog::kUsb) {
                    out.flags[i] |= B2GEvent::BattHistory::kUsb;
                }
                if (s->flags & TrendLog::kExercise) {
                    out.flags[i] |= B2GEvent::BattHistory::kExercise;
                }
            }
        }
        // Drop per hour over the last 6 h, from the latest stretch without
        // a cable that ends now.
        if (ready) {
            const TrendLog::Slot* last = mTrend.find(nowSlot);
            const TrendLog::Slot* early = nullptr;
            uint32_t earlyId = 0;
            if (last != nullptr && last->pctX2 != TrendLog::kNoPct && !(last->flags & TrendLog::kUsb)) {
                for (uint32_t k = 1; k <= 36; k++) {
                    const TrendLog::Slot* s = mTrend.find(nowSlot - k);
                    if (s == nullptr || s->pctX2 == TrendLog::kNoPct) {
                        continue;
                    }
                    if (s->flags & TrendLog::kUsb) {
                        break;
                    }
                    early = s;
                    earlyId = nowSlot - k;
                }
            }
            if (early != nullptr && nowSlot - earlyId >= 12) {   // 2 h at least
                const int32_t dropX2 = static_cast<int32_t>(early->pctX2) - last->pctX2;
                const int32_t mins = static_cast<int32_t>(nowSlot - earlyId) * 10;
                out.ratePerHourX10 = static_cast<int16_t>(dropX2 * 10 * 60 / 2 / mins);
            }
        }
        sendEventToGui(out);
        return;
    }

    B2GEvent::TrendBars out{};
    constexpr uint8_t kN = B2GEvent::TrendBars::kBars;
    out.kind = evt.kind;
    out.view = evt.view;
    const bool steps = (evt.kind == G2BEvent::TREND_STEPS);
    if (!ready) {
        sendEventToGui(out);
        return;
    }
    const DailyHealth::DailyRecord r = dh.getCurrentRecord();
    uint32_t sum = 0;
    if (evt.view == 0) {
        // Last 4 h, 10 min a bar.
        const uint32_t first = nowSlot - (kN - 1);
        out.firstMinute = static_cast<uint16_t>((first * 10u) % 1440u);
        out.nowBar = kN - 1;
        for (uint8_t i = 0; i < kN; i++) {
            const TrendLog::Slot* s = mTrend.find(first + i);
            if (s != nullptr) {
                out.v[i] = steps ? s->steps : s->active;
                sum += out.v[i];
                out.recorded = true;
            }
        }
        out.total = sum;
    } else {
        // Today, an hour a bar.
        const uint32_t midnight = TrendLog::slotOf(tm.tm_year + 1900,
                static_cast<uint32_t>(tm.tm_mon + 1), static_cast<uint32_t>(tm.tm_mday), 0);
        out.firstMinute = 0;
        out.nowBar = static_cast<uint8_t>(tm.tm_hour);
        for (uint8_t h = 0; h <= tm.tm_hour && h < kN; h++) {
            uint32_t v = 0;
            for (uint8_t k = 0; k < 6; k++) {
                const TrendLog::Slot* s = mTrend.find(midnight + h * 6u + k);
                if (s != nullptr) {
                    v += steps ? s->steps : s->active;
                    out.recorded = true;
                }
            }
            out.v[h] = static_cast<uint16_t>(v > 0xFFFFu ? 0xFFFFu : v);
        }
        out.total = steps ? r.steps : r.activityMinutes;
    }
    sendEventToGui(out);
}

void Backend::guiHandler(const G2BEvent::SleepReportRequest &evt)
{
    (void)evt;
    B2GEvent::SleepReport out{};
    out.score = B2GEvent::SleepReport::kNoScore;
    out.hrLowBin = B2GEvent::SleepReport::kNoBin;
    DailyHealth::Service &dh = Instance::DailyHealthService::getInstance().getService();
    if (dh.isInitialized()) {
        static DailyHealth::Service::SleepReportData d;
        dh.getSleepReport(d);
        static_assert(sizeof(out.band) == sizeof(d.band) && sizeof(out.hr) == sizeof(d.hr) &&
                      sizeof(out.nightsMs) == sizeof(d.nightsMs) &&
                      sizeof(out.nightsSleep5) == sizeof(d.nightsSleep5), "sleep report sizes");
        out.valid        = d.valid;
        out.hasDetail    = d.hasDetail;
        out.hrvLow       = d.hrvLow;
        out.score        = d.score;
        out.baseNights   = d.baseNights;
        out.wakeups      = d.wakeups;
        out.weekday      = d.weekday;
        out.hrLowBin     = d.hrLowBin;
        out.dateKey      = d.dateKey;
        out.onsetMinute  = d.onsetMinute;
        out.wakeMinute   = d.wakeMinute;
        out.asleepMin    = d.asleepMin;
        out.awakeMin     = d.awakeMin;
        out.rmssdX10     = d.rmssdX10;
        out.baseRmssdX10 = d.baseRmssdX10;
        out.hrvDeltaPct  = d.hrvDeltaPct;
        out.nightHrX10   = d.nightHrX10;
        out.baseHrX10    = d.baseHrX10;
        std::memcpy(out.band, d.band, sizeof(out.band));
        std::memcpy(out.hr, d.hr, sizeof(out.hr));
        std::memcpy(out.nightsMs, d.nightsMs, sizeof(out.nightsMs));
        std::memcpy(out.nightsSleep5, d.nightsSleep5, sizeof(out.nightsSleep5));
        out.baseAsleepMin = d.baseAsleepMin;
    }
    sendEventToGui(out);
}

void Backend::guiHandler(const G2BEvent::SleepHrvRequest &evt)
{
    B2GEvent::SleepHrv out{};
    out.withHistory = evt.withHistory;
    out.firstMinute = 22 * 60;
    DailyHealth::Service &dh = Instance::DailyHealthService::getInstance().getService();
    Driver::Rtc &rtc = Driver::Rtc::GetInstance();
    if (!dh.isInitialized() || !rtc.isTimeSet()) {
        sendEventToGui(out);
        return;
    }
    const std::time_t now = time(nullptr);
    std::tm tm{};
    localtime_r(&now, &tm);
    const DailyHealth::DailyDate today = DailyHealth::DailyDate::fromTm(tm);
    std::tm ytm = tm;
    ytm.tm_mday -= 1;
    ytm.tm_hour = 12;
    mktime(&ytm);
    const DailyHealth::DailyDate yday = DailyHealth::DailyDate::fromTm(ytm);

    // Night = 22:00 yesterday .. 10:00 today, as minutes from 22:00.
    uint16_t sum[B2GEvent::SleepHrv::kSlots]{};
    uint8_t  cnt[B2GEvent::SleepHrv::kSlots]{};
    static Hrv::HrvWindow w[DailyHealth::DailyMetrics::kMaxHrvWindows];
    int16_t lastRel = -1;
    for (int pass = 0; pass < 2; pass++) {
        DailyHealth::DailyDate d{};
        const uint8_t n = dh.getHrvWindows(pass == 0, w, DailyHealth::DailyMetrics::kMaxHrvWindows, d);
        const DailyHealth::DailyDate& want = pass == 0 ? yday : today;
        if (!d.sameDay(want)) {
            continue;
        }
        for (uint8_t i = 0; i < n; i++) {
            int32_t rel = pass == 0 ? static_cast<int32_t>(w[i].minuteOfDay) - 22 * 60
                                    : static_cast<int32_t>(w[i].minuteOfDay) + 120;
            if (rel < 0 || rel >= B2GEvent::SleepHrv::kSlots * 20) {
                continue;
            }
            out.windows++;
            if (w[i].rmssdX10 == 0) {
                continue;
            }
            out.valid++;
            const uint8_t k = static_cast<uint8_t>(rel / 20);
            const uint16_t ms = static_cast<uint16_t>((w[i].rmssdX10 + 5) / 10);
            sum[k] = static_cast<uint16_t>(sum[k] + ms);
            cnt[k]++;
            if (rel > lastRel) {
                lastRel = static_cast<int16_t>(rel);
            }
        }
    }
    for (uint8_t k = 0; k < B2GEvent::SleepHrv::kSlots; k++) {
        const uint16_t m = cnt[k] ? static_cast<uint16_t>(sum[k] / cnt[k]) : 0;
        out.slot[k] = static_cast<uint8_t>(m > 255 ? 255 : m);
    }
    out.lastMinute = lastRel < 0 ? 0 : static_cast<uint16_t>((22 * 60 + lastRel) % 1440);
    // The night value comes from the on-watch sleep report when it has
    // this morning's night: the median of the first 4 h after the detected
    // onset, the same figure the report shows. Otherwise DailyHealth's own
    // night value (median of the windows ending 00:00-12:00). Both are read
    // from RAM: no file reads on this thread.
    const DailyHealth::Service::SleepSummary sl = dh.getLastSleep();
    const uint32_t todayKey = static_cast<uint32_t>(tm.tm_year + 1900) * 10000u +
                              static_cast<uint32_t>(tm.tm_mon + 1) * 100u +
                              static_cast<uint32_t>(tm.tm_mday);
    if (sl.valid && sl.dateKey == todayKey) {
        out.asleepMin = sl.asleepMin;
    }
    if (sl.valid && sl.dateKey == todayKey && sl.rmssdX10 != 0) {
        out.nightMsX10 = sl.rmssdX10;
    } else {
        out.nightMsX10 = dh.getCurrentRecord().nightHrvRmssdX10;
    }
    if (sl.valid && sl.avgNights > 0) {
        out.weekMsX10 = sl.avgRmssdX10;
        out.weekNights = sl.avgNights;
    }
    sendEventToGui(out);
}

void Backend::guiHandler(const G2BEvent::HrHistoryRequest &evt)
{
    // Only reads what DailyHealth already keeps: the per-minute heart rate of
    // today (RAM) and of yesterday (its file, through the service's one-day
    // cache). Nothing new is measured or stored.
    B2GEvent::HrHistory out{};
    constexpr uint16_t kBuckets = B2GEvent::HrHistory::kBuckets;
    uint16_t minutes = evt.minutes;
    if (minutes < kBuckets || minutes > 720) {
        minutes = 240;
    }
    minutes = static_cast<uint16_t>((minutes / kBuckets) * kBuckets);
    out.minutes = minutes;

    DailyHealth::Service &dh = Instance::DailyHealthService::getInstance().getService();
    Driver::Rtc &rtc = Driver::Rtc::GetInstance();
    if (!dh.isInitialized() || !rtc.isTimeSet()) {
        sendEventToGui(out);
        return;
    }

    out.rest = static_cast<uint8_t>(dh.getCurrentRecord().restingHeartRate);

    const uint16_t perBucket = static_cast<uint16_t>(minutes / kBuckets);
    const std::time_t now = time(nullptr);
    uint8_t row[60]{};
    int rowYear = -1, rowYday = -1, rowHour = -1;
    uint16_t sum[kBuckets]{};   // at most 12 minutes x 255 per slice
    uint8_t  cnt[kBuckets]{};
    uint32_t total = 0;
    uint32_t n = 0;
    uint8_t  lo = 0;
    uint8_t  hi = 0;

    for (uint16_t k = 0; k < minutes; k++) {
        const std::time_t t = now - static_cast<std::time_t>(minutes - 1 - k) * 60;
        std::tm tm{};
        localtime_r(&t, &tm);
        if (k == minutes - 1) {
            out.endMinute = static_cast<uint16_t>(tm.tm_hour * 60 + tm.tm_min);
        }
        if (tm.tm_year != rowYear || tm.tm_yday != rowYday || tm.tm_hour != rowHour) {
            rowYear = tm.tm_year;
            rowYday = tm.tm_yday;
            rowHour = tm.tm_hour;
            dh.getStoredHrSeries(tm, row);
        }
        const uint8_t v = row[tm.tm_min];
        if (v == 0) {
            continue;
        }
        const uint16_t b = static_cast<uint16_t>(k / perBucket);
        sum[b] = static_cast<uint16_t>(sum[b] + v);
        cnt[b]++;
        total += v;
        n++;
        if (lo == 0 || v < lo) {
            lo = v;
        }
        if (v > hi) {
            hi = v;
        }
    }

    for (uint16_t b = 0; b < kBuckets; b++) {
        out.v[b] = cnt[b] ? static_cast<uint8_t>((sum[b] + cnt[b] / 2) / cnt[b]) : 0;
    }
    out.lo  = lo;
    out.hi  = hi;
    out.avg = n ? static_cast<uint8_t>((total + n / 2) / n) : 0;

    sendEventToGui(out);
}

void Backend::guiHandler(const G2BEvent::MagCalCancel &evt)
{
    (void) evt;

    if (!Instance::MagCalRunner::cancel(*this)) {
        // No run of this screen's to cancel: none, or one already ending on
        // its own, whose result follows this answer. Answered anyway, so a
        // screen whose answer was lost still gets one.
        sendEventToGui(B2GEvent::MagCalDone{false, false});
    }
}

void Backend::onCompassHeading(const Compass::Heading &heading)
{
    sendEventToGui(B2GEvent::MagAzimuth{heading.degrees, heading.valid,
                                        heading.faceTiltDeg});
}

void Backend::onMagCalProgress(const Instance::MagCalRunner::Progress &progress)
{
    sendEventToGui(B2GEvent::MagCalProgress{progress.percent});
}

void Backend::onMagCalDone(const Instance::MagCalRunner::Result &result)
{
    const bool stored =
            result.fitAccepted() && Instance::MagCal::store(result.record);

    sendEventToGui(B2GEvent::MagCalDone{result.completed, stored});
}

void Backend::guiHandler(const G2BEvent::AccessoryScanStop &evt)
{
    if (Ble::AccessoryCentral *c = Ble::AccessoryCentral::instance()) {
        c->stopDiscoveryScan();
    }
}

void Backend::guiHandler(const G2BEvent::AccessoryForget &evt)
{
    WatchSettingsAccessories cfg = Settings::Accessories::GetInstance().getSettings();
    if (evt.index < cfg.accessories.size()) {
        cfg.accessories.erase(cfg.accessories.begin() + evt.index);
        Settings::Accessories::GetInstance().saveSettings(cfg);
        LOG_INFO("forgot accessory %u\n", evt.index);
    }
    sendAccessoryConfig();
}

void Backend::guiHandler(const G2BEvent::AccessoryRemember &evt)
{
    WatchSettingsAccessories cfg = Settings::Accessories::GetInstance().getSettings();
    if (cfg.accessories.size() >= WatchSettingsAccessories::kMaxAccessories) {
        LOG_WARNING("remembered-accessory list full\n");
        return;
    }

    char addrStr[18];
    snprintf(addrStr, sizeof(addrStr), "%02X:%02X:%02X:%02X:%02X:%02X",
            evt.addr[5], evt.addr[4], evt.addr[3], evt.addr[2], evt.addr[1],
            evt.addr[0]);

    for (const RememberedAccessory &x : cfg.accessories) {
        if (x.addr == addrStr) {
            return;  // already remembered
        }
    }

    RememberedAccessory a {};
    a.kind = "hrm";  // v1 ships HRM only
    a.addrType = evt.addrType;
    a.addr = addrStr;
    a.name = evt.name;
    a.encrypted = false;
    // Log before the move: reading a.name afterwards yields a moved-from
    // string, which prints empty and makes a correctly-stored name look lost.
    LOG_INFO("remembered accessory %s (%s)\n", a.name.c_str(), addrStr);
    cfg.accessories.push_back(std::move(a));
    Settings::Accessories::GetInstance().saveSettings(cfg);
    sendAccessoryConfig();
}

void Backend::onScanResult(const Ble::AccessoryCentral::ScanResult &result)
{
    B2GEvent::AccessoryScanResult out {};
    // Copy one byte less than the buffer so the zero-initialised final byte
    // always remains as the NUL terminator, even if an advertised name fills
    // the source buffer without one (guards downstream string ops).
    memcpy(out.name, result.name, sizeof(out.name) - 1);
    memcpy(out.addr, result.addr, sizeof(out.addr));
    out.addrType = result.addrType;
    out.rssi = result.rssi;
    out.kind = SDK::Accessory::Kind::HRM;
    sendEventToGui(out);
}

void Backend::onAccessoryStatus(Ble::AccessoryCentral::LinkStatus status,
        const char *name)
{
    using LinkStatus = Ble::AccessoryCentral::LinkStatus;

    SDK::Accessory::State state;
    switch (status) {
        case LinkStatus::Searching:  state = SDK::Accessory::State::SEARCHING;   break;
        case LinkStatus::Connecting: state = SDK::Accessory::State::CONNECTING;  break;
        case LinkStatus::Connected:  state = SDK::Accessory::State::CONNECTED;   break;
        case LinkStatus::Lost:       state = SDK::Accessory::State::LOST;        break;
        case LinkStatus::Failed:     state = SDK::Accessory::State::UNAVAILABLE; break;
        case LinkStatus::Idle:
        default:                     state = SDK::Accessory::State::IDLE;        break;
    }

    B2GEvent::AccessoryStatus out {};
    out.kind = SDK::Accessory::Kind::HRM;
    out.state = static_cast<uint8_t>(state);
    if (name != nullptr) {
        strncpy(out.name, name, sizeof(out.name) - 1);
    }
    sendEventToGui(out);

    // Also forward to the owner app's service so an activity app can
    // show a live status indicator (pre-activity / in-workout). This runs on the
    // BLE event/timer thread, so defer the forward onto the Backend thread (via
    // the event queue): forwardStatusToOwner walks App::Manager's app list, which
    // is only safe to touch from the app-owning thread.
    G2BEvent::AccessoryStatusForward fwd {};
    fwd.state = out.state;
    strncpy(fwd.name, out.name, sizeof(fwd.name) - 1);
    if (!sendEventToBackend(fwd)) {
        // Queue full - the app misses this status edge; the FSM re-emits on the
        // next transition and the indicator self-corrects, but note the drop.
        LOG_WARNING("accessory status forward dropped (backend queue full)\n");
    }
}

void Backend::guiHandler(const G2BEvent::AccessoryStatusForward &evt)
{
    // Backend-thread context (see onAccessoryStatus): safe to walk the app list.
    App::AccessoryManager::getInstance().forwardStatusToOwner(evt.state, evt.name);
}

void Backend::sendAccessoryConfig()
{
    WatchSettingsAccessories cfg = Settings::Accessories::GetInstance().getSettings();

    B2GEvent::AccessoryConfig out {};
    out.mode = static_cast<uint8_t>(cfg.mode);
    out.count = 0;
    for (const RememberedAccessory &a : cfg.accessories) {
        if (out.count >= B2GEvent::AccessoryConfig::kMaxNames) {
            break;
        }
        strncpy(out.names[out.count], a.name.c_str(),
                sizeof(out.names[out.count]) - 1);
        ++out.count;
    }
    sendEventToGui(out);
}

// Sorts the pointers, 4 bytes each, not the entries.
void Backend::sortGlances(App::GlanceList::Builder& list) const
{
    App::Sorter sorter(mSettings.glances);
    sorter.sort(list.begin(), list.end(), [](const App::GlanceEntryRef& g) -> std::string_view {
        return std::string_view{g->name()};
    });
}

void Backend::sortAppsByType(App::Type type, std::vector<App::Item>& apps)
{
#if 0
    LOG_INFO("before\n");
    for (const auto& app : apps) {
        LOG_INFO("app name : %s\n", app.name);
    }
#endif

    if (type == App::Type::kActivity) {
        #if 0
            LOG_INFO("ORDER\n");
            for (const auto& order : mSettings.activities) {
                LOG_INFO("%10s : %u\n", order.name.c_str(), order.count);
            }
        #endif
        App::SorterFreqUse sorter(mSettings.activities);
        sorter.sort(apps);
    } else if (type == App::Type::kUtility) {
        // Most-used first, as the activity list does. The top menu's three
        // fixed entries are not apps and are not in this list, so they keep
        // their places whatever this does to the apps that follow them.
        App::SorterFreqUse sorter(mSettings.utilities);
        sorter.sort(apps);
    }

#if 0
    LOG_INFO("after\n");
    for (const auto& app : apps) {
        LOG_INFO("app name : %s\n", app.name);
    }
#endif
}

// Power
void Backend::onCharging(bool state)
{
    sendEventToGui(B2GEvent::BatteryCharge{state});
}

void Backend::onChargingInhibited(bool state)
{
    sendEventToGui(B2GEvent::ChargingBlocked{state});
}

void Backend::onUsbDetected(bool state)
{
    // The cable is out, so a new plug-in opens the drive again. Here as well
    // as in onDisconnect(): UsbDevice skips that one when BCD found no port
    // at plug-in, and this follows VBUS alone.
    if (!state) {
        mMsdHeld = false;
    }

    if (state && ErrorMonitor::GetInstance().isSet(SystemError::CABLE_CONNECTION)) {
        return;
    }

    if (!ErrorMonitor::GetInstance().isSet(SystemError::CABLE_CONNECTION)) {
        ComponentFactory::GetInstance().getBacklight().on(backlightTimeoutMs());
    }

    sendEventToGui(B2GEvent::UsbConnect{state});
}

void Backend::onUsbDam(bool active)
{
    // A debug accessory (DAM) session is hidden from the system, so taking
    // it out sends no onUsbDetected(false). The boot hold, set from the raw
    // cable state, would then outlive it and keep the next computer from
    // getting the drive. DAM going away clears it instead; Power reports
    // that also for a DAM session a fault kept from asserting.
    if (!active) {
        mMsdHeld = false;
    }
}

// UsbPortMonitor
void Backend::onHostConfigured()
{
    // Not on onConnectedPC(): that is the BCD result alone, and BCD reads some
    // wall chargers as a PC. Opening MSD stops every app, so it must wait for
    // a host that has actually enumerated the device.
    LOG_INFO("USB host configured the device\n");
    sendEventToBackend(G2BEvent::MsdOpen{true});
}

void Backend::onDisconnect()
{
    // A new plug-in opens the drive again.
    mMsdHeld = false;

    // The cable is out, so the host can no longer reach the volume. Mass
    // storage comes off here, not in the MsdClose handler, so a replug before
    // that runs cannot hand the host the volume taken back below. USB is
    // stopped, so this is a light reinit. Both under the USB lock: this runs
    // on the thread that reported the unplug, and a replug reported on another
    // (a USB protection fault clearing) must not let an open enable mass
    // storage between the two.
    UsbDevice::GetInstance().disableMscThen(
            [] { FS::FileSystem::GetInstance().reclaim(kUserVolume); });
    reloadSettingsAfterMsd();

    // Last, because the handler brings the apps back and runs on another
    // thread: posting it before the reload above would race it, and the face
    // would be picked by whatever the settings held before the volume was
    // edited.
    sendEventToBackend(G2BEvent::MsdClose{});
}

bool Backend::openMsdByHand()
{
    mMsdHeld = false;
    return sendEventToBackend(G2BEvent::MsdOpen{true});
}

bool Backend::closeMsdByHand()
{
    // Before the close: closing re-enumerates the device, and the host
    // configuring it again must find the drive held.
    mMsdHeld = true;
    return sendEventToBackend(G2BEvent::MsdCloseByHand{});
}

bool Backend::setReopenAfterReset(bool on)
{
    // One request at a time, so the result read back is this request's.
    ReopenResult last = mReopenResult;
    if (last == ReopenResult::Pending ||
            !mReopenResult.compare_exchange_strong(last, ReopenResult::Pending)) {
        return false;
    }
    if (!sendEventToBackend(G2BEvent::UsbReopenSet{on})) {
        mReopenResult = ReopenResult::SaveFailed;
        return false;
    }
    return true;
}

void Backend::guiHandler(const G2BEvent::MsdCloseByHand &evt)
{
    if (!mMsdOpen) {
        return;
    }

    LOG_INFO("MSD closing by hand\n");

    // Take the drive from the host first, as pulling the cable does, so the
    // reload and the apps below cannot write the volume while the host still
    // has it. The host configuring the device again finds mMsdHeld set.
    UsbDevice::GetInstance().disableMscThen(
            [] { FS::FileSystem::GetInstance().reclaim(kUserVolume); });

    reloadSettingsAfterMsd();

    // Same thread, so in order after the reload.
    guiHandler(G2BEvent::MsdClose{});
}

void Backend::guiHandler(const G2BEvent::UsbReopenSet &evt)
{
    // The settings file is on the volume the host owns while the drive is
    // open. Checked here, on the thread that opens the drive, so an open
    // cannot start while this writes.
    if (mMsdOpen) {
        LOG_WARNING("usbCfg.reopenAfterReset not saved: the drive is open\n");
        mReopenResult = ReopenResult::DriveOpen;
        return;
    }

    // One locked read-modify-write that updates the cached copy only once the
    // file is written: on a failed write or a lock timeout, `usb` and the next
    // reset both still see the old value, and the other debug settings are
    // left as they are.
    const bool on = evt.on;
    if (Settings::DebugManager::GetInstance().updateSettings(
            [on](WatchSettingsDebug &settings) {
                settings.usbCfg.reopenAfterReset = on;
            })) {
        mReopenResult = ReopenResult::Saved;
    } else {
        LOG_ERROR("usbCfg.reopenAfterReset not saved\n");
        mReopenResult = ReopenResult::SaveFailed;
    }
}

bool Backend::suspendFileLoggers()
{
    // Called again for a log already suspended: it waits for a writer that an
    // earlier suspend left busy.
    bool quiet = true;
    if (Component::SystemLogger::isStarted()) {
        quiet = Component::SystemLogger::GetInstance().suspend();
        mSystemLogSuspended = true;
    }
    if (!mBatteryLogSuspended && mBatteryLogger) {
        // A failed suspend leaves the file open: its writes fail while the
        // host has the volume, and resume() starts a new file regardless.
        // Unlike the system log, nothing is lost by its later writes failing
        // (samples during the session are dropped anyway), so it does not
        // hold the drive back.
        if (!mBatteryLogger->suspend()) {
            LOG_WARNING("Battery log not closed for the drive\n");
        }
        mBatteryLogSuspended = true;
    }
    return quiet;
}

void Backend::resumeFileLoggers()
{
    if (mSystemLogSuspended) {
        // Kept set on failure, so the next close (any unplug) tries again.
        mSystemLogSuspended = Component::SystemLogger::isStarted()
                && !Component::SystemLogger::GetInstance().resume();
    }
    if (mBatteryLogSuspended) {
        // Never fails here: the worker keeps a reopen owed until it works.
        mBatteryLogSuspended = false;
        if (mBatteryLogger) {
            mBatteryLogger->resume();
        }
    }
}

void Backend::reloadSettingsAfterMsd()
{
    // Update settings
    Settings::Manager &sm = Settings::Manager::GetInstance();
    Settings::LocalManager &slm = Settings::LocalManager::GetInstance();
    Settings::DebugManager &sdm = Settings::DebugManager::GetInstance();
    Settings::AppSorting &sam = Settings::AppSorting::GetInstance();

    sm.load();
    slm.load();
    sdm.load();
    sam.load();

    // USB MSD writes bypass the managers' atomic write(), so refresh each
    // ".bak" from the just-reloaded primary to keep a crash-safe fallback.
    sm.refreshBackup();
    slm.refreshBackup();
    sdm.refreshBackup();
    sam.refreshBackup();

    applyActivityHrThreshold();   // HR zones may have changed via MSD
    applyTimeZone(slm.getSettings().clock.timeZone);  // May have changed via MSD

    WatchSettings settings = sm.getSettings();
    sendEventToGui(B2GEvent::Settings{settings});

    WatchSettingsLocal settingsLocal = slm.getSettings();
    sendEventToGui(B2GEvent::SettingsLocal{settingsLocal});
}

void Backend::onSystemErrorDisplay(SystemError code)
{
    // code == UNKNOWN tells the GUI to leave the error screen.
    sendEventToGui(B2GEvent::Error{code});
}

void Backend::onSystemErrorCondition(SystemError code)
{
    // The phone is told about the condition, not about the screen: dismissing
    // a message on the watch hides it locally but fixes nothing, so it must
    // not read as a recovery. NONE here means everything really recovered.
    static_assert(static_cast<uint32_t>(SystemError::COUNT) <= 0xFFu,
            "SystemError no longer fits the single-byte BLE payload");

    if (pBleCustomCommandService) {
        pBleCustomCommandService->sendEventSystemError(static_cast<uint8_t>(code));
    }
}

void Backend::onBatteryLevelChanged(float level)
{
    sendEventToGui(B2GEvent::BatteryLevel{level});
    if (pBleBatteryService) {
        pBleBatteryService->onBatteryLevelChanged(level);
    }
}

void Backend::onBatteryLow()
{
    // Power decides the shutdown moment. The GUI only reacts to this event -
    // it must not derive shutdown from the displayed integer SOC, which rounds
    // any value below 1% to 0.
    sendEventToGui(B2GEvent::LowBatteryShutdown{});
}

// Buttons
void Backend::onPress(Interface::IButtons::Id id)
{
    ComponentFactory::GetInstance().getBacklight().on(backlightTimeoutMs());

    // Arm the media-control hold only on a clean L2 press (no other button already
    // held); any other button press cancels it, so it fires solely for L2 alone.
    if (id == Interface::IButtons::Id::SW3) {
        Interface::IButtons &buttons = HWButtons::GetInstance();
        bool otherHeld = buttons.get(Interface::IButtons::Id::SW1) ||
                buttons.get(Interface::IButtons::Id::SW2) ||
                buttons.get(Interface::IButtons::Id::SW4);
        if (!otherHeld) {
            mMusicHoldTimer.start(skMusicHoldMs);
        }
    } else {
        mMusicHoldTimer.stop();
    }

    WatchSettingsLocal settings = Settings::LocalManager::GetInstance().getSettings();

    if (!settings.alertMutedFlag) {
        if (settings.sound.buttons) {
            Buzzer::GetInstance().play();
        }
    }

    if (settings.vibro.buttons) {
        Vibro::GetInstance().play(Interface::IVibro::SHARP_CLICK_100);
    }
}

void Backend::onRelease(Interface::IButtons::Id id)
{
    // Cancel the media-control hold if L2 is released before it elapses.
    if (id == Interface::IButtons::Id::SW3) {
        mMusicHoldTimer.stop();
    }
}

void Backend::onCode(Interface::IButtons::Code code)
{
    // What a key sets off is not knowable from here -- it may change the
    // screen, which is carried out a tick later, or start something that
    // moves. A run of frames covers that, and covers the code reaching the
    // queue the GUI samples a moment after this: the two are told separately
    // and in no fixed order.
    TouchGFX_ForceFrame();
}

void Backend::musicHoldTimCallback(void *arg)
{
    (void) arg;

    // The hold is armed only for a clean L2-alone press and cancelled by any other
    // button, so reaching here already means L2 was held alone; just confirm L2 is
    // still down to cover a release-versus-expiry race. The GUI honors the active
    // app's enMusicControl capability and pauses the app while the screen is shown.
    if (HWButtons::GetInstance().get(Interface::IButtons::Id::SW3)) {
        sendEventToGui(B2GEvent::MediaControlRequest{});
    }
}


// BLE
void Backend::onPinRequest(uint32_t pin)
{
    mBlePinRequested = true;
    sendEventToGui(B2GEvent::BlePinCode{pin});
}

void Backend::onPair(bool state)
{
    sendEventToGui(B2GEvent::BlePair{state});
    sendEventToGui(B2GEvent::BleBond{ComponentFactory::GetInstance().getBle().getBondedCount()});
}

void Backend::onEncrypt(bool state)
{
    if (state && !mBlePinRequested) {
        sendEventToGui(B2GEvent::BleReconnect{});
    }
}

void Backend::onConnect(const Ble::Address &addr)
{
#if LOG_MODULE_LEVEL == LOG_LEVEL_DEBUG
    char tbuff[24];
    LOG_DEBUG("onConnect: Address %s\n", addr.toString(tbuff));
#endif

    mBlePinRequested = false;
    sendEventToGui(B2GEvent::BleConnect{true});
}

void Backend::onDisconnect(uint8_t reason)
{
    // Clear EPO synchronization state if it was active
    if (mEpoSyncState) {
        mEpoSyncState = false;
        sendEventToGui(B2GEvent::GpsEpoSync{mEpoSyncState});
    }

    LOG_DEBUG("onDisconnect: Reason 0x%0X\n", reason);
    sendEventToGui(B2GEvent::BleConnect{false});
}

void Backend::applyTimeZone(int16_t zone)
{
    OS::MutexCS cs(mTimeMutex);

    const TimeZoneTable::Zone *picked = TimeZoneTable::get(zone);
    if (picked != nullptr) {
        TimePorting_setTimeZoneRule(picked->rule);
        mTimeZone = zone;
    } else {
        mTimeZone = TimeZoneTable::kAuto;
        TimePorting_updateTimeZone();  // The phone's zone, from the RTC backup registers
    }
    LOG_INFO("time zone: %s\n", picked != nullptr ? picked->name : "auto");

    // Redraw the face now, rather than at the end of the minute.
    time_t now = time(nullptr);
    std::tm localTime{};
    if (localtime_r(&now, &localTime) != nullptr) {
        sendEventToGui(B2GEvent::Time{localTime});
    }
}

void Backend::setClockUtc(int64_t utc)
{
    OS::MutexCS cs(mTimeMutex);

    TimePorting_setTime(CivilTime::fromSeconds(utc));

    time_t now = time(nullptr);
    std::tm localTime{};
    if (localtime_r(&now, &localTime) != nullptr) {
        sendEventToGui(B2GEvent::Time{localTime});
    }
}

// BLE CurrentTimeService
void Backend::onWriteTime(std::tm localTime)
{
    OS::MutexCS cs(mTimeMutex);

    // With a zone picked, the C library's rule is that zone's, not the
    // phone's: convert with the phone's own offset, which the RTC backup
    // registers hold.
    if (mTimeZone != TimeZoneTable::kAuto) {
        Driver::Rtc &rtc = Driver::Rtc::GetInstance();
        setClockUtc(PhoneTime::localToUtc(localTime, PhoneTime::utcOffset(rtc.getTimeZone(), rtc.getDstOffset())));
        return;
    }

    // 1) Let libc compute DST for this date/time
    localTime.tm_isdst = -1;

    // 2) localTime -> epoch according to the current timezone
    time_t epoch = mktime(&localTime);
    if (epoch == (time_t)-1) {
        LOG_ERROR("failed to convert [localTime -> epoch]\n");
        return;
    }

    // 3) epoch -> UTC without taking into account the current timezone
    std::tm utctime;
    if (gmtime_r(&epoch, &utctime) == nullptr) {
        LOG_ERROR("failed to convert [epoch -> UTC]\n");
        return;
    }

    // 4) Write UTC time to the RTC
    TimePorting_setTime(utctime);

    // 5) Speed up the time update on the screen, without
    // waiting for the end of the current minute
    sendEventToGui(B2GEvent::Time {localTime});
}

void Backend::onReadTime(std::tm &localTime)
{
    time_t now = time(nullptr);
    if (localtime_r(&now, &localTime) == nullptr) {
        LOG_ERROR("failed to get localtime\n");
        return;
    }
}

void Backend::onWriteTimeZoneDST(int tz, int dstOffset)
{
    OS::MutexCS cs(mTimeMutex);

    int tzCurrent        = Driver::Rtc::GetInstance().getTimeZone();
    int dstOffsetCurrent = Driver::Rtc::GetInstance().getDstOffset();

    // BLE TimeZone already includes DST,
    // however in the system we use them separately
    tz -= dstOffset;

    // An unset zone reads as 0, which can equal the new one; it still
    // has to be written so it reads as set.
    if (Driver::Rtc::GetInstance().isTimeZoneSet() &&
        tzCurrent == tz && dstOffsetCurrent == dstOffset) {
        return;
    }

    // With a zone picked, store the phone's zone and keep the face on the
    // picked one. Keep the phone's local time, as Auto does below: a time the
    // phone sent before this was converted with its old offset.
    if (mTimeZone != TimeZoneTable::kAuto) {
        Driver::Rtc &rtc = Driver::Rtc::GetInstance();
        const bool clockSet = rtc.isTimeSet();
        const int64_t utc = static_cast<int64_t>(time(nullptr));
        rtc.setTimeZone(tz);
        rtc.setDstOffset(dstOffset);
        if (clockSet) {
            setClockUtc(PhoneTime::afterOffsetChange(utc, PhoneTime::utcOffset(tzCurrent, dstOffsetCurrent),
                                                     PhoneTime::utcOffset(tz, dstOffset)));
        }
        return;
    }

    // With the clock unset there is no local time worth keeping: only
    // apply the zone. Re-writing the time here would mark the RTC as set
    // at its 2000-01-01 power-on value until the phone's time write.
    if (!Driver::Rtc::GetInstance().isTimeSet()) {
        Driver::Rtc::GetInstance().setTimeZone(tz);
        Driver::Rtc::GetInstance().setDstOffset(dstOffset);
        TimePorting_updateTimeZone();
        return;
    }

    // 1) Remember current localtime
    time_t now = time(nullptr);
    std::tm localTime{};
    if (localtime_r(&now, &localTime) == nullptr) {
        LOG_ERROR("failed to get localtime\n");
        return;
    }

    // 2) Apply new timezone and DST to the RTC
    Driver::Rtc::GetInstance().setTimeZone(tz);
    Driver::Rtc::GetInstance().setDstOffset(dstOffset);

    // 3) Apply new timezone and DST to the libc (rely on the RTC values)
    TimePorting_updateTimeZone();

    // 4) Set localtime again
    onWriteTime(localTime);
}

void Backend::onReadTimeZoneDST(int &tz, int &dstOffset)
{
    OS::MutexCS cs(mTimeMutex);

    // With a zone picked, the offset the face shows. The live TZ is the
    // picked zone's rule, so newlib works it out. The app only reads this
    // for its developer menu; it never writes a read zone back.
    if (mTimeZone != TimeZoneTable::kAuto) {
        time_t now = time(nullptr);
        std::tm local{};
        if (localtime_r(&now, &local) != nullptr) {
            tz = static_cast<int>(CivilTime::toSeconds(local) - static_cast<int64_t>(now));
            // The same wall clock read as standard time is later by the DST
            // amount. Not from newlib's _timezone: the C library image sets
            // its own copy and does not export it, and the kernel's is unset.
            dstOffset = 0;
            if (local.tm_isdst > 0) {
                std::tm standard = local;
                standard.tm_isdst = 0;
                dstOffset = static_cast<int>(mktime(&standard) - now);
            }
            return;
        }
    }

    dstOffset = Driver::Rtc::GetInstance().getDstOffset();

    // BLE TimeZone already includes DST,
    // however in the system we use them separately
    tz = Driver::Rtc::GetInstance().getTimeZone() + dstOffset;
}

// BLE BatteryService
void Backend::onReadBatteryLevel(float &level)
{
    level = Power::GetInstance().getBatteryLevel();
}

// BLE File transfer
void Backend::onFileWrite(const char *path, uint8_t pct)
{
    // path - relative to BLE_ROOT_DIR
    //LOG_DEBUG("onFileWrite %s %d%%\n", path, pct);

    char realPath[Interface::IFileSystem::skMaxPathLen] {};
    if (!mBleFileSystem.getFullPath(realPath, sizeof(realPath), path)) {
        return;
    }

    if (pct == 100 && isBleSettingsFile(realPath)) {
        Settings::Manager &sm = Settings::Manager::GetInstance();
        sm.load();
        // The phone's FTS write bypasses the manager's atomic write(), so
        // refresh the ".bak" from the just-written primary - otherwise a
        // phone-only-written watch has no crash-safe fallback.
        sm.refreshBackup();

        if (pBleNotificationService) {
            pBleNotificationService->enablePhoneNotification(sm.getSettings().phone.notifications);
        }
        applyActivityHrThreshold();   // HR zones may have changed
        sendEventToGui(B2GEvent::Settings{sm.getSettings()});
        LOG_INFO("Settings updated\n");
    }

    if (isBleFirmwareFile(realPath) || isBleAppFile(realPath)) {
        sendEventToGui(B2GEvent::FirmwareUpdate{pct <= 100, pct});
        if (pct == 100) {
            sendEventToGui(B2GEvent::FirmwareUpdate{false, 100});
        }
    }

    if (isBleEpoFile(realPath)) {
        bool syncState = true;

        if (pct == 100) {
            LOG_INFO("EPO file updated [%s]\n", realPath);
            // We cannot read the updated information
            // directly here because it would lock the
            // file for writing from BLE.
            syncState = false;
        }

        if (mEpoSyncState != syncState) {
            mEpoSyncState = syncState;
            sendEventToGui(B2GEvent::GpsEpoSync{mEpoSyncState});
        }
    }

}

void Backend::onFileRead(const char *path, uint8_t pct)
{

}

// BLE Mobile app notifications
void Backend::onNotificationAdd(std::shared_ptr<PhoneNotification> &notification, bool isNew)
{
    LOG_DEBUG("Notification #%u (%s)\n", notification->getUid(), isNew ? "new" : "modified");
#if 1
    char buf[64] {};
    std::tm time = notification->getTimestamp();
    std::strftime(buf, sizeof(buf), "%Y-%m-%d %H:%M:%S", &time);
    LOG_DEBUG(" Date:     [%s]\n", buf);

    LOG_DEBUG(" App ID:   [%.*s]\n", notification->getAppId().size(), notification->getAppId().data());
    //LOG_DEBUG_DUMP(notification->getAppId().data(), notification->getAppId().size());
    LOG_DEBUG(" Title:    [%.*s]\n", notification->getTitle().size(), notification->getTitle().data());
    //LOG_DEBUG_DUMP(notification->getTitle().data(), notification->getTitle().size());
    LOG_DEBUG(" SubTitle: [%.*s]\n", notification->getSubTitle().size(), notification->getSubTitle().data());
    //LOG_DEBUG_DUMP(notification->getSubTitle().data(), notification->getSubTitle().size());
    LOG_DEBUG(" Message:  [%.*s]\n", notification->getMsg().size(), notification->getMsg().data());
    //LOG_DEBUG_DUMP(notification->getMsg().data(), notification->getMsg().size());
    LOG_DEBUG(" P. label: [%.*s]\n", notification->getPositiveAction().size(), notification->getPositiveAction().data());
    //LOG_DEBUG_DUMP(notification->getPositiveAction().data(), notification->getPositiveAction().size());
    LOG_DEBUG(" N. label: [%.*s]\n", notification->getNegativeAction().size(), notification->getNegativeAction().data());
    //LOG_DEBUG_DUMP(notification->getNegativeAction().data(), notification->getNegativeAction().size());
#endif

    WatchSettings settings = Settings::Manager::GetInstance().getSettings();

    if (settings.phone.notifications) {
        sendEventToGui(B2GEvent::PhoneNotificationAdd {notification, isNew});
    }
}

void Backend::onNotificationRemove(uint32_t uid)
{
    LOG_DEBUG("Notification #%u - Removed\n", uid);
    sendEventToGui(B2GEvent::PhoneNotificationRemove {uid, false});
}

void Backend::onNotificationRemoveAll()
{
    sendEventToGui(B2GEvent::PhoneNotificationRemove {0, true});
}

void Backend::onNowPlaying(const std::shared_ptr<NowPlaying> &nowPlaying)
{
    sendEventToGui(B2GEvent::MediaNowPlaying {nowPlaying});
}

void Backend::onRebootReq()
{
    Power::GetInstance().reboot();
}

bool Backend::onFwUpdateReq(const char *path)
{
    if (!stageFwUpdate(path)) {
        return false;
    }

    Power::GetInstance().reboot();

    return true;
}

bool Backend::stageFwUpdate(const char *path)
{
    // path - relative to BLE_ROOT_DIR

    char realPath[Interface::IFileSystem::skMaxPathLen] {};
    if (!mBleFileSystem.getFullPath(realPath, sizeof(realPath), path)) {
        return false;
    }

    if (!isBleFirmwareFile(realPath)) {
        LOG_ERROR("Wrong file path [%s]\n", realPath);
        return false;
    }


    FS::FileSystem &fs = FS::FileSystem::GetInstance();

    if (!fs.exist(realPath)) {
        LOG_ERROR("No file [%s]\n", realPath);
        return false;
    }

    // Documented contract: the phone app requires battery > 10% to start a
    // firmware update, otherwise the command returns an error. This is the
    // user-visible SOC (getBatteryLevel reports raw SOC now), and stays
    // above the bootloader's own cutoff so the app fails first.
    if (Power::GetInstance().getBatteryLevel() < 10) {
        LOG_ERROR("Low battery\n");
        return false;
    }

    if (!fs.copy(realPath, BOOTLOADER_OTA_PATH)) {
        LOG_ERROR("Failed to copy file in the bootloader directory\n");
        return false;
    }

    fs.remove(realPath);

    return true;
}

void Backend::onFindPhoneConfirmation()
{
    // Cleared first, so a callback already running does not rearm.
    mFindPhoneActive.store(false);
    stopFindPhoneTimer();
    if (pBleCustomCommandService) {
        pBleCustomCommandService->sendEventFindPhoneAlert(false);
    }
    sendEventToGui(B2GEvent::FindPhoneConfirmation {});
    LOG_DEBUG("Phone found\n");
}

void Backend::onEventNotificationsChanged(bool enabled)
{
    if (!enabled) {
        return;
    }

    // The error event is only pushed when the condition changes, so a phone
    // that subscribes while a condition already stands would never hear about
    // it. Ask for the current state to be re-announced, including "no error",
    // so the phone has a defined starting point after every reconnection.
    //
    // Only a request is made here. This runs inside the BLE stack's own event
    // dispatch, under its core lock, so writing a characteristic from here
    // would re-enter the stack and stall the very thread that has to drain the
    // transmit pool. The answer comes back on the monitor's thread instead.
    ErrorMonitor::GetInstance().requestConditionResend();
}

void Backend::loadCoreModuleInfo()
{
    Instance::I2C& i2c = Instance::I2C::getInstance();
    Component::ModuleInfoStorage storage(i2c.getMainBus(),
                                         i2c.getSensor1Bus(),
                                         i2c.getSensor2Bus(),
                                         i2c.getBodyBus(),
                                         MODULE_INFO_CORE_FILE_FULL_PATH);

    // mCoreModuleInfo is zero-initialized, so all fields are "" if the record
    // has never been programmed; the BLE DIS then advertises empty strings.
    if (!storage.read(Component::ModuleInfoStorage::Module::CORE, mCoreModuleInfo)) {
        LOG_WARNING("Failed to read core module info\n");
        return;
    }

    LOG_INFO("Core module: name=%s revision=%s serial=%s\n",
            mCoreModuleInfo.name, mCoreModuleInfo.revision, mCoreModuleInfo.serial);
}

void Backend::onReadDailyHealth(uint16_t  year,
                                uint8_t   month,
                                uint8_t   day,
                                uint32_t& steps,
                                uint32_t& floors,
                                uint32_t& actMin,
                                uint32_t& RHR,
                                uint32_t& AHR)
{

    DailyHealth::Service &dhManager = Instance::DailyHealthService::getInstance().getService();
    if (dhManager.isInitialized()) {
        std::tm date{};
        date.tm_year = static_cast<int>(year) - 1900;
        date.tm_mon  = static_cast<int>(month) - 1;
        date.tm_mday = static_cast<int>(day);

        DailyHealth::DailyRecord r = dhManager.getStoredRecord(date);

        steps  = r.steps;
        floors = r.floorsUp + r.floorsDown;
        actMin = r.activityMinutes;
        RHR    = r.restingHeartRate;
        AHR    = r.averageHeartRate;
        LOG_DEBUG("Request data for %04u-%02u-%02u [steps %u, floors %u, act %u, RHR %u, AHR %u]\n",
                year, month, day,
                steps, floors, actMin, RHR, AHR);
    }
}

void Backend::onReadEpoPeriod(uint32_t &sgps, uint32_t &egps,
        uint32_t &sglo, uint32_t &eglo, uint32_t &sgal, uint32_t &egal,
        uint32_t &sbei, uint32_t &ebei, uint32_t &sqzs, uint32_t &eqzs)
{
    Interface::IGps &gps = ComponentFactory::GetInstance().getGps();

    Interface::IGps::EpoPeriod period = gps.getEpoFilePeriod();
    sgps = period.gps.start;
    egps = period.gps.end;
    sglo = period.glonass.start;
    eglo = period.glonass.end;
    sgal = period.galileo.start;
    egal = period.galileo.end;
    sbei = period.beidou.start;
    ebei = period.beidou.end;
    sqzs = period.qzss.start;
    eqzs = period.qzss.end;

    LOG_DEBUG("GPS: %u-%u, GLO: %u-%u, GAL: %u-%u, BD: %u-%u, QZZS: %u-%u\n",
            sgps, egps, sglo, eglo, sgal, egal, sbei, ebei, sqzs, eqzs);
}

void Backend::onWriteReferenceLocation(float lat, float lon, float alt)
{
    Interface::IGps &gps = ComponentFactory::GetInstance().getGps();

    // The position itself stays out of the log, which is written to storage
    LOG_INFO("Reference location received\n");

    gps.setReferenceLocation(lat, lon, alt);

    if (alt >= 0.000001f) {
        mAltitudeStorage.set(alt);
        Instance::SensorLayer::getInstance().getSensorBarometer().computeP0(alt);
    } else {
        LOG_INFO("Invalid altitude\n");
    }
}

void Backend::onReadDailyHealthHrMatrix(uint16_t year, uint8_t month, uint8_t day, uint8_t hour,
                     uint8_t (&out)[60])
{
    DailyHealth::Service &dhManager = Instance::DailyHealthService::getInstance().getService();
    if (dhManager.isInitialized() && (hour < 24)) {
        std::tm date{};
        date.tm_year = static_cast<int>(year) - 1900;
        date.tm_mon  = static_cast<int>(month) - 1;
        date.tm_mday = static_cast<int>(day);
        date.tm_hour = static_cast<int>(hour);

        dhManager.getStoredHrSeries(date, out);

        LOG_DEBUG("Request data for %04u-%02u-%02u, hour %u\n",
                year, month, day, hour);
    }
}

// GPS
void Backend::onGpsFix(bool acquired)
{
    LOG_INFO("Gps Fix: %u\n", acquired);
}

void Backend::onGpsTime(std::time_t utc)
{
    OS::MutexCS cs(mTimeMutex);

    std::time_t rtc = time(nullptr);
    int64_t diff = static_cast<int64_t>(utc) - static_cast<int64_t>(rtc);

    if (diff > 5 || diff < -5) {
        LOG_INFO("GPS time: clock off by %ld s, corrected\n", static_cast<long>(diff));
        // The phone's path too: sets the RTC under the time lock and redraws
        // the face now, rather than at the end of the minute.
        setClockUtc(static_cast<int64_t>(utc));
    }
}

void Backend::onGpsLocation(Interface::IGps::LocationInfo location)
{
    //LOG_DEBUG("onGpsLocation lat = %f,  lon = %f\n", location.lat, location.lon);
}


// APP LifeCycleCallback
void Backend::onGuiStart(App::Application *app)
{
    LOG_DEBUG("App: %s, PID 0x%08X\n", app->getName(), app->getGuiPID());

    // For debug only
    WatchSettingsDebug settingsDebug = Settings::DebugManager::GetInstance().getSettings();
    // Matches the launcher name from the app's manifest (APP_USER_NAME).
    if (strcmp("Run", app->getName()) == 0) {
        if (settingsDebug.fusionCfg.logToCSV) {
            mAccelLogger.start();
        }

        if (settingsDebug.fusionCfg.logToBLE) {
            mAccelBleLogger.start();
        }
    }

}

void Backend::onSrvStop(App::Application *app)
{
    // On the stopping app's thread. Only when some app holds sleep mode, so
    // the queue does not carry a check for every app that stops.
    if (mSleepHoldCount.load() != 0) {
        (void)sendEventToBackend(G2BEvent::SleepHoldCheck {app->getAppID()});
    }

    // Its image slot may be free now, for a glance that was refused.
    postGlanceRetry();
}

void Backend::onGuiStop(App::Application *app)
{
    LOG_DEBUG("App: %s, PID 0x%08X\n", app->getName(), app->getGuiPID());

    if (mSleepHoldCount.load() != 0) {
        (void)sendEventToBackend(G2BEvent::SleepHoldCheck {app->getAppID()});
    }

    // A user app stopping does not decide anything here: what a watch face
    // does depends on which screen is up, and the home screen says so itself
    // when it comes back. A face stopping is the one thing no screen can find
    // out on its own, so it is carried to the Backend thread and answered
    // there -- this runs on the thread of the app that just stopped.
    if (app->isType(App::Type::kClockface)
            && !sendEventToBackend(G2BEvent::WatchFaceStopped{app->getGuiPID()})) {
        // The only way a screen learns that the face it is drawing has gone.
        // Dropped, it leaves the home screen naming an app that will never draw
        // again, which no later event corrects.
        LOG_ERROR("Watch face stop dropped (backend queue full)\n");
    }

    sendEventToGui(B2GEvent::UserAppStopped{app->getGuiPID()});

    // Its image slot may be free now, for a glance that was refused.
    postGlanceRetry();

    // For debug only
    WatchSettingsDebug settingsDebug = Settings::DebugManager::GetInstance().getSettings();
    // Matches the launcher name from the app's manifest (APP_USER_NAME).
    if (strcmp("Run", app->getName()) == 0) {
        if (settingsDebug.fusionCfg.logToCSV) {
            mAccelLogger.stop();
        }

        if (settingsDebug.fusionCfg.logToBLE) {
            mAccelBleLogger.stop();
        }
    }
}

void Backend::postGlanceRetry()
{
    // On the stopping app's own thread. Nothing to do unless a glance could
    // be waiting for the slot, and one event in the queue is enough.
    if (!mGlancesOpen.load() || mGlanceRetryPending.exchange(true)) {
        return;
    }
    if (!sendEventToBackend(G2BEvent::GlancesRetry{})) {
        // Not lost: the GUI's next list request looks at the releases too.
        mGlanceRetryPending.store(false);
    }
}

void Backend::onIdle(App::Application *app)
{
    (void)app;

    // Runs on the idle app's own thread, which cannot free its own instance
    // (that joins it), so the work is carried to the Backend thread. One
    // event at a time: the queue is shared with the GUI and a dozen glances
    // exit together, so a report per app could crowd out the user's input.
    if (mAppsIdlePending.exchange(true)) {
        return;
    }

    if (!sendEventToBackend(G2BEvent::AppsIdle{})) {
        // Not lost for good: the next app to go idle posts it again, and an
        // instance that stays only costs memory until then.
        mAppsIdlePending.store(false);
        LOG_WARNING("Idle app release dropped (backend queue full)\n");
    }
}

void Backend::onGlanceUpdate(App::Application *app)
{
    (void)app;

    // On the reporting app's own thread, which must not build the list: that
    // reads every glance app and the sort settings, which belong to the
    // Backend thread. Carried there as onIdle() carries its report, and as
    // that one is, coalesced: a dozen glances starting together ask for one
    // list, not a dozen.
    if (!mGlancesOpen.load()) {
        return;
    }
    // Read after the screen is seen open, so it is this visit's or a later
    // one's, never the one before.
    const uint32_t visit = mGlanceList.visit();
    if (!mGlanceList.markDirty(visit)) {
        return;
    }
    if (!sendEventToBackend(G2BEvent::AppGlancesChanged{visit})) {
        // Not lost for good: the state stays dirty, so the next report or the
        // GUI's next ask sends it.
        mGlanceList.postFailed(visit);
        LOG_WARNING("Glance list push dropped (backend queue full)\n");
    }
}

void Backend::onGuiResume(App::Application *app)
{
    LOG_DEBUG("App: %s, PID 0x%08X\n", app->getName(), app->getGuiPID());
}

void Backend::onGuiSuspend(App::Application *app)
{
    LOG_DEBUG("App: %s, PID 0x%08X\n", app->getName(), app->getGuiPID());
    //sendEventToGui(B2GEvent::UserAppStopped{app->getGuiPID()});
}

void Backend::onGuiStartFailed(App::Application *app)
{
    // On the app's own thread, which cannot stop the face: that is done on the
    // Backend thread, where faces are loaded and unloaded.
    if (!sendEventToBackend(G2BEvent::AppGuiDidNotFit{app->getSrvPID()})) {
        LOG_ERROR("[%s] GUI did not fit, and the request for room was dropped "
                  "(backend queue full)\n", app->getName());
    }
}

void Backend::onGuiResumeRequest(App::Application *app)
{
    LOG_DEBUG("App: %s, PID 0x%08X\n", app->getName(), app->getGuiPID());
    // Attempt 0: the app asked for this, not the user, so it must not claim
    // an origin recorded for a launch still in flight for the same pid.
    sendEventToGui(B2GEvent::UserAppStartReq{app->getGuiPID(), 0});
}

void Backend::onCapabilities(App::Application *app, const App::Capabilities &caps)
{
    LOG_DEBUG("App: %s, PID 0x%08X\n", app->getName(), app->getGuiPID());
    sendEventToGui(B2GEvent::UserAppCapabilities{app->getGuiPID(), caps});
}

void Backend::onNewActivity(App::Application *app)
{
    LOG_DEBUG("App: %s, PID 0x%08X\n", app->getName(), app->getGuiPID());
    if (pBleCustomCommandService) {
        pBleCustomCommandService->sendEventActivityEnded(app->getAppID());
    }
}

// The widget label is sized by the SDK on the kernel side; HomeWidgetData
// hardcodes its own size to keep SDK headers out of the GUI-facing type. Assert
// they match so copying one into the other is a same-size move, never a
// byte-level truncation that could split a UTF-8 sequence.
static_assert(SDK::Message::WIDGET_TEXT_BYTES == HomeWidgetData::kTextBytes,
              "widget label buffer size drifted; the copy would split UTF-8");

void Backend::onWidgetStart(App::Application *app)
{
    LOG_DEBUG("Widget start from '%s'\n", app->getName());
    (void)app;   // otherwise unused when LOG_DEBUG compiles out
    // Transport only: forward the claim as-is. The GUI keeps the bottom bar on
    // daily health until an update carries content (see WatchFace1::setHomeWidget),
    // so a START on its own shows nothing.
    B2GEvent::HomeWidget w {};
    w.data.active = true;
    sendEventToGui(w);
}

void Backend::onWidgetUpdate(App::Application *app, const App::WidgetContent &content)
{
    LOG_DEBUG("Widget update from '%s'\n", app->getName());
    (void)app;   // otherwise unused when LOG_DEBUG compiles out
    // Decode the SDK bitmask here (the GUI stays SDK-free).
    B2GEvent::HomeWidget w {};
    w.data.active      = true;
    w.data.showText    = (content.shown & SDK::Message::WIDGET_SHOW_TEXT) != 0;
    w.data.showPercent = (content.shown & SDK::Message::WIDGET_SHOW_PERCENT) != 0;
    w.data.fromEnd     = (content.shown & SDK::Message::WIDGET_PROGRESS_FROM_END) != 0;
    w.data.percent     = content.percent;
    snprintf(w.data.text, sizeof(w.data.text), "%s", content.text);
    sendEventToGui(w);
}

void Backend::onWidgetStop(App::Application *app)
{
    LOG_DEBUG("Widget stop from '%s'\n", app->getName());
    (void)app;   // otherwise unused when LOG_DEBUG compiles out
    // Best-effort: sendEventToGui drops on a full queue, so a lost STOP would
    // leave a stale widget on the home screen (very unlikely; no periodic
    // reconcile in v1).
    B2GEvent::HomeWidget w {};
    w.data.active = false;
    sendEventToGui(w);
}

bool Backend::onSleepModeRequest(App::Application *app, bool on)
{
    LOG_INFO("Sleep mode hold %s by '%s'\n", on ? "taken" : "released", app->getName());
    // Called on the app's thread. The holds and the settings belong to the
    // backend thread, so the request is carried there. A dropped release is
    // not lost for good: the hold also goes when the app stops.
    if (!sendEventToBackend(G2BEvent::SleepHold {app->getAppID(), on})) {
        LOG_WARNING("Sleep mode request dropped: queue full\n");
        return false;
    }
    return true;
}

// Daily Health
void Backend::onSleepReport(const char* title, const char* subTitle, const char* body)
{
    // Runs on the Daily Health worker, like onDailyValuesChange.
    const std::time_t now = time(nullptr);
    std::tm tm{};
    localtime_r(&now, &tm);
    const uint32_t day = static_cast<uint32_t>(tm.tm_yday) & 0xFFFFu;
    // A short card: the report itself is a screen of its own, which R1 on
    // this notification opens (PhoneNotificationView).
    (void)subTitle;
    (void)body;
    auto n = std::make_shared<PhoneNotification>(
            OS::GetTimeMs(), PhoneNotification::Platform::IOS,
            skSleepUidBase | day, PhoneNotification::Category::UNSPECIFIED, tm,
            "Good morning", title, "Your sleep report is ready. Press R1 to open it.",
            "una.sleep", "", "");
    if (!n) {
        LOG_ERROR("Sleep report: no memory\n");
        return;
    }
    LOG_INFO("Sleep report: %s, %s\n%s\n", title, subTitle, body);
    sendEventToGui(B2GEvent::PhoneNotificationAdd {n, true});
}

void Backend::onDailyValuesChange(DailyHealth::DailyRecord record)
{
    B2GEvent::DailyHealth dh {};
    dh.steps            = record.steps;
    dh.floors           = record.floorsUp + record.floorsDown;
    dh.activityMinutes  = record.activityMinutes;
    dh.restingHeartRate = record.restingHeartRate;
    dh.averageHeartRate = record.averageHeartRate;

    sendEventToGui(dh);
}

