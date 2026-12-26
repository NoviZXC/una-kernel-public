/**
 ******************************************************************************
 * @file    Power.cpp
 * @brief   Device power management.
 ******************************************************************************
 *
 ******************************************************************************
 */

#include "Power.hpp"
#include "Hrv/DebugLog.hpp"

#define LOG_MODULE_PRX      "Power"
#define LOG_MODULE_LEVEL    LOG_LEVEL_INFO
#include "Logger.h"

#include <cassert>
#include "System.hpp"
#include "Pmic.hpp"
#include "FuelGauge.hpp"
#include "Gpio.hpp"
#include "SwTimer.hpp"
#include "Rtc.hpp"
#include "Loggers/SystemLogger.hpp"

void Power::run()
{
    if (!mThread.init("Power", this, &Power::thread, osPriorityNormal, 5000)) {
        LOG_ERROR("mThread.init failed.\n");
    }
}

void Power::stop()
{
    mThread.deinit();
}

bool Power::setChargingInhibited(bool inhibit)
{
    // The PMIC write is a read-modify-write over I2C and can fail. Report that
    // rather than swallow it: this is the action a protection rule relies on,
    // and the caller has to know it did not stick. Nothing is published until
    // the hardware has taken it, otherwise the screen and the phone would show
    // charging as stopped while it is still running.
    if (!Pmic::GetInstance().setChargeEnable(!inhibit)) {
        LOG_ERROR("Charging %s FAILED\n", inhibit ? "inhibit" : "arm");
        return false;
    }

    if (mChargingInhibited != inhibit) {
        mChargingInhibited = inhibit;
        LOG_INFO("Charging %s\n", inhibit ? "inhibited" : "armed");
        mObserver.notify(&StatusCallback::onChargingInhibited, inhibit);
    }

    return true;
}

bool Power::workerTakesCmds() const
{
    // The queue exists from construction, so a push succeeds before run() has
    // started the worker, after stop(), and on the worker itself: in each the
    // command would never be taken.
    return mThread.isRun() && osThreadGetId() != mThread.getId();
}

void Power::powerOff()
{
    Cmd cmd {Cmd::Id::POWER_OFF};
    if (!workerTakesCmds() || !sendToQueue(cmd, 100)) {
        // Nothing would handle it, and the wait below would never end: power
        // off from here instead, as hPowerOff() does after notifying.
        cutPower();
    }

    while (true) {
        OS::Delay(1000);
    }
}

void Power::reboot()
{
    Cmd cmd {Cmd::Id::REBOOT};
    if (!workerTakesCmds() || !sendToQueue(cmd, 100)) {
        // Nothing would handle it, and the wait below would never end: restart
        // from here instead, closing the system log first as hReboot() does.
        if (Component::SystemLogger::isStarted()) {
            Component::SystemLogger::GetInstance().stop();
        }
        Driver::System::Reset();
    }

    while (true) {
        OS::Delay(1000);
    }
}

void Power::onIrq()
{
    // ISR context. Coalesce: only enqueue when no IRQ_PWR_LINE is already
    // pending. Avoids burst from USB-C contact bounce flooding the queue.
    if (!mPwrLineDirty.exchange(true, std::memory_order_acq_rel)) {
        Cmd cmd {Cmd::Id::IRQ_PWR_LINE};
        sendToQueue(cmd, 0);
    }
}

void Power::onUsbFaultIrq()
{
    // ISR context. Coalesce IRQ_USB_LINE similarly to onIrq().
    if (!mUsbLineDirty.exchange(true, std::memory_order_acq_rel)) {
        Cmd cmd {Cmd::Id::IRQ_USB_LINE};
        sendToQueue(cmd, 0);
    }
}

void Power::lowBattTimHandler(void *arg)
{
    Cmd cmd {Cmd::Id::POWER_LOW_BATTERY_TIMEOUT};
    sendToQueue(cmd, 100);
}

void Power::fuelGaugeTimHandler(void *arg)
{
    // Periodic timer context. Coalesce so back-to-back fires (e.g. when
    // the Power thread was blocked on bus-free wait) collapse to one poll.
    if (!mFuelGaugePollDirty.exchange(true, std::memory_order_acq_rel)) {
        Cmd cmd {Cmd::Id::FUELGAUGE_POLL};
        sendToQueue(cmd, 100);
    }
}

void Power::fuelGaugeHandler()
{
    static int32_t sNotifyLevel = UINT32_MAX;
    static bool sLowBatteryNotified = false;

    // Read the whole gauge in one block. getTelemetry() returns false when the
    // gauge is absent or the I2C read fails - both of which the per-register
    // getters would instead report as a bogus 0, which then reads as an empty
    // battery and arms the power-off. Skip the cycle on a bad read and keep the
    // last known level for the UI; a valid reading follows on the next poll.
    Hardware::MAX17262::Telemetry t;
    if (!FuelGauge::GetInstance().getTelemetry(t)) {
        return;
    }

    // TEST BUILD 6: keep FullCapRep while no charger is attached.
    //
    // Measured on a watch (25 h off the cable, 2026-12-08): with VFSOC above
    // FullSOCThr the gauge keeps qualifying an end of charge on the small
    // positive currents it reads at rest (FStat.FQ toggles about once a
    // minute) and lowers FullCapRep to RepCap each time. RepCap fell 204 ->
    // 176 mAh, FullCapRep followed it one step behind, and RepSOC stayed at
    // 100 %. An end of charge cannot happen without a charger, so off the
    // cable FullCapRep may not go down: remember it, and write it back when
    // the gauge lowers it. On the cable the gauge is left alone, so a real
    // end of charge still teaches it the capacity.
    {
        constexpr uint8_t  kRegFullCapRep = 0x10;
        constexpr uint16_t kMinRaw        = 100;    //  50 mAh (0.5 mAh per count)
        constexpr uint16_t kMaxRaw        = 1200;   // 600 mAh
        static bool     sHeld     = false;
        static uint16_t sHeldRaw  = 0;
        static uint32_t sRestores = 0;

        uint16_t raw = 0;
        if (mIsUsbDetected) {
            if (sHeld) {
                Hrv::dbg("Batt6 release (cable) held %u restores %u",
                         static_cast<unsigned>(sHeldRaw / 2u), static_cast<unsigned>(sRestores));
            }
            sHeld = false;
        } else if (FuelGauge::GetInstance().readRawReg(kRegFullCapRep, raw) &&
                   raw >= kMinRaw && raw <= kMaxRaw) {
            if (!sHeld) {
                sHeld     = true;
                sHeldRaw  = raw;
                sRestores = 0;
                Hrv::dbg("Batt6 hold fullcaprep %u", static_cast<unsigned>(raw / 2u));
            } else if (raw > sHeldRaw) {
                sHeldRaw = raw;
            } else if (raw < sHeldRaw) {
                if (FuelGauge::GetInstance().writeRawReg(kRegFullCapRep, sHeldRaw)) {
                    ++sRestores;
                    // What the gauge saw when it lowered it: the evidence for
                    // the false end of charge. It can happen every minute or
                    // two, so only the first 20 and then every 20th are kept.
                    if (sRestores <= 20u || (sRestores % 20u) == 0u) {
                        Hrv::dbg("Batt6 restore #%u fullcaprep %u -> %u I %d uA avgI %d uA fs %04x",
                                 static_cast<unsigned>(sRestores),
                                 static_cast<unsigned>(raw / 2u), static_cast<unsigned>(sHeldRaw / 2u),
                                 static_cast<int>(t.current * 1000.0f),
                                 static_cast<int>(t.avgCurrent * 1000.0f),
                                 static_cast<unsigned>(t.fStat));
                    }
                    // RepSOC in this reading may be RepCap over the lowered
                    // FullCapRep; work it out again from RepCap (reg 0x05).
                    uint16_t repCapRaw = 0;
                    if (FuelGauge::GetInstance().readRawReg(0x05, repCapRaw) && repCapRaw <= sHeldRaw) {
                        t.repSoc = 100.0f * static_cast<float>(repCapRaw) / static_cast<float>(sHeldRaw);
                    }
                    t.fullCapRep = static_cast<float>(sHeldRaw) * 0.5f;
                }
            }
        }
    }

    mBattLevel = (t.repSoc > 100.0f) ? 100.0f : t.repSoc;

    // TEST BUILD: the gauge read 100 % through a night and a run. Trace the
    // raw gauge every 15 min (and on the first read) to tell a stalled
    // RepSOC from a battery that really did not drain.
    {
        static uint32_t sLastTraceMs = 0;
        static bool     sTraced      = false;
        const uint32_t  now          = OS::GetTimeMs();
        FuelGauge& fg = FuelGauge::GetInstance();
        auto reg = [&fg](uint8_t r) -> unsigned {
            uint16_t v = 0;
            return fg.readRawReg(r, v) ? v : 0xFFFFu;
        };
        if (!sTraced) {
            // Test build 5: the configuration the gauge is really running,
            // to compare with FuelGauge.cpp (FullSOCThr, SOCHold, IChgTerm).
            Hrv::dbg("Batt cfg design %04x ichg %04x fullThr %04x hold %04x vempty %04x model %04x",
                     reg(0x18), reg(0x1E), reg(0x13), reg(0xD3), reg(0x3A), reg(0xDB));
        }
        // Build 5b also traced on every FStat.FQ change; FQ toggles about once
        // a minute off the cable, so that became a line a minute. Every
        // 15 min is enough: each FullCapRep restore has its own line.
        if (!sTraced || (now - sLastTraceMs) >= 15u * 60u * 1000u) {
            static uint8_t sTraceCount = 0;
            const bool first = !sTraced;
            sTraced      = true;
            sLastTraceMs = now;
            // Second line: the inner SOC stages. VFSOC is the voltage-only
            // estimate, MixSOC the voltage + coulomb mix, RepCap/RepSOC what
            // is reported. RepSOC at 100 with VFSOC and MixSOC falling points
            // at the reported-value stage; all three at 100, at the model.
            // Currents in uA with their sign (the gauge's offset is up to
            // 1 mA, the same order as the watch at rest).
            Hrv::dbg("Batt2 vfsoc %u mix %u av %u repcap %u fullnom %d I %d uA avgI %d uA",
                     reg(0xFF) >> 8, reg(0x0D) >> 8, reg(0x0E) >> 8,
                     reg(0x05) / 2u,
                     static_cast<int>(t.fullCapNom),
                     static_cast<int>(t.current * 1000.0f),
                     static_cast<int>(t.avgCurrent * 1000.0f));
            Hrv::dbg("Batt soc %d.%d V %d mV avgI %d mA qh %d full %d st %04x fs %04x",
                     static_cast<int>(t.repSoc),
                     static_cast<int>(t.repSoc * 10.0f) % 10,
                     static_cast<int>(t.avgVCell * 1000.0f),
                     static_cast<int>(t.avgCurrent),
                     static_cast<int>(t.qh),
                     static_cast<int>(t.fullCapRep),
                     static_cast<unsigned>(t.status),
                     static_cast<unsigned>(t.fStat));
            // Capacities behind those percentages (0.5 mAh per count), the
            // open-circuit voltage the model works from, and the learning
            // accumulators.
            Hrv::dbg("Batt4 fullcap %u avcap %u mixcap %u vfocv %u mV dq %04x dp %04x cyc %u",
                     reg(0x35) / 2u, reg(0x1F) / 2u, reg(0x0F) / 2u,
                     static_cast<unsigned>((reg(0xFB) * 5u) / 64u),
                     static_cast<unsigned>(t.dQAcc), static_cast<unsigned>(t.dPAcc),
                     static_cast<unsigned>(t.cycles));
            // Once an hour (and at boot): the gauge's own settings, to see
            // whether anything rewrites them.
            if (first || (++sTraceCount % 4u) == 0u) {
                Hrv::dbg("Batt3 misc %04x cfg %04x cfg2 %04x learn %04x relax %04x hib %04x tmr %04x%04x",
                         reg(0x2B), reg(0x1D), reg(0xBB), reg(0x28), reg(0x2A), reg(0xBA),
                         reg(0xBE), reg(0x3E));
            }
        }
    }

    // Publish the die temperature every cycle (unthrottled): the thermal guard
    // debounces it, and this read is already validated above at no extra I2C
    // cost.
    mObserver.notify(&StatusCallback::onBatteryTemperature, t.temp);

    // Notify observers only when the integer percent changes, to throttle the
    // UI updates.
    const int32_t level = static_cast<int32_t>(mBattLevel);
    if (sNotifyLevel != level) {
        sNotifyLevel = level;

        LOG_DEBUG("onBatteryLevelChanged %.2f\n", mBattLevel);
        mObserver.notify(&StatusCallback::onBatteryLevelChanged, mBattLevel);
    }

    // Power-off trigger, evaluated every call (not gated by the notify-throttle
    // above). Fires when SOC drops below skLowBatterySoc, or - as a safety net
    // for a gauge whose SOC stalls and never falls - when the cell voltage
    // drops to the critical floor. The averaged voltage is used here, not the
    // instantaneous one: a short load spike sags VCell momentarily and would
    // otherwise trip the floor and shut the watch off with charge to spare.
    // See those constants for the thresholds and rationale. Both readings come
    // from the validated snapshot above, so neither can be a stray 0.
    const float avgVCell = t.avgVCell;
    const bool socLow          = (mBattLevel < skLowBatterySoc);
    const bool voltageCritical = (avgVCell > skMinValidVoltage
                                  && avgVCell <= skCriticalShutdownVoltage);

    if ((socLow || voltageCritical) &&
            !sLowBatteryNotified &&
            !mIsUsbDetected) // No point powering off while running on USB.
    {
        sLowBatteryNotified = true;
        LOG_WARNING("onBatteryLow (SOC %.2f%%, AvgVCell %.3f V)\n", mBattLevel, avgVCell);

        // Point of no return. Notifying observers begins an orderly,
        // irreversible shutdown of the whole system; the timer below is only a
        // backstop that forces the power-off if that staged teardown stalls,
        // and is deliberately never cancelled or re-evaluated. Every validity
        // check therefore has to happen above this line - once notified, there
        // is no way back.
        mObserver.notify(&StatusCallback::onBatteryLow);
        mLowBattTimer.start(skLowBatteryPowerOffTimeout);
    }
}

void Power::pmicHandler()
{
    Pmic::GetInstance().clearIrq();     // acknowledge / clear PMIC IRQ flags
    const bool isUsb      = Pmic::GetInstance().isUsbDetected();
    const bool isCharging = Pmic::GetInstance().isCharging();

    auto& usbProtection = UsbProtection::GetInstance();

    if (mIsUsbDetected != isUsb) {
        mIsUsbDetected = isUsb;

        if (mIsUsbDetected) {
            // --- Attach. Classify the accessory BEFORE the system is told
            //     anything: a DAM (Type-C debug-accessory) attach must never
            //     surface as a USB connection. onUsbConnected() waits for the
            //     STUSB4500 to power up; usbProtectionHandler() then reads the
            //     DAM/fault state, latches mDamLatched on DAM, and calls
            //     publishUsbState(). Visibility is therefore decided only
            //     after classification, so a DAM cable produces no spurious
            //     connect/disconnect flicker for the system. ---
            usbProtection.onUsbConnected();
            usbProtectionHandler();
        } else {
            // --- Detach. We deliberately do NOT poll STUSB4500 here. On
            //     disconnect VBUS collapses and STUSB loses power within
            //     milliseconds; it still ACKs a quick address probe (VDD held
            //     by the VBUS_CON caps) but dies mid multi-byte read, leaving
            //     SDA stuck and tripping the next PCA9420 transaction on the
            //     shared bus. Letting the chip die untouched lets
            //     I2cRtos::waitBusFree() recover the bus for the PMIC. Any
            //     fault that caused this disconnect was already captured by
            //     usbProtectionHandler while the link was alive. ---
            usbProtection.onUsbDisconnected();

            // STUSB is now unpowered; its cached state is meaningless. Drop
            // the DAM line, release the DAM visibility latch, and clear the
            // fault so the next plug cycle starts from a clean state.
            if (mUsbDAM) {
                mUsbDAM = false;
                usbProtection.enableDAMLines(false);
                // Notify observers before this Kernel-prefixed line so an
                // onUsbDam observer that gates kernel logging re-enables it
                // first and the line is not swallowed.
                mObserver.notify(&StatusCallback::onUsbDam, false);
                LOG_INFO("USB DAM deasserted (cable removed)\n");
            } else if (mDamLatched) {
                // A DAM session the fault gate kept from asserting (or
                // deasserted before the unplug, which repeats a 'false'):
                // USB was hidden, so no onUsbDetected(false) follows either.
                // Report its end all the same, so observers can close a
                // state they opened for the cable (Backend's USB drive
                // hold).
                mObserver.notify(&StatusCallback::onUsbDam, false);
            }
            mDamLatched = false;
            mUsbFault   = false;

            // Start the next cable session without a remembered healthy
            // state, so a fault present right at attach is treated as
            // permanent (no STUSB reset attempt).
            mUsbHealthySeen = false;
        }
    }

    // Charging is internal truth (PMIC reports false once VBUS is gone).
    // publishUsbState() then mirrors USB/charging/fault to the system, or
    // hides them entirely while a DAM session is latched.
    mIsCharging = isCharging;
    publishUsbState();
}

void Power::publishUsbState()
{
    // The system sees USB only when it is physically present AND the cable
    // session was not classified as a Type-C debug accessory (see mDamLatched).
    const bool visible = mIsUsbDetected && !mDamLatched;

    if (visible && !mUsbVisible) {
        mUsbVisible = true;
        LOG_DEBUG("onUsbDetected 1\n");
        mObserver.notify(&StatusCallback::onUsbDetected, true);
    } else if (!visible && mUsbVisible) {
        // Visibility ended - a physical unplug, or a DAM session that latched
        // mid-cable. Either way mirror a clean disconnect to the system in the
        // usual order: charging off, fault off, then detached.
        if (mPubCharging) {
            mPubCharging = false;
            LOG_DEBUG("onCharging 0\n");
            mObserver.notify(&StatusCallback::onCharging, false);
        }
        if (mPubFault) {
            mPubFault = false;
            LOG_INFO("USB Protection fault cleared (USB no longer visible)\n");
            mObserver.notify(&StatusCallback::onUsbError, false);
        }
        mUsbVisible = false;
        LOG_DEBUG("onUsbDetected 0\n");
        mObserver.notify(&StatusCallback::onUsbDetected, false);
        return;
    }

    if (!mUsbVisible) {
        return;
    }

    // Visible: keep charging / fault mirrored to the system.
    if (mPubCharging != mIsCharging) {
        mPubCharging = mIsCharging;
        LOG_DEBUG("onCharging %d\n", mPubCharging);
        mObserver.notify(&StatusCallback::onCharging, mPubCharging);
    }
    if (mPubFault != mUsbFault) {
        mPubFault = mUsbFault;
        mObserver.notify(&StatusCallback::onUsbError, mPubFault);
    }
}

void Power::usbProtectionHandler()
{
    auto& usbProtection = UsbProtection::GetInstance();

    if (usbProtection.getMode() != UsbProtection::Mode::Active) {
        return;
    }

    if (!mIsUsbDetected) {
        // STUSB is unpowered, can't talk to it. Reset / DAM state cleared
        // in pmicHandler on the disconnect transition.
        return;
    }

    // Drain STUSB4500 alerts (releases PWR_INT_L) and capture fault flags.
    UsbProtection::PowerFaultStatus status{};
    if (!usbProtection.interruptPowerFaultHandler(status)) {
        return;
    }

    const bool lineFault = usbProtection.isUsbFault();
    const bool fault     = status.any() || lineFault;

    // Remember that this cable session reached a clean state at least once.
    if (!fault) {
        mUsbHealthySeen = true;
    }

    if (mUsbFault != fault) {
        mUsbFault = fault;

        if (mUsbFault) {
            LOG_INFO("USB Protection fault: vbus=%d cc=%d disch=%d nx20p=%d\n",
                     status.vbusFault,
                     status.ccFault,
                     status.dischFault,
                     lineFault);

            if (mUsbHealthySeen) {
                // The link worked before this fault, so it is most likely
                // a transient glitch. A NX20P0407 auto-recovery restores
                // the data switches but the USB host has already dropped
                // enumeration. Soft-reset STUSB4500: its VBUS_EN_SNK goes
                // Hi-Z, VBUS to the system drops, and PMIC sees a clean
                // disconnect/reconnect cycle that makes the host
                // re-enumerate. If the fault cause persists, the chip
                // re-attaches into a fault-at-start state (see below) and
                // we stop kicking it, breaking any reset loop.
                LOG_INFO("Recoverable fault, resetting STUSB PD negotiation\n");
                usbProtection.resetPdNegotiation();
            } else {
                // Fault present from the very start of the session: most
                // likely a permanent condition (bad cable, standing short
                // to VBUS). Resetting would only churn, so leave it for
                // the user to unplug.
                LOG_INFO("Fault present at attach, please unplug the cable\n");
            }
        } else {
            LOG_INFO("USB Protection fault cleared\n");
        }
    }

    // DAM detection. The STUSB classifies a Type-C debug accessory as
    // DBG_ATT; the first such report latches the session as DAM so USB stays
    // hidden from the system until unplug (see mDamLatched / publishUsbState).
    // Gated by UNA_DAM_HIDE_USB so a production build can keep USB visible.
#if UNA_DAM_HIDE_USB
    if (usbProtection.isDAM()) {
        mDamLatched = true;
    }
#endif

    // DAM line control is fully automatic here, no upper-layer action
    // required. A fault forces the DAM data path off; otherwise the path
    // tracks the chip-reported DAM state. onUsbDam reports the transition to
    // observers and stays truthful even while DAM hides USB from the system.
    const bool wantDAM = !mUsbFault && usbProtection.isDAM();
    if (mUsbDAM != wantDAM) {
        mUsbDAM = wantDAM;
        usbProtection.enableDAMLines(mUsbDAM);
        // Notify observers before emitting this Kernel-prefixed line: an
        // onUsbDam observer may switch kernel logging on/off by DAM state, so
        // logging after the notify makes this line follow the same rule
        // (suppressed on assert, shown on deassert).
        mObserver.notify(&StatusCallback::onUsbDam, mUsbDAM);
        LOG_INFO("USB DAM %s\n", mUsbDAM ? "asserted" : "deasserted");
    }

    // Reconcile the system-facing view: a freshly latched DAM session replays
    // a clean disconnect here, and fault transitions (while visible) are
    // forwarded to onUsbError.
    publishUsbState();
}

Power::Power()
{
    mCmdQueue.init(LOG_MODULE_PRX);
    mLowBattTimer.init(LOG_MODULE_PRX, this, &Power::lowBattTimHandler,    false, nullptr);
    mFuelGaugeTimer.init(LOG_MODULE_PRX, this, &Power::fuelGaugeTimHandler, true,  nullptr);
}

void Power::thread()
{
    // Make sure that components are initialized
    FuelGauge::GetInstance().init();

    Pmic& pmic = Pmic::GetInstance();

    pmic.init();
    pmic.setIrqHandler(this);

    // Register the USB-fault handler once, before pmicHandler() can trigger
    // UsbProtection::onUsbConnected() and arm the EXTI line.
    UsbProtection::GetInstance().setUsbFaultIrqHandler(this);

    mFuelGaugeTimer.start(skFuelGaugeServicePeriod);

    LOG_DEBUG("Run\n");

    // Get current state. pmicHandler() runs USB-detect logic and itself
    // calls usbProtectionHandler() on a connect transition, so the
    // initial drain on cold-boot-with-USB is covered too.
    pmicHandler();
    fuelGaugeHandler();

    // Release run() only when the state is fully synchronized
    mThread.setInitialized();

    // Register StreamBuffer for automatic interruption
    OS::CancellableGuard guard(&mThread, &mCmdQueue);

    // Main loop
    while (!mThread.shouldStop()) {

        // Wait for command (blocks until available)
        Cmd cmd {};
        mCmdQueue.pop(cmd);

        if (mThread.shouldStop()) {
            LOG_DEBUG("Interrupted\n");
            break;
        }

        LOG_DEBUG("cmd id=%u\n", cmd.id);

        switch (cmd.id) {
            case Cmd::Id::IRQ_PWR_LINE: {
                hIrqPwrLine();
            } break;

            case Cmd::Id::IRQ_USB_LINE: {
                hIrqUsbLine();
            } break;

            case Cmd::Id::POWER_OFF: {
                hPowerOff();
            } break;

            case Cmd::Id::REBOOT: {
                hReboot();
            } break;

            case Cmd::Id::FUELGAUGE_POLL: {
                hFuelGaugePoll();
            } break;

            case Cmd::Id::POWER_LOW_BATTERY_TIMEOUT: {
                hLowBatteryTimeout();
            } break;

            case Cmd::Id::NONE:
            default:
                break;
        }
    }

    Pmic::GetInstance().setIrqHandler(nullptr);
    UsbProtection::GetInstance().setUsbFaultIrqHandler(nullptr);
    UsbProtection::GetInstance().onUsbDisconnected();

    mLowBattTimer.stop();
    mFuelGaugeTimer.stop();

    LOG_DEBUG("Stop\n");
}

bool Power::sendToQueue(const Cmd& cmd, uint32_t timeout)
{
    if (!mCmdQueue.push(cmd, timeout)) {
        LOG_ERROR("Failed to send cmd id=%u to the queue. timeout %u ms\n", cmd.id, timeout);
        return false;
    }

    return true;
}

void Power::hIrqPwrLine()
{
    auto& pmic = Pmic::GetInstance();

    constexpr uint8_t kMaxAttempts        = 3;
    constexpr uint32_t kInterAttemptDelay = 20;   // ms

    // Release the coalescing flag BEFORE reading the chip. Any IRQ that
    // arrives from now on enqueues exactly one follow-up command, so we
    // never miss an edge that occurred during processing.
    mPwrLineDirty.store(false, std::memory_order_release);

    // PWR_INT_L is wired-OR of PMIC INTB and STUSB4500 ALERT. Service PMIC
    // first (it owns the USB-detect state and may have triggered the IRQ
    // on its own), then drain STUSB alerts so it releases the line.
    //
    // STUSB die-out is handled at the I2C layer by I2cRtos::waitBusFree(),
    // so no extra ms-level delay is needed here.
    for (uint8_t attempt = 0; attempt < kMaxAttempts; ++attempt) {
        if (attempt > 0) {
            OS::Delay(kInterAttemptDelay);
        }

        pmicHandler();

        if (!pmic.isIrqAsserted()) {
            return;
        }

        if (mIsUsbDetected) {
            usbProtectionHandler();
        } else {
            // PMIC reports no USB, yet the line is still asserted. STUSB
            // can still be alive on connector VDD and holding ALERT due to
            // a standing fault (e.g. CC OVP keeps VBUS_EN_SNK Hi-Z, so PMIC
            // sees no VBUS). Retry masking its alerts to release the line.
            UsbProtection::GetInstance().quenchStusbAlerts();
        }

        if (!pmic.isIrqAsserted()) {
            return;
        }
    }

    LOG_ERROR("failed to handle PWR_LINE interrupt\n");
}

void Power::hIrqUsbLine()
{
    // Release coalescing flag (same pattern as hIrqPwrLine).
    mUsbLineDirty.store(false, std::memory_order_release);

    // NX20P0407 FAULT pulse was captured by UsbProtection::extiHandler
    // (latched in mFaultLatched). Route through usbProtectionHandler to
    // also pick up any STUSB alerts that may have fired in parallel,
    // and let isUsbFault() consume the latch.
    usbProtectionHandler();
}

void Power::hPowerOff()
{
    LOG_DEBUG("Power Off\n");
    mObserver.notify(&StatusCallback::onPowerOff);
    cutPower();
}

void Power::cutPower()
{
    // Waiting for the user to release the button
    Driver::SwTimer t(100);
    while (!t.expired()) {
        OS::Delay(10);
        if (!Driver::Gpio::GetInstance(Driver::Gpio::Pin::PWR_ON_1V8_L).get()) {
            t.reset();
        }
    }

    // Save flag to use long press for power on
    Driver::Rtc::GetInstance().writeBackupReg(RTC_BRK_REG_POWER_OFF_FLAG, 1);

    // Flush the system log to flash and close it cleanly before power is cut.
    if (Component::SystemLogger::isStarted()) {
        Component::SystemLogger::GetInstance().stop();
    }

    Pmic::GetInstance().powerOff();

    while(true) {
        OS::Delay(10);
        LOG_ERROR("Still alive!\n");
        Pmic::GetInstance().powerOff();
    }
}

void Power::hReboot()
{
    LOG_DEBUG("Reboot\n");
    mObserver.notify(&StatusCallback::onPowerOff);

    // As at power-off: sync and close the system log first. After a USB drive
    // session it has just opened a new file, and a reset before its first
    // sync leaves that file's cluster allocated with no owner.
    if (Component::SystemLogger::isStarted()) {
        Component::SystemLogger::GetInstance().stop();
    }

    OS::Delay(10);

    Driver::System::Reset();
}

void Power::hFuelGaugePoll()
{
    // Release coalescing flag (same pattern as hIrqPwrLine).
    mFuelGaugePollDirty.store(false, std::memory_order_release);

    fuelGaugeHandler();
}

void Power::hLowBatteryTimeout()
{
    LOG_DEBUG("Low Battery Timeout\n");
    hPowerOff();    // just power off
}
