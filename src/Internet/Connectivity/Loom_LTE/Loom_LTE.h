#pragma once

// Legacy TinyGsm aliases remain SARA-R4. Loom selects its own modem per instance.
#define TINY_GSM_MODEM_SARAR4

#include "Loom_Manager.h"
#include "../NetworkComponent.h"
#include "Loom_LTE_Modem.h"
#include <TinyGsmClient.h>
#include <functional>

#include "../../../Hardware/Loom_BatchSD/Loom_BatchSD.h"

// Specify what serial interface we want to use
#define SerialAT Serial1

enum LTE_VERSION{
    SPARKFUN,
    OPENS
};

/**
 * Loomified Control for a 4G LTE Board
 *
 * @author Will Richards
 */
class Loom_LTE : public NetworkComponent{
    protected:
        /* These aren't used with the Wifi manager */
        void measure() override {};
        // returns if the LTE board ever actually connected to the internet during powerup
        bool isConnected() override { return modem->isGprsConnected(); };

    public:

        /**
         * Construct a new LTE instance
         * @param man Reference to the manager
         * @param apn Name of the LTE network
         * @param user Username to use
         * @param pass Password to use
         * @param powerPin Pin used to power the device
         * @param resetPin Optional OPEnS SARA-R5 reset GPIO; -1 leaves reset external
         * @param modemType LTE driver; SIM7090 takes power and reset from its carrier board
         */
        Loom_LTE(
            Manager& man,
            const char* apn,
            const char* user,
            const char* pass,
            const int powerPin = A5,
            LTE_VERSION version = SPARKFUN,
            const int resetPin = -1,
            LTE_MODEM modemType = LTE_MODEM::SARA_R4
        );

        /**
         * Construct a new LTE instance assuming credentials will be pulled from an SD card
         * @param man Reference to the manager
         */
        explicit Loom_LTE(Manager& man, LTE_MODEM modemType = LTE_MODEM::SARA_R4);

        ~Loom_LTE();
        Loom_LTE(const Loom_LTE&) = delete;
        Loom_LTE& operator=(const Loom_LTE&) = delete;

        // Initialize the device and connect to the network
        void initialize() override;

        // Reconnect to the network
        void power_up() override;
        
        // Put LTE into idle mode
        void power_down() override;

        // Disconnect from the network
        // void power_down() override;

        // Signal Strength
        void package() override;

        // Get the current time from the network
        bool getNetworkTime(int* year, int* month, int* day, int* hour, int* minute, int* second, float* tz) override;

        bool readLogLocation(double& latitude, double& longitude) override;

        // prints LTE diagnostics to serial - RSSI and registration status
        NetworkComponent::NetworkDiagnostics getDiagnostics() override;

        void logDiagnostics() override;

        // used in MQTT Component if our board loses connection in middle of batch
        bool reconnect() override;
        /**
         * Load the config to connect to the LTE network from a JSON string
         * @param json Json file read, this is freed before returning
         */
        void loadConfigFromJSON(char* json);

        /**
         * Turn on batch upload for the lte which means it will only initialize the module when we need to upload
         * @param batch BatchSD module
         */
        void setBatchSD(Loom_BatchSD& batch) { batch_sd = &batch; };

        /**
         * If LTE board unresponsive, attempt different reset techniques
         */
        void reset();

        /**
         * Manually forces a power cycle in the event the LTE board is unresponsive
         */
        void hard_reset();

        /**
         * Connect to the cellular network
         */
        bool connect();

        /**
         * Disconnect from the cellular network
         */
        bool disconnect();

        /**
         * Attempt to connect to something remote to see if we actually have an internet connection
         */
        bool verifyConnection();

        /**
         * Test if the modem is responsive to AT commands. If we try to send AT commands and its not resposnive, it can block for up
         * to ten minutes. This allows us to short circuit to recoveries instead of normal sequences which rely on AT commands. 
         */
        bool modemResponsive();


        /**
         * Get the client to supply to publish platforms that need to communicate using this internet framework
         */
        Client* getClient() override;

        /* Restart the modem */
        void restartModem();

        /**
         * Convert an IP address to a string
         */
        void ipToString(IPAddress ip, char array[16]) {
            snprintf(array, 16, "%u.%u.%u.%u", ip[0], ip[1], ip[2], ip[3]);
        };


    private:

        NetworkDiagnostics diagnostics;
        void powerBoardOn();
        void powerBoardOff();
        bool lteRegister();
        bool lteDataConnect();

        LTE_VERSION lteBoardVersion = SPARKFUN;

        Manager* manInst;                   // Instance of the manager

        char APN[100] = {};                    // LTE Network Name
        char gprsUser[100] = {};               // GPRS Username
        char gprsPass[100] = {};               // GPRS Password

        int powerPin = A5;                  // Analog pin to power the LTE board
        int resetPin = -1;
        const LTE_MODEM modemType;
        Loom_LTE_Modem* const modem;

        bool firstInit = true;              // First time it was initialized
        Loom_BatchSD* batch_sd = nullptr;   // If we are using batch publish


        enum class LTEState {               // device state
            OFF,
            POWERING_ON,
            INITIALIZING,
            REGISTERING,
            CONNECTING,
            CONNECTED,
            DISCONNECTED,
            ERROR,
            SLEEPING
        };

        LTEState currState = LTEState::OFF;

};
