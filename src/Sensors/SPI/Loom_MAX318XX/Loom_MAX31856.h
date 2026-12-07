#pragma once

#include "Loom_WarningGuards.h"

LOOM_EXTERNAL_INCLUDE_BEGIN
#include <Adafruit_MAX31856.h>
LOOM_EXTERNAL_INCLUDE_END

#include "Loom_Manager.h"
#include "Module.h"

/**
 * Class for managing the MAX31856 NOT TO BE CONFUSED WITH THE MAX31865
 *
 * @author Will Richards
 */
class Loom_MAX31856 : public Module {
  protected:
    void power_up() override;
    void power_down() override {};

  public:
    void initialize() override;
    void measure() override;
    void package() override;

    /**
     * Construct a new sensor class
     * @param man Reference to the manager
     * @param chip_select What pin SPI pin to use
     * @param num_samples The number of samples to collect and average
     * @param mosi
     * @param miso
     * @param sclk
     */
    Loom_MAX31856(Manager &man, int chip_select = 10, int samples = 1, int mosi = -1, int miso = -1,
                  int sclk = -1, max31856_thermocoupletype_t thermocoupleType = MAX31856_TCTYPE_K,
                  max31856_noise_filter_t noiseFilter = MAX31856_NOISE_FILTER_60HZ);
    ~Loom_MAX31856() override { delete maxthermo; }

    Loom_MAX31856(const Loom_MAX31856 &) = delete;
    Loom_MAX31856 &operator=(const Loom_MAX31856 &) = delete;

    /**
     * Get the recorded temperature
     */
    float getTemperature() { return temperature; };

  private:
    Manager *manInst; // Instance of the manager

    Adafruit_MAX31856 *maxthermo = nullptr; // Hardware- or software-SPI driver
    int num_samples;                        // Number of samples to take and average
    max31856_thermocoupletype_t thermocoupleType;
    max31856_noise_filter_t noiseFilter;

    float temperature = 0; // Temperature that will be packaged
};
