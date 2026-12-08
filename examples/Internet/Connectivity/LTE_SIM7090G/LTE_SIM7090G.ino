// Minimal LTE connection check for the MIKROE LTE IoT 14 Click (SIM7090G).
// Power the Click and wait for STAT before starting the Feather sketch.
#define LOOM_LTE_MODEM LTE_MODEM::SIM7090

#include <Loom_Manager.h>
#include <Internet/Connectivity/Loom_LTE/Loom_LTE.h>

constexpr char APN[] = "your-apn";
constexpr char APN_USER[] = "";
constexpr char APN_PASSWORD[] = "";

Manager manager("SIM7090G", 1);
Loom_LTE lte(manager, APN, APN_USER, APN_PASSWORD, -1, SPARKFUN, -1, LOOM_LTE_MODEM);

void setup() {
    manager.beginSerial();
    manager.initialize();
}

void loop() {
    lte.verifyConnection();
    manager.pause(5000);
}
