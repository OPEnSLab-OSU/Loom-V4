#include <TinyGsmClientSIM7080.h>
#include <Adafruit_SleepyDog.h>
#include <cmath>
#include <cstdlib>
#include <cstring>

#include "Loom_LTE_TinyGsmAdapter.h"

namespace {
// Read only the documented run state, fix state, UTC and coordinates prefix.
bool parseLocation(const char* response, double& latitude, double& longitude) {
    constexpr char prefix[] = "+CGNSINF:";
    const char* fields = std::strstr(response, prefix);
    if (!fields) return false;
    fields += sizeof(prefix) - 1;
    while (*fields == ' ') ++fields;
    if (std::strncmp(fields, "1,1,", 4) != 0) return false;

    const char* utc = fields + 4;
    const char* next = std::strchr(utc, ',');
    if (!next || next == utc) return false;

    const char* value = next + 1;
    char* end;
    const double lat = std::strtod(value, &end);
    if (end == value || *end != ',' || !std::isfinite(lat) || lat < -90.0 || lat > 90.0) return false;

    value = end + 1;
    const double lon = std::strtod(value, &end);
    if (end == value || *end != ',' || !std::isfinite(lon) || lon < -180.0 || lon > 180.0) return false;

    latitude = lat;
    longitude = lon;
    return true;
}
} // namespace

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

    bool readLogLocation(double& latitude, double& longitude) override {
        if (!modem.testAT(1000) || !modem.enableGPS()) return false;

        constexpr uint32_t fixWindowMs = 45000;
        const uint32_t started = millis();
        bool fixed = false;
        while (millis() - started < fixWindowMs) {
            Watchdog.reset();
            // Use TinyGSM's AT response handler with short timeouts for the SD logger.
            modem.sendAT(GF("+CGNSINF"));
            String response;
            if (modem.waitResponse(2000UL, response) != 1) break;
            fixed = parseLocation(response.c_str(), latitude, longitude);
            if (fixed) break;
            delay(1000);
        }
        modem.disableGPS();
        return fixed;
    }

    bool poweroff() override {
        modem.sendAT(GF("+CPOWD=1"));
        return modem.waitResponse(10000UL, GF("NORMAL POWER DOWN")) == 1;
    }
};

Loom_LTE_Modem *createSim7090LteModem(Stream &stream) { return new Sim7090Adapter(stream); }
