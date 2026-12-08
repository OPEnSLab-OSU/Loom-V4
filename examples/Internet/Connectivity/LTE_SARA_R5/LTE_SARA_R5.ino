// Minimal LTE connection check for the OPEnS Jolteon SARA-R5.
#define LOOM_LTE_MODEM LTE_MODEM::SARA_R5

#include <Loom_Manager.h>
#include <Internet/Connectivity/Loom_LTE/Loom_LTE.h>

constexpr char APN[] = "your-apn";
constexpr char APN_USER[] = "";
constexpr char APN_PASSWORD[] = "";
constexpr uint8_t LTE_SUPPLY_ENABLE_PIN = 6;

Manager manager("SaraR5", 1);
Loom_LTE lte(manager, APN, APN_USER, APN_PASSWORD, A5, OPENS, -1, LOOM_LTE_MODEM);

void setup() {
    manager.beginSerial();

    // Enable the Jolteon modem supply before Loom pulses PWR_ON on A5.
    digitalWrite(LTE_SUPPLY_ENABLE_PIN, HIGH);
    pinMode(LTE_SUPPLY_ENABLE_PIN, OUTPUT);
    digitalWrite(LTE_SUPPLY_ENABLE_PIN, HIGH);
    delay(1000);

    manager.initialize();
}

void loop() {
    lte.verifyConnection();
    manager.pause(5000);
}
