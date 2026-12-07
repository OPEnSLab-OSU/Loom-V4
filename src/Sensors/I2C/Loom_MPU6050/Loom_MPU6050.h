#pragma once

#include "Loom_WarningGuards.h"

#include "../I2CDevice.h"
#include "Loom_Manager.h"

LOOM_EXTERNAL_INCLUDE_BEGIN
#include <MPU6050_tockn.h>
#include <Wire.h>
LOOM_EXTERNAL_INCLUDE_END

/**
 *  MPU6050 Accelerometer / IMU
 *
 *  @author Will Richards
 */
class Loom_MPU6050 : public I2CDevice {
  protected:
    void power_up() override;
    void power_down() override {};

  public:
    Loom_MPU6050(Manager &man, bool useMux = false, const bool autoCalibrate = true,
                 uint8_t lowPassFilter = 0, uint8_t sampleRateDivider = 0);

    void initialize() override;
    void measure() override;
    void package() override;

    /**
     * Manually re-calibrate the gyro
     */
    void calibrate();

  private:
    Manager *manInst; // Instance of the manager
    MPU6050 mpu;      // Instance of the MPU sensor library
    bool autoCali;    // Whether or not to auto calibrate on startup
    uint8_t lowPassFilter;
    uint8_t sampleRateDivider;

    void configureSampling();

    float acc[3] = {};   // Acceleration of the gyroscope
    float rate[3] = {};  // Rate of rotation in degrees/second
    float angle[3] = {}; // Angle of the gyroscope
};
