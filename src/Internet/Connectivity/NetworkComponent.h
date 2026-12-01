#pragma once
#include <Client.h>

#include "Module.h"

#define MAX_RETRY_ATTEMPTS 10

/**
 * Generic Network Abstraction Layer to provide additional generalized functionality between network components
 * 
 * @author Will Richards
*/
class NetworkComponent : public Module{
    public:
        NetworkComponent(const char* modName) : Module(modName) {}

        /* Request the current network time from the NetworkComponent */
        virtual bool getNetworkTime(int* year, int* month, int* day, int* hour, int* minute, int* second, float* tz) = 0;

        /* Is the current network interface connected */
        virtual bool isConnected() = 0;

        virtual Client* getClient() = 0;

        // structure that mqtt component will use to determine if we had a failure due to internet issues
        typedef struct {

            // value for wifi will be negative, lte will be positive
            int8_t signalQuality = -1;

            // idnicates we are using LTE vs WiFi
            bool isLte = false;

            // for WiFi, if we are connected to AP
            // for LTE, if we have a data packet connection
            bool connected = false;
            
            // for LTE, if we are registered to our LTE network
            bool registered = false;

            // if the network device is responsive
            bool modemResponsive = true;

        } NetworkDiagnostics;

        // returns structure 
        virtual NetworkDiagnostics getDiagnostics() = 0;

        virtual void logDiagnostics() = 0;

        // attempts to reconnect to network, will enter recovery process if unable to
        virtual bool reconnect() = 0;

        uint8_t connectionRetries = 0;

        bool incrementRetries() { return connectionRetries++ < MAX_RETRY_ATTEMPTS; }

        void resetRetries() { connectionRetries = 0; }


};