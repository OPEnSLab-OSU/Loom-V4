#pragma once

#include "Loom_WarningGuards.h"

LOOM_EXTERNAL_INCLUDE_BEGIN
#include <Adafruit_SHT31.h>
LOOM_EXTERNAL_INCLUDE_END

#include "../I2CDevice.h"
#include "Loom_Manager.h"

/**
 *  SHT31 Temperature and Humidity Sensor
 *
 *  @author Will Richards
 */
class Loom_SHT31 : public I2CDevice {
  protected:
    // Manager controlled functions
    void measure() override;
    void initialize() override;
    void power_up() override {
        if (heaterEnabled) {
            heaterApplied = false;
        }
    };
    void power_down() override {};
    void package() override;

  public:
    /**
     * Constructs a new SHT31 sensor
     * @param man Reference to the manager that is used to universally package all data
     * @param address I2C address that is assigned to the sensor
     */
    Loom_SHT31(Manager &man, int address = 0x44, bool useMux = false);

    // Single-shot conversion quality: 0 = low, 1 = medium, 2 = high (default).
    bool setRepeatability(uint8_t repeatability);
    // Applied on the sensor's next measurement, after its mux port is selected.
    // The heater changes the local temperature and humidity reported by the chip.
    void setHeaterEnabled(bool enabled) { heaterEnabled = enabled; };

    /**
     * Get the humidity reading
     */
    float getHumidity() { return sensorData[1]; };

    /**
     * Get the temperature reading
     */
    float getTemperature() { return sensorData[0]; };

  private:
    Manager *manInst;   // Instance of the manager
    Adafruit_SHT31 sht; // Sensor probe and startup reset

    bool writeCommand(uint16_t command);
    bool readSample(float &temperature, float &humidity);
    uint8_t repeatability = 2;
    bool heaterEnabled = false;
    bool heaterApplied = false;

    int i2c_address; // I2C address of the device

    float sensorData[2] = {0, 0}; // Array of size 2 to hold the temp and humidity data
};
