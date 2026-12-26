/**
 ******************************************************************************
 * @file    BodySubSensorHrv.cpp
 * @brief   Heart-rate-variability sub-sensor
 ******************************************************************************
 */

#define LOG_MODULE_PRX      "Body.Sub.Hrv"
#define LOG_MODULE_LEVEL    LOG_LEVEL_INFO
#include "Logger/Logger.h"

#include "SensorLayer/Sensors/Body/BodySubSensorHrv.hpp"
#include "SensorLayer/Core/SensorManager.hpp"
#include "SDK/SensorLayer/DataParsers/SensorDataParserHeartRateVariability.hpp"

namespace Sensor
{

using Parser = SDK::SensorDataParser::HeartRateVariability;

BodySubSensorHrv::BodySubSensorHrv(Sensor::ISensorDriverCtrl& ctrl)
    : mDriver(*this,
              SDK::Sensor::Type::HEART_RATE_VARIABILITY,
              Parser::getFieldsNumber(),
              ctrl,
              Sensor::Driver::Mode::EVENT_BASED)
{
    mQueue.init(LOG_MODULE_PRX);
}

Sensor::Driver& BodySubSensorHrv::getDriver()
{
    return mDriver;
}

bool BodySubSensorHrv::isActive()
{
    return mActive;
}

float BodySubSensorHrv::start(float period)
{
    LOG_INFO("start\n");
    mActive = true;
    return period;
}

void BodySubSensorHrv::stop()
{
    LOG_INFO("stop\n");
    mActive = false;
}

const char* BodySubSensorHrv::getDescription()
{
    return "Heart rate variability sensor";
}

void BodySubSensorHrv::newConnection()
{
    // Nothing to replay: a window only exists once it has ended.
}

void BodySubSensorHrv::sensorRefresh()
{
    WindowEvent event;
    while (mQueue.pop(event, 0)) {
        publishData(event);
    }
}

void BodySubSensorHrv::setWindow(const Hrv::RrWindowStats& stats)
{
    if (!isActive()) {
        return;
    }
    if (!mQueue.push(WindowEvent{ stats, OS::GetTimeMs() }, 0)) {
        LOG_WARNING("HRV window dropped: queue full\n");
        return;
    }
    Sensor::Manager::getInstance().wake();
}

void BodySubSensorHrv::publishData(const WindowEvent& event)
{
    auto& sample = mDriver.getDataSample();
    sample.setTimestamp(event.timestamp);
    sample.f[Parser::Field::RMSSD]    = static_cast<float>(event.stats.rmssdX10) / 10.0f;
    sample.f[Parser::Field::SDNN]     = static_cast<float>(event.stats.sdnnX10) / 10.0f;
    sample.f[Parser::Field::MEAN_RR]  = static_cast<float>(event.stats.meanRrMs);
    sample.f[Parser::Field::KEPT_PCT] = static_cast<float>(event.stats.keptPct);
    sample.u[Parser::Field::VALID]    = event.stats.valid ? 1u : 0u;
    mDriver.pushDataSample();
}

} // namespace Sensor
