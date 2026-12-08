#pragma once

/*
 * Loom LTE modem selection and board configuration
 *
 * Loom_LTE_Config.h supplies timing and board-control defaults. The modem
 * family itself is stored on each Loom_LTE object, so sketches can select R5
 * directly in Arduino IDE without changing library-wide compiler flags.
 */

#if __has_include("Loom_LTE_Config.h")
#include "Loom_WarningGuards.h"

#include "Loom_LTE_Config.h"
#endif

#if __has_include("arduino_secrets.h")
LOOM_EXTERNAL_INCLUDE_BEGIN
#include "arduino_secrets.h"
LOOM_EXTERNAL_INCLUDE_END
#endif

/*
 * R5 control polarity
 *
 * OPEnS/Jolteon control pins drive MOSFET gates. HIGH at the Feather pin turns
 * the control MOSFET on, which pulls the SARA input LOW. For SARA PWR_ON and
 * RESET_N, that LOW state is the asserted state.
 */
#ifndef LOOM_LTE_R5_OPENS_CONTROL_ACTIVE_HIGH
#define LOOM_LTE_R5_OPENS_CONTROL_ACTIVE_HIGH 1
#endif

/*
 * R5 power timing
 *
 * The OPEnS/Jolteon R5 startup sequence drives A5 HIGH, waits for the configured pulse
 * width, releases A5 LOW, and then waits for the modem OS before sending AT.
 */
#ifndef LOOM_LTE_R5_PWR_PULSE_MS
#define LOOM_LTE_R5_PWR_PULSE_MS 1200UL
#endif

#ifndef LOOM_LTE_R5_RESET_PULSE_MS
#define LOOM_LTE_R5_RESET_PULSE_MS 250UL
#endif

#ifndef LOOM_LTE_R5_BOOT_AT_TIMEOUT_MS
#define LOOM_LTE_R5_BOOT_AT_TIMEOUT_MS 45000UL
#endif

#ifndef LOOM_LTE_R5_POST_PWR_SETTLE_MS
#define LOOM_LTE_R5_POST_PWR_SETTLE_MS 10000UL
#endif

/*
 * R5 UART timing
 *
 * The host UART must open at one baud before it can send the first AT command.
 * Keep the primary baud configurable so board startup does not require editing
 * Loom_LTE.cpp. Normal SARA-R5 bring-up uses 115200.
 */
#ifndef LOOM_LTE_R5_UART_BAUD
#define LOOM_LTE_R5_UART_BAUD 115200UL
#endif

/*
 * R5 boot mode switches
 *
 * The R5 startup sequence sends the A5 power pulse before probing AT.
 * Reset recovery and fallback baud probing are opt-in diagnostics.
 */
#ifndef LOOM_LTE_R5_COMPAT_POWER_FIRST
#define LOOM_LTE_R5_COMPAT_POWER_FIRST 1
#endif

#ifndef LOOM_LTE_R5_EXACT_OPENS_POWER_PATH
#define LOOM_LTE_R5_EXACT_OPENS_POWER_PATH 1
#endif

#ifndef LOOM_LTE_R5_ENABLE_RESET_RECOVERY
#define LOOM_LTE_R5_ENABLE_RESET_RECOVERY 0
#endif

#ifndef LOOM_LTE_R5_SCAN_BAUDS_ON_FAILURE
#define LOOM_LTE_R5_SCAN_BAUDS_ON_FAILURE 0
#endif

/*
 * Optional carrier lock
 *
 * Empty string keeps automatic registration behavior. A numeric operator such
 * as "310410" can be configured for controlled AT&T tests.
 */
#ifndef LOOM_LTE_R5_FORCE_OPERATOR_NUMERIC
#define LOOM_LTE_R5_FORCE_OPERATOR_NUMERIC ""
#endif

#ifndef LOOM_LTE_R5_FORCE_OPERATOR_ACT
#define LOOM_LTE_R5_FORCE_OPERATOR_ACT 7
#endif

/*
 * Optional Hypnos rail control
 *
 * Normal Loom deployments usually let the manager/Hypnos own peripheral rails.
 * LTE-only bench sketches can enable these pins when they need the LTE library
 * to power the 3.3 V and 5 V rails directly.
 */
#ifndef LOOM_LTE_R5_ENABLE_POWER_RAIL_PINS
#define LOOM_LTE_R5_ENABLE_POWER_RAIL_PINS 0
#endif

#ifndef LOOM_LTE_R5_3V3_RAIL_PIN
#define LOOM_LTE_R5_3V3_RAIL_PIN 5
#endif

#ifndef LOOM_LTE_R5_5V_RAIL_PIN
#define LOOM_LTE_R5_5V_RAIL_PIN 6
#endif

#ifndef LOOM_LTE_R5_3V3_RAIL_ON_LEVEL
#define LOOM_LTE_R5_3V3_RAIL_ON_LEVEL LOW
#endif

#ifndef LOOM_LTE_R5_5V_RAIL_ON_LEVEL
#define LOOM_LTE_R5_5V_RAIL_ON_LEVEL HIGH
#endif

#include "../NetworkComponent.h"
#include "Loom_LTE_Modem.h"
#include "Utilities/Loom_SignalQualityCache.h"

class Manager;
class Loom_BatchSD;
namespace loomGnss {
struct Fix;
}

// The LTE modem is connected to the board's hardware Serial1 port.
#define SerialAT Serial1

enum LTE_VERSION { SPARKFUN, OPENS };

// Preserve the old library-wide define as a source-compatible constructor
// default, but runtime selection is preferred for Arduino IDE sketches.
#if defined(LOOM_LTE_USE_SARA_R5)
static constexpr LTE_MODEM LOOM_LTE_DEFAULT_MODEM = LTE_MODEM::SARA_R5;
#else
static constexpr LTE_MODEM LOOM_LTE_DEFAULT_MODEM = LTE_MODEM::SARA_R4;
#endif

/**
 * Loomified control for SARA-R4/R5 and externally powered SIM7090 development boards.
 *
 * The class owns power sequencing, low-level AT readiness checks, cellular
 * registration, APN/PDP activation, socket verification, network diagnostics,
 * and direct UART passthrough for field debugging.
 */
class Loom_LTE : public NetworkComponent {
  protected:
    void measure() override {};

    // An intentionally powered-off modem cannot answer AT. Avoid a blocking query each sample.
    bool isConnected() override {
        return powerMayBeOn && moduleInitialized && modem->isGprsConnected();
    };

  public:
    /**
     * Construct a configured LTE instance from sketch-supplied credentials.
     *
     * @param man Reference to the Loom manager.
     * @param apn Cellular APN. For Hologram this is usually "hologram".
     * @param user APN username, usually empty for Hologram.
     * @param pass APN password, usually empty for Hologram.
     * @param powerPin Board-level pin that controls LTE PWR_ON.
     * @param version Board power-control style.
     * @param resetPin Optional board-level pin that controls LTE RESET_N. Use -1 to leave reset
     * unused.
     * @param modemType Runtime modem family. R4 is the compatibility default.
     * SIM7090 uses an externally powered development board at 115200; power/reset pins
     * are ignored. Use the carrier board's buttons or its own power controller.
     */
    Loom_LTE(Manager &man, const char *apn, const char *user, const char *pass,
             const int powerPin = A5, LTE_VERSION version = SPARKFUN, const int resetPin = -1,
             LTE_MODEM modemType = LOOM_LTE_DEFAULT_MODEM);

    /**
     * Construct an LTE instance whose credentials will be loaded later from
     * SD-card JSON.
     */
    Loom_LTE(Manager &man, LTE_MODEM modemType = LOOM_LTE_DEFAULT_MODEM);

    ~Loom_LTE() override;

    Loom_LTE(const Loom_LTE &) = delete;
    Loom_LTE &operator=(const Loom_LTE &) = delete;

    /**
     * Boot the modem, verify AT/TinyGSM readiness, read modem identity, and
     * open the cellular data session.
     */
    void initialize() override;
    /** Initialize an already powered modem without network registration or GPIO pulses. */
    bool initializeModemOnly(uint32_t timeoutMs = 5000);
    /** Disable automatic cellular attachment for an interactive bench session. */
    void setAutoConnect(bool enabled) { autoConnect = enabled; }
    /** Copy credentials for the next connection; disconnect the previous session first. */
    void setCredentials(const char *apn, const char *user = "", const char *pass = "") {
        copyCredential(apnName, apn, sizeof(apnName));
        copyCredential(apnUsername, user, sizeof(apnUsername));
        copyCredential(apnPassword, pass, sizeof(apnPassword));
    }

    /** Adopt an already AT-responsive modem without pulsing PWR_ON or RESET_N.
     * The caller owns board power sequencing. Also opens/reuses the cellular data session. */
    bool initializeFromAwake();
    /** Shut down an externally awakened modem without booting or connecting it.
     * Uses the normal checked CPWROFF path; call before scheduling a short sleep. */
    bool shutdownForSleep();

    /**
     * Apply board power sequencing and bring the modem to an AT-ready state.
     * Carrier registration and APN/PDP activation are handled by connect().
     */
    void power_up() override;

    /**
     * Request modem power-down when the module is initialized and active. The checked shutdown
     * path tolerates firmware that cuts UART power before sending its final OK, while refusing
     * to remove shared rails when the modem still answers AT.
     */
    void power_down() override;
    bool retryPowerUpWhenUninitialized() const override { return true; }
    bool packageWhenUnavailable() const override { return true; }
    bool canRemovePower() const override { return !powerMayBeOn; }

    // Cached library state for health checkpoints: this does not query the UART or prove
    // carrier/TCP connectivity. AT readiness means the last modem initialization succeeded.
    enum class PowerStatus : uint8_t { Off, MayBeOn, AtReady };
    PowerStatus getCachedPowerStatus() const {
        if (!powerMayBeOn) {
            return PowerStatus::Off;
        }
        return moduleInitialized ? PowerStatus::AtReady : PowerStatus::MayBeOn;
    }

    /**
     * Add LTE signal quality to the Loom data package.
     */
    void package() override;
    /** Cache a live raw CSQ reading only while the modem is already AT-ready.
     * Called at boot and after connections; never wakes a powered-down modem. */
    bool sampleSignalQuality();

    /**
     * Read the modem CCLK wall time and normalize its reported quarter-hour offset to UTC
     * before Hypnos writes the RTC. The returned timezone is zero because the fields are UTC.
     */
    bool getNetworkTime(int *year, int *month, int *day, int *hour, int *minute, int *second,
                        float *tz) override;

    /**
     * Load APN credentials and optional pin configuration from JSON.
     *
     * Expected credential keys:
     * - apn
     * - user
     * - pass
     *
     * Optional pin keys:
     * - pin
     * - reset_pin
     */
    void loadConfigFromJSON(char *json);

    /**
     * Attach a BatchSD module so LTE can remain off until the configured
     * batch window requires upload.
     */
    void setBatchSD(Loom_BatchSD &batch) { batchSD = &batch; };

    LTE_MODEM getModemType() const { return modemType; }

    /**
     * Optional SARA-R510M8S or SIM7090 GNSS: start/stop the receiver and read a cached fix.
     * Ordinary R4/R5 sketches never call these methods and send no GNSS commands.
     * Select SARA_R5, confirm the M8S variant/antenna, and call startGNSS() after initialize().
     * No cellular location service or online aiding is enabled. Startup/stop take at most
     * 11 seconds per AT command; reading does not wait for satellite acquisition.
     * SIM7090 uses TinyGSM CGNSPWR/CGNSINF and requires no cellular data session.
     */
    bool startGNSS();
    bool stopGNSS();
    /** Failure leaves fix unchanged. Its UTC is the fix time; callers must check freshness. */
    bool readGNSS(loomGnss::Fix &fix);
    bool readLogLocation(double &latitude, double &longitude) override;

    /**
     * Register on the cellular network and activate the APN/PDP data session.
     */
    bool connect(uint32_t networkTimeoutMs = 600000UL, uint8_t maxAttempts = 5);

    /** Restore a lost APN/PDP session for an awake hub before retrying its MQTT connection. */
    bool prepareConnection() override;

    /**
     * Disconnect the APN/PDP data session.
     */
    void disconnect();

    /**
     * Open a real TCP socket to verify that the data session can route
     * internet traffic.
     */
    bool verifyConnection();

    /**
     * Bridge USB serial to the LTE UART for manual AT-command debugging.
     * Call this from loop when the Serial Monitor should talk directly to the modem.
     */
    void debugPassthrough();

    /**
     * Return the TinyGSM client used by MQTT and other internet modules.
     */
    Client *getClient() override;

    /**
     * Restart through the checked shutdown path. If shutdown is not acknowledged,
     * stay in the uncertain powered state instead of blindly applying another power pulse.
     */
    void restartModem();

    /**
     * Convert an IPAddress into a dotted IPv4 string.
     */
    void ipToString(IPAddress ip, char array[16]) {
        snprintf(array, 16, "%u.%u.%u.%u", ip[0], ip[1], ip[2], ip[3]);
    };

  private:
    // Copy sketch or SD-card credentials into owned, null-terminated buffers.
    void copyCredential(char *dst, const char *src, size_t dstSize);

    bool isSaraR5() const { return modemType == LTE_MODEM::SARA_R5; }
    bool isSim7090() const { return modemType == LTE_MODEM::SIM7090; }
    uint32_t primaryBaud() const {
        return isSim7090() ? 115200UL : (isSaraR5() ? LOOM_LTE_R5_UART_BAUD : 9600UL);
    }

    // Board-level control pin helpers.
    void driveControlPinIdle(int pin);
    void driveControlPinActive(int pin);
    void pulseControlPin(int pin, uint32_t pulseMs, const __FlashStringHelper *label);
    void idlePowerPin();
    void idleResetPin();

    // Board and modem bring-up.
    void prepareOptionalPowerRails();
    void powerBoardOn();
    bool waitForModemAT(uint32_t timeoutMs);
    void discardModemInput(); // Bounded drain: continuous UART noise must not hang startup.
    bool selectWorkingBaud(uint32_t timeoutMs);
    bool initializeModemFromAT();
    bool bootModemWithRetries(bool allowPowerPulse);
    bool tryConnectDataSession(uint8_t attempt, uint8_t maxAttempts, uint32_t networkTimeoutMs);

    // Raw AT helpers and R5 setup hints.
    bool sendATExpectOK(const char *command, uint32_t timeoutMs = 5000L);
    void applyR5NetworkHints();

    // Human-readable diagnostics for field logs.
    void logBootChecklist();
    void logPlainFailure(const __FlashStringHelper *message);
    void logNetworkDiagnostics();
    void logSignalDiagnostic();
    void logSimDiagnostic();
    void logRegistrationDiagnostic();
    void logRawAT(const char *command, uint32_t timeoutMs = 3000L);

    LTE_VERSION lteBoardVersion = SPARKFUN;
    LTE_MODEM modemType = LTE_MODEM::SARA_R4;

    Manager *manager;

    char apnName[100];
    char apnUsername[100];
    char apnPassword[100];

    int powerPin = A5;
    int resetPin = -1;
    uint32_t uartBaud = 9600UL;

    Loom_LTE_Modem *modem = nullptr;

    bool shouldPowerUp = true;
    bool firstInitialization = true;
    bool autoConnect = true;
    Loom_BatchSD *batchSD = nullptr;

    // True means ON or UNKNOWN after touching PWR_ON. It is not proof of AT readiness;
    // moduleInitialized records readiness, and only checked shutdown proves OFF again.
    bool powerMayBeOn = false;
    loomSignal::QualityCache signalQuality;
    enum class GnssState : uint8_t { OFF, RUNNING, UNKNOWN };
    GnssState gnssState = GnssState::OFF;
};
