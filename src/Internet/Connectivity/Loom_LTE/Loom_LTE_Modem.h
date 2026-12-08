#pragma once

#include "Loom_WarningGuards.h"

LOOM_EXTERNAL_INCLUDE_BEGIN
#include <Arduino.h>
#include <Client.h>
LOOM_EXTERNAL_INCLUDE_END

enum class LTE_MODEM { SARA_R4, SARA_R5, SIM7090 };

namespace loomGnss { struct Fix; }

/**
 * Small runtime interface over TinyGSM's separate modem types.
 * Keeping the concrete drivers behind this interface lets an Arduino sketch
 * select its modem in the Loom_LTE constructor without global build flags.
 */
class Loom_LTE_Modem {
  public:
    virtual ~Loom_LTE_Modem() = default;

    virtual bool testAT(uint32_t timeoutMs) = 0;
    virtual bool init() = 0;
    virtual void sendAT(const __FlashStringHelper *command) = 0;
    virtual void setPdpContext(const char *apn) = 0;
    virtual int8_t waitResponse(uint32_t timeoutMs) = 0;

    virtual int16_t getSignalQuality() = 0;
    virtual IPAddress localIP() = 0;
    virtual bool isGprsConnected() = 0;
    virtual void poweroff() = 0;
    // Keep the existing adapter method for custom drivers. Legacy void adapters can perform
    // shutdown, but cannot report its acknowledgment; retain an uncertain state in that case.
    virtual bool poweroffChecked() {
        poweroff();
        return false;
    }
    virtual int getSimStatus() = 0;
    virtual int getRegistrationStatus() = 0;
    virtual bool waitForNetwork(uint32_t timeoutMs) = 0;
    virtual bool isNetworkConnected() = 0;
    virtual bool gprsDisconnect() = 0;
    virtual bool gprsConnect(const char *apn, const char *user, const char *pass) = 0;
    virtual bool getNetworkTime(int *year, int *month, int *day, int *hour, int *minute,
                                int *second, float *timezone) = 0;
    virtual Client *getClient() = 0;
    virtual bool startGNSS() { return false; }
    virtual bool stopGNSS() { return false; }
    virtual bool getGNSSPower(bool &) { return false; }
    virtual bool readGNSS(loomGnss::Fix &) { return false; }
};

Loom_LTE_Modem *createLteModem(LTE_MODEM type, Stream &stream);
inline Loom_LTE_Modem *createLteModem(bool saraR5, Stream &stream) {
    return createLteModem(saraR5 ? LTE_MODEM::SARA_R5 : LTE_MODEM::SARA_R4, stream);
}
