/**
 ******************************************************************************
 * @file    BodySubSensorHrv.hpp
 * @brief   Heart-rate-variability sub-sensor (HEART_RATE_VARIABILITY).
 *
 *          While it is active the Body sensor runs the optical sensor in its
 *          HRV profile (unless heart rate is also wanted, which wins). One
 *          sample is published per finished window, every 3 min while held.
 ******************************************************************************
 */

#ifndef BODY_SUB_SENSOR_HRV_HPP
#define BODY_SUB_SENSOR_HRV_HPP

#include "SensorLayer/Core/ISubSensor.hpp"
#include "SensorLayer/Core/ISensor.hpp"
#include "Hrv/RrStats.hpp"
#include "OS.hpp"

#include <cstdint>

namespace Sensor
{

class BodySubSensorHrv : public Sensor::ISubSensor,
                         public Interface::ISensor
{
public:
    BodySubSensorHrv(Sensor::ISensorDriverCtrl& ctrl);
    ~BodySubSensorHrv() override = default;

    // ISubSensor
    Sensor::Driver& getDriver()                override;
    bool            isActive()                 override;
    float           start(float period)        override;
    void            stop()                     override;
    const char*     getDescription()           override;
    void            newConnection()            override;

    // ISensor
    void sensorRefresh() override;

    /// A window ended. Called from the optical sensor's thread; the sample
    /// is published from the sensor layer's thread.
    void setWindow(const Hrv::RrWindowStats& stats);

private:
    struct WindowEvent {
        Hrv::RrWindowStats stats;
        uint32_t           timestamp;
    };

    void publishData(const WindowEvent& event);

    Sensor::Driver            mDriver;
    OS::Queue<WindowEvent, 2> mQueue;
    bool                      mActive = false;
};

} // namespace Sensor

#endif // BODY_SUB_SENSOR_HRV_HPP
