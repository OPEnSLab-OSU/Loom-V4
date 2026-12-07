#include <TinyGsmClientSaraR5.h>

#include "Loom_LTE_SaraR5Data.h"
#include "Loom_LTE_TinyGsmAdapter.h"
#include "Logger.h"

class SaraR5Adapter : public Loom_LTE_TinyGsmAdapter<TinyGsmSaraR5, TinyGsmSaraR5::GsmClientSaraR5> {
public:
    explicit SaraR5Adapter(Stream &stream) : Loom_LTE_TinyGsmAdapter(stream) {}

    bool prepareRegistration(const char *apn) override {
        return loomSaraR5QuotedValue(apn, 99, true) && prepareIPv4(apn);
    }

    bool gprsConnect(const char *apn, const char *user, const char *pass) override {
        const char *failed = loomSaraR5OpenData(modem, apn, user, pass);
        if (failed) {
            ERRORF("SARA-R5 data setup failed at: %s", failed);
            return false;
        }
        return modem.localIP() != IPAddress(0, 0, 0, 0);
    }

    bool poweroff() override {
        modem.sendAT(GF("+CPWROFF"));
        return modem.waitResponse(3000L) == 1;
    }
};

Loom_LTE_Modem *createSaraR5LteModem(Stream &stream) { return new SaraR5Adapter(stream); }
