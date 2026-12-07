#include <assert.h>
#include <cmath>
#include "../../src/Sensors/I2C/Loom_SHT31/Loom_SHT31.cpp"

FakeWire Wire;
uint32_t now = 0;
void delay(uint32_t ms) { now += ms; }

class Sensor : public Loom_SHT31 {
  public:
    using Loom_SHT31::Loom_SHT31;
    using Loom_SHT31::initialize;
    using Loom_SHT31::measure;
    using Loom_SHT31::power_up;
};

int main() {
    Manager manager;
    Sensor sensor(manager);
    sensor.initialize();
    // Published SHT3x-DIS CRC example, with two independently checked words.
    Wire.response = {0xBE, 0xEF, 0x92, 0xBE, 0xEF, 0x92};
    sensor.measure();
    assert(now == 16 && Wire.commands == std::vector<uint16_t>{SHT31_MEAS_HIGHREP});
    const float temp = sensor.getTemperature();
    const float humidity = sensor.getHumidity();
    assert(std::abs(temp - 85.523f) < 0.01f && std::abs(humidity - 74.584f) < 0.01f);

    assert(sensor.setRepeatability(0));
    assert(!sensor.setRepeatability(3));
    sensor.setHeaterEnabled(true);
    Wire.commands.clear();
    sensor.measure();
    assert(now == 21);
    assert((Wire.commands == std::vector<uint16_t>{SHT31_HEATEREN, SHT31_MEAS_LOWREP}));
    sensor.power_up();
    Wire.commands.clear();
    sensor.measure();
    assert(Wire.commands.front() == SHT31_HEATEREN);
    Wire.response[2] = 0;
    sensor.setHeaterEnabled(false);
    assert(sensor.setRepeatability(1));
    Wire.commands.clear();
    sensor.measure();
    assert(now == 33);
    assert((Wire.commands == std::vector<uint16_t>{SHT31_HEATERDIS, SHT31_MEAS_MEDREP}));
    assert(sensor.getTemperature() == temp && sensor.getHumidity() == humidity);
}
