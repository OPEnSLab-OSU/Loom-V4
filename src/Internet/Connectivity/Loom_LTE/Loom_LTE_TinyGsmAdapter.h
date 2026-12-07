#pragma once

#include "Loom_LTE_Modem.h"

template <typename ModemType, typename ClientType>
class Loom_LTE_TinyGsmAdapter : public Loom_LTE_Modem {
public:
    explicit Loom_LTE_TinyGsmAdapter(Stream &stream) : modem(stream), client(modem) {}

    bool testAT(uint32_t timeoutMs) override { return modem.testAT(timeoutMs); }
    bool init() override { return modem.init(); }
    bool restart() override { return modem.restart(); }
    bool poweroff() override { return modem.poweroff(); }
    String getModemName() override { return modem.getModemName(); }
    int16_t getSignalQuality() override { return modem.getSignalQuality(); }
    IPAddress localIP() override { return modem.localIP(); }
    bool waitForNetwork() override { return modem.waitForNetwork(); }
    bool isNetworkConnected() override { return modem.isNetworkConnected(); }
    bool isGprsConnected() override { return modem.isGprsConnected(); }
    bool gprsConnect(const char *apn, const char *user, const char *pass) override {
        return modem.gprsConnect(apn, user, pass);
    }
    bool gprsDisconnect() override { return modem.gprsDisconnect(); }
    bool getNetworkTime(int *year, int *month, int *day, int *hour, int *minute,
                        int *second, float *timezone) override {
        return modem.getNetworkTime(year, month, day, hour, minute, second, timezone);
    }
    Client *getClient() override { return &client; }

protected:
    bool prepareIPv4(const char *apn) {
        modem.sendAT(GF("+CFUN=1"));
        if (modem.waitResponse(10000L) == 0) return false;
        modem.sendAT(GF("+CGDCONT=1,\"IP\",\""), apn, GF("\""));
        // A live context may reject redefinition. A timeout means the AT
        // transaction has not finished; the data check handles other replies.
        return modem.waitResponse(10000L) != 0;
    }

    ModemType modem;
    ClientType client;
};
