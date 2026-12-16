// The Local Time Information characteristic (0x2A0F), as the phone writes and
// reads it: the offset in 15-minute steps, and the observer's in seconds.

#include "Services/CurrentTimeService.hpp"

#include <gtest/gtest.h>

#include <vector>

namespace
{

class FakeBle : public Interface::IBle {
public:
    Ble::CharacteristicHandle localTime = nullptr;
    Interface::IBle::CharacteristicCallback* callback = nullptr;
    std::vector<uint8_t> value;

    Ble::ServiceHandle addService(const Ble::UUID&) override { return &mService; }
    bool delService(Ble::ServiceHandle) override { return true; }
    Ble::CharacteristicHandle addCharacteristic(Ble::ServiceHandle, const Ble::UUID& uuid,
                                                uint16_t, uint8_t) override
    {
        void* handle = &mChars[mCount++];
        if (uuid.get16() == 0x2A0F) {
            localTime = handle;
        }
        return handle;
    }
    bool delCharacteristic(Ble::CharacteristicHandle) override { return true; }
    bool setCharacteristicValue(Ble::CharacteristicHandle, const uint8_t* data, uint8_t len) override
    {
        value.assign(data, data + len);
        return true;
    }
    void attachCharacteristicCallback(Ble::CharacteristicHandle handle,
                                      Interface::IBle::CharacteristicCallback* cb) override
    {
        if (handle == localTime) {
            callback = cb;
        }
    }

    bool init() override { return true; }
    bool deinit() override { return true; }
    bool enable() override { return true; }
    bool disable() override { return true; }
    bool isEnabled() override { return true; }
    bool isAlive() override { return true; }
    void setName(const char*) override {}
    Ble::ServiceHandle getServiceByUUID(const Ble::UUID&) override { return nullptr; }
    Ble::UUID getServiceUUID(Ble::ServiceHandle) override { return {}; }
    Ble::CharacteristicHandle getCharacteristicByUUID(Ble::ServiceHandle, const Ble::UUID&) override
    {
        return nullptr;
    }
    Ble::UUID getCharacteristicUUID(Ble::CharacteristicHandle) override { return {}; }
    uint32_t getMaxCharacteristicLen() override { return 20; }
    void attachStatusCallback(Interface::IBle::StatusCallback*) override {}
    void detachStatusCallback(Interface::IBle::StatusCallback*) override {}
    bool pair() override { return true; }
    bool unpair() override { return true; }
    bool isBonded() override { return true; }
    uint8_t getBondedCount() override { return 1; }
    bool startAdvertising() override { return true; }
    bool stopAdvertising() override { return true; }
    bool isAdvertise() override { return false; }
    bool disconnect() override { return true; }
    bool isConnected() override { return true; }
    bool isTransferQuiet(uint32_t) const override { return true; }

private:
    int mService = 0;
    int mChars[4] {};
    int mCount = 0;
};

class Observer : public Ble::CurrentTimeService::Callback {
public:
    int writes = 0;
    int tz = 0;
    int dst = 0;

    void onWriteTimeZoneDST(int newTz, int newDst) override
    {
        writes++;
        tz = newTz;
        dst = newDst;
    }
    void onReadTimeZoneDST(int& outTz, int& outDst) override
    {
        outTz = tz;
        outDst = dst;
    }
};

class CurrentTimeServiceTest : public ::testing::Test {
protected:
    FakeBle ble;
    Observer observer;
    Ble::CurrentTimeService service { ble, &observer, true };

    void write(int tzSteps, uint8_t dstSteps)
    {
        const uint8_t data[2] = { static_cast<uint8_t>(tzSteps), dstSteps };
        ble.callback->onWrite(ble.localTime, data, sizeof(data));
    }
};

} // namespace

TEST_F(CurrentTimeServiceTest, EveryOffsetReachesTheObserver)
{
    for (int steps = -48; steps <= 56; steps++) {
        observer.writes = 0;
        write(steps, 0);
        EXPECT_EQ(observer.writes, 1);
        EXPECT_EQ(observer.tz, steps * 15 * 60);
    }
}

// Sydney in summer: UTC+11:00, one hour of it DST.
TEST_F(CurrentTimeServiceTest, SydneyDaylightTime)
{
    write(44, 4);
    EXPECT_EQ(observer.tz, 11 * 3600);
    EXPECT_EQ(observer.dst, 3600);
}

TEST_F(CurrentTimeServiceTest, EveryOffsetReadsBackAsWritten)
{
    for (int steps = -48; steps <= 56; steps++) {
        observer.tz = steps * 15 * 60;
        ble.callback->onRead(ble.localTime);
        ASSERT_EQ(ble.value.size(), 2u);
        EXPECT_EQ(static_cast<int8_t>(ble.value[0]), steps);
    }
}

TEST_F(CurrentTimeServiceTest, OffsetOutsideTheRangeIsIgnored)
{
    write(57, 0);
    write(-49, 0);
    write(-128, 0);     // Unknown time zone
    EXPECT_EQ(observer.writes, 0);
}
