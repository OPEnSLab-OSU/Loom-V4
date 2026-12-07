#pragma once
#include <stdint.h>
#define SHT31_MEAS_HIGHREP 0x2400
#define SHT31_MEAS_MEDREP 0x240B
#define SHT31_MEAS_LOWREP 0x2416
#define SHT31_HEATEREN 0x306D
#define SHT31_HEATERDIS 0x3066

class Adafruit_SHT31 {
  public:
    bool begin(uint8_t) { return true; }
};
