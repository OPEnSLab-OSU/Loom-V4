#include <TinyGsmClientSIM7080.h>

#include "Loom_LTE_TinyGsmAdapter.h"

// TinyGSM shares the SIM7080 driver with SIM7070 and SIM7090.
class Sim7090Adapter : public Loom_LTE_TinyGsmAdapter<TinyGsmSim7080,
                                                      TinyGsmSim7080::GsmClientSim7080> {
public:
    explicit Sim7090Adapter(Stream &stream) : Loom_LTE_TinyGsmAdapter(stream) {}

    bool init() override {
        if (!modem.init()) return false;
        // The Feather uses a two-wire UART with no RTS/CTS.
        modem.sendAT(GF("+IFC=0,0"));
        return modem.waitResponse() == 1;
    }

    bool prepareRegistration(const char *apn) override { return prepareIPv4(apn); }

    bool gprsConnect(const char *apn, const char *user, const char *pass) override {
        // A TinyGSM match for DEACTIVE can be nonzero. Check real data attachment.
        return modem.gprsConnect(apn, user, pass) && modem.isGprsConnected();
    }

    bool poweroff() override {
        modem.sendAT(GF("+CPOWD=1"));
        return modem.waitResponse(10000UL, GF("NORMAL POWER DOWN")) == 1;
    }
};

Loom_LTE_Modem *createSim7090LteModem(Stream &stream) { return new Sim7090Adapter(stream); }
