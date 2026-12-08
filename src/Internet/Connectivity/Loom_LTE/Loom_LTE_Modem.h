#pragma once

#include <Arduino.h>
#include <Client.h>

enum class LTE_MODEM { SARA_R4, SARA_R5, SIM7090 };

// Keep TinyGSM's concrete modem types in separate translation units.
class Loom_LTE_Modem {
public:
    virtual ~Loom_LTE_Modem() = default;
    virtual bool testAT(uint32_t timeoutMs) = 0;
    virtual bool init() = 0;
    virtual bool restart() = 0;
    virtual bool poweroff() = 0;
    virtual String getModemName() = 0;
    virtual int16_t getSignalQuality() = 0;
    virtual IPAddress localIP() = 0;
    virtual bool prepareRegistration(const char *) { return true; }
    virtual bool waitForNetwork() = 0;
    virtual bool isNetworkConnected() = 0;
    virtual bool isGprsConnected() = 0;
    virtual bool gprsConnect(const char *apn, const char *user, const char *pass) = 0;
    virtual bool gprsDisconnect() = 0;
    virtual bool getNetworkTime(int *year, int *month, int *day, int *hour, int *minute,
                                int *second, float *timezone) = 0;
    virtual bool readLogLocation(double&, double&) { return false; }
    virtual Client *getClient() = 0;
};

Loom_LTE_Modem *createLteModem(LTE_MODEM type, Stream &stream);
