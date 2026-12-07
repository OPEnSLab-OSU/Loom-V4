#include "Loom_SHT31.h"
#include "Logger.h"

namespace {
uint8_t measurementCrc(const uint8_t *bytes) {
    uint8_t crc = 0xFF;
    for (uint8_t i = 0; i < 2; ++i) {
        crc ^= bytes[i];
        for (uint8_t bit = 0; bit < 8; ++bit) {
            crc = static_cast<uint8_t>((crc & 0x80U) ? ((crc << 1U) ^ 0x31U) : (crc << 1U));
        }
    }
    return crc;
}
}

////////////////////////////////////////////////////////////////////////////////////////////////////
Loom_SHT31::Loom_SHT31(Manager &man, int address, bool useMux)
    : I2CDevice("SHT31"), manInst(&man), i2c_address(address) {
    module_address = address;

    // Register the module with the manager
    if (!useMux) {
        manInst->registerModule(this);
    }
}
////////////////////////////////////////////////////////////////////////////////////////////////////

////////////////////////////////////////////////////////////////////////////////////////////////////
void Loom_SHT31::initialize() {
    FUNCTION_START(this);
    if (i2c_address < 0 || i2c_address > 0x7F || !sht.begin(static_cast<uint8_t>(i2c_address))) {
        ERROR(F("Failed to initialize SHT31! Check connections and try again..."));
        moduleInitialized = false;
    } else {
        LOG(F("Successfully initialized SHT31!"));
        moduleInitialized = true;
        needsReinit = false;
        heaterApplied = false; // begin() resets the chip and turns the heater off.
    }
    FUNCTION_END;
}
////////////////////////////////////////////////////////////////////////////////////////////////////

////////////////////////////////////////////////////////////////////////////////////////////////////
void Loom_SHT31::measure() {
    FUNCTION_START(this);
    // Get the current connection status
    bool connectionStatus = checkDeviceConnection();

    // If we are connected and we need to reinit
    if (connectionStatus && needsReinit) {
        initialize();
    }

    // If we are not connected
    else if (!connectionStatus) {
        ERROR(F("No acknowledge received from the device"));
        return;
    }
    if (!moduleInitialized) {
        return;
    }
    if (heaterEnabled != heaterApplied) {
        if (!writeCommand(heaterEnabled ? SHT31_HEATEREN : SHT31_HEATERDIS)) {
            WARNING(F("Failed to configure the SHT31 heater."));
            return;
        }
        heaterApplied = heaterEnabled;
    }
    float temp, humid;
    if (readSample(temp, humid)) {
        sensorData[0] = temp;
        sensorData[1] = humid;
    } else {
        WARNING(F("Collected information was invalid, the previous collected data will be "
                  "published again."));
    }
    FUNCTION_END;
}
////////////////////////////////////////////////////////////////////////////////////////////////////

bool Loom_SHT31::setRepeatability(uint8_t quality) {
    if (quality > 2) {
        return false;
    }
    repeatability = quality;
    return true;
}

bool Loom_SHT31::writeCommand(uint16_t command) {
    Wire.beginTransmission(static_cast<uint8_t>(i2c_address));
    const bool queued = Wire.write(static_cast<uint8_t>(command >> 8U)) == 1 &&
                        Wire.write(static_cast<uint8_t>(command)) == 1;
    return Wire.endTransmission() == 0 && queued;
}

bool Loom_SHT31::readSample(float &temperature, float &humidity) {
    // SHT3x-DIS Tables 4, 5 and 9. Select non-stretching commands and wait
    // beyond the maximum conversion time even at the lower supply voltage.
    constexpr uint16_t commands[] = {SHT31_MEAS_LOWREP, SHT31_MEAS_MEDREP, SHT31_MEAS_HIGHREP};
    constexpr uint8_t durationMs[] = {5, 7, 16};
    if (!writeCommand(commands[repeatability])) {
        return false;
    }
    delay(durationMs[repeatability]);
    uint8_t response[6];
    if (Wire.requestFrom(static_cast<uint8_t>(i2c_address), static_cast<uint8_t>(sizeof response))
        != sizeof response) {
        return false;
    }
    for (uint8_t &byteValue : response) {
        const int value = Wire.read();
        if (value < 0) {
            return false;
        }
        byteValue = static_cast<uint8_t>(value);
    }
    if (measurementCrc(response) != response[2] || measurementCrc(response + 3) != response[5]) {
        return false;
    }
    const uint16_t rawTemperature = (static_cast<uint16_t>(response[0]) << 8U) | response[1];
    const uint16_t rawHumidity = (static_cast<uint16_t>(response[3]) << 8U) | response[4];
    temperature = -45.0f + 175.0f * rawTemperature / 65535.0f;
    humidity = 100.0f * rawHumidity / 65535.0f;
    return true;
}

////////////////////////////////////////////////////////////////////////////////////////////////////
void Loom_SHT31::package() {
    FUNCTION_START(this);
    if (moduleInitialized) {
        JsonObject json = manInst->get_data_object(getModuleName());
        json["Temperature_C"] = sensorData[0];
        json["Humidity_%RH"] = sensorData[1];
    }
    FUNCTION_END;
}
////////////////////////////////////////////////////////////////////////////////////////////////////
