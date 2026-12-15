#include "Loom_LTE.h"
#include "Logger.h"

//////////////////////////////////////////////////////////////////////////////////////////////////////
Loom_LTE::Loom_LTE(Manager& man, const char* apn, const char* user, const char* pass, const int pin, LTE_VERSION version) : NetworkComponent("LTE"), manInst(&man), modem(SerialAT), client(modem){
    strncpy(this->APN, apn, 100);
    strncpy(this->gprsUser, user, 100);
    strncpy(this->gprsPass, pass, 100);
    this->powerPin = pin;


    lteBoardVersion = version;
    manInst->registerModule(this);
}
//////////////////////////////////////////////////////////////////////////////////////////////////////

//////////////////////////////////////////////////////////////////////////////////////////////////////
Loom_LTE::Loom_LTE(Manager& man) : NetworkComponent("LTE"), manInst(&man), modem(SerialAT), client(modem){
    manInst->registerModule(this);

    // Not initialized because we don't actually know what to connect to yet
    moduleInitialized = false;
}
//////////////////////////////////////////////////////////////////////////////////////////////////////

//////////////////////////////////////////////////////////////////////////////////////////////////////
void Loom_LTE::powerBoardOn(){

    // Handle powering on the parkfun board
    if(lteBoardVersion == SPARKFUN){
        int16_t waitMs = 3000;
        pinMode(powerPin, OUTPUT);
        digitalWrite(powerPin, LOW);
        delay(waitMs);
        pinMode(powerPin, INPUT);
    }
    // Use opens board power on pin mode
    else{
        pinMode(powerPin, OUTPUT);
        digitalWrite(powerPin, HIGH);
        delay(5000);
        pinMode(powerPin, INPUT);
    }
}
//////////////////////////////////////////////////////////////////////////////////////////////////////


//////////////////////////////////////////////////////////////////////////////////////////////////////
void Loom_LTE::powerBoardOff(){
    if(lteBoardVersion == SPARKFUN){
        int16_t waitMs = 3000;
        pinMode(powerPin, OUTPUT);
        digitalWrite(powerPin, LOW);
        delay(waitMs);
        pinMode(powerPin, INPUT);
    }
    if(lteBoardVersion == OPENS){
         pinMode(powerPin, OUTPUT);
        digitalWrite(powerPin, LOW);
        delay(2500);
        pinMode(powerPin, INPUT);
    }
}
//////////////////////////////////////////////////////////////////////////////////////////////////////

//////////////////////////////////////////////////////////////////////////////////////////////////////
void Loom_LTE::initialize(){
    FUNCTION_START;
    char output[OUTPUT_SIZE];
    // Set the pin to output so we can write to it
    pinMode(powerPin, INPUT);

    // Start up the module
    power_up();

    // Get the modem info
    char const* modemInfo = modem.getModemName().c_str();

    // If no LTE shield is found we should not initialize the module
    if(modemInfo == NULL){
        ERROR(F("LTE shield not detected! This can also be triggered if there isn't a SIM card in the board"));
        currState = LTEState::ERROR;
        moduleInitialized = false;
        FUNCTION_END;
        return;
    }
    firstInit = false;
    FUNCTION_END;

}
//////////////////////////////////////////////////////////////////////////////////////////////////////

//////////////////////////////////////////////////////////////////////////////////////////////////////
void Loom_LTE::power_up(){
    FUNCTION_START;
    char output[OUTPUT_SIZE];
    char ip[16];

    if(currState == LTEState::ERROR){
        reset();
        if(currState == LTEState::ERROR){
            LOG("LTE recovery failed. Aborting power up.");
            FUNCTION_END;
            return;
        }
    }

    // If the batch_sd is initialized and the current batch is one less than the maximum so we turn on the device before the last batch
    if(batch_sd != nullptr && !firstInit){
        if(batch_sd->getCurrentBatch() != batch_sd->getBatchSize()-1){
            currState = LTEState::SLEEPING;
            FUNCTION_END;
            return;
        }else{
            currState = LTEState::OFF;
        }
    }

    // If not connected to a network we want to connect
    if(currState == LTEState::OFF){
        LOG(F("Powering up GPRS Modem. This should take about 10 seconds..."));
        TIMER_DISABLE;
        // Power on whatever the currently used LTE board is
        powerBoardOn();

        // Delay an additional one second to allow communication to open up
        SerialAT.begin(9600);
        delay(1000);
        bool init = false;
        for(int retries = 1; retries < 6; retries++){
            snprintf(output, OUTPUT_SIZE, "Attempt %d of powering on modem", retries);
            LOG(output);
            if(modem.init()){
                init = true;
                break;
            }
            delay(500);
        }
        if(init){
            LOG(F("Powering up complete!"));
            currState = LTEState::DISCONNECTED;
        }else{
            ERROR(F("LTE Board did not power on. Attempting reset"));
            reset();
        }
        TIMER_ENABLE;
    }
    
    if(currState == LTEState::DISCONNECTED){
        connect();
        if(currState == LTEState::CONNECTED){
            // Print APN
            snprintf(output, OUTPUT_SIZE, "APN: %s", APN);
            LOG(output);

            // Signal Quality
            snprintf(output, OUTPUT_SIZE, "Signal State: %i", modem.getSignalQuality());
            LOG(output);

            // Log IP address
            ipToString(modem.localIP(), ip);
            snprintf(output, OUTPUT_SIZE, "Device IP Address: %s", ip);
            LOG(output);
            
            currState = LTEState::CONNECTED;
            FUNCTION_END
            // previously, we would attempt to reach an HTTP endpoint at this state. 
            // However, when we connect to mqtt broker, it will tell us if we are connected or not. 
            return;
        }
        else{
            LOG("Board failed to establish connection");
            currState = LTEState::ERROR;
            FUNCTION_END;
        }
    }
}

//////////////////////////////////////////////////////////////////////////////////////////////////////

//////////////////////////////////////////////////////////////////////////////////////////////////////
void Loom_LTE::power_down(){
    FUNCTION_START;
    TIMER_ENABLE;

    if(currState == LTEState::SLEEPING){
        LOG(F("Device is already powered off. Continuing"));
        FUNCTION_END;
        return;
    }

    getDiagnostics();

    if(!diagnostics.modemResponsive){
        LOG(F("Modem is currently unresponsive, forcing power off"));
        powerBoardOff();
        LOG(F("Forcefull shutdown successfull"));
        currState = LTEState::OFF;
        return;
    }

    if(diagnostics.connected){
        disconnect();
    }
    if(modem.poweroff()){
        LOG("LTE powered off successfully");
        currState = LTEState::OFF;
    } else {
        LOG("LTE did not power off gracefully... Turning board off forcefully");
        powerBoardOff();
        currState = LTEState::OFF;
    }
}

//////////////////////////////////////////////////////////////////////////////////////////////////////

//////////////////////////////////////////////////////////////////////////////////////////////////////
void Loom_LTE::reset(){
    FUNCTION_START;
    TIMER_DISABLE;
    LOG("Attempting LTE recovery. This may take up to 5 seconds.");
    // tells modem to leave data mode and enter command mode
    delay(1100);                  
    SerialAT.print("+++");        
    delay(1100);  
    TIMER_ENABLE;
    if(modem.init()){
        LOG("Successfully recovered");
        currState = LTEState::DISCONNECTED;
        FUNCTION_END;
        return;
    }

    TIMER_DISABLE;
    LOG("Recovery failed. Attempting LTE hardware reset. This may take up to 10 seconds");

    // Power board off and on again to reset. 
    hard_reset();

    TIMER_ENABLE;
    FUNCTION_END;
}

//////////////////////////////////////////////////////////////////////////////////////////////////////

//////////////////////////////////////////////////////////////////////////////////////////////////////
void Loom_LTE::hard_reset(){
    FUNCTION_START;
    powerBoardOff();
    delay(2000);
    powerBoardOn();
    delay(5000);

    if (modem.testAT(3000)) {
        if(modem.init()){
        currState = LTEState::DISCONNECTED;
        FUNCTION_END;
        return;
        }
    } else {
        currState = LTEState::ERROR;
    }
    currState = LTEState::ERROR;
    FUNCTION_END;
}
//////////////////////////////////////////////////////////////////////////////////////////////////////

//////////////////////////////////////////////////////////////////////////////////////////////////////
void Loom_LTE::package(){
    FUNCTION_START;
    if(currState == LTEState::CONNECTED){
        JsonObject json = manInst->get_data_object(getModuleName());
        json["RSSI"] = modem.getSignalQuality();
    }
    FUNCTION_END;
}
//////////////////////////////////////////////////////////////////////////////////////////////////////

//////////////////////////////////////////////////////////////////////////////////////////////////////
bool Loom_LTE::connect(){
    FUNCTION_START;
    TIMER_DISABLE;
    char output[OUTPUT_SIZE];
    currState = LTEState::REGISTERING;
    // Disable PSM, eDRX, and UART power-saving. When any of these are active the
    // SARA-R4 can ignore or delay AT commands (UART sleeps, radio enters deep sleep,
    // etc.), making the module appear unresponsive even though it is still powered.
    // Disabling them keeps the interface immediately responsive during our short
    // transmission windows.
    modem.sendAT(GF("+CPSMS=0"));
    modem.waitResponse(3000);
    modem.sendAT(GF("+CEDRXS=0"));
    modem.waitResponse(3000);
    modem.sendAT(GF("+UPSV=0"));
    modem.waitResponse(3000);

    if(!lteRegister()){
        currState = LTEState::ERROR;
        TIMER_ENABLE;
        return false;
    }

    LOG(F("Registered to carrier!"));
    currState = LTEState::CONNECTING;
    if(!lteDataConnect()){
        currState = LTEState::ERROR;
        TIMER_ENABLE;
        return false;
    }
    currState = LTEState::CONNECTED;
    LOG(F("Connected to network!"));
    TIMER_ENABLE;
    return true;
}


//////////////////////////////////////////////////////////////////////////////////////////////////////

//////////////////////////////////////////////////////////////////////////////////////////////////////
bool Loom_LTE::lteRegister(){
    FUNCTION_START;
    char output[OUTPUT_SIZE];
    bool networkResponse = false;
    bool networkConnection = false;

    for(int i = 1; i < 4; i++){
        snprintf(output, OUTPUT_SIZE, "Waiting for network - Attempt: %d", i);
        LOG(output);

        if(!networkResponse && !modem.waitForNetwork(15000)){
            ERROR(F("No Response from network. Retrying."));
            delay(3000);
            // failures to register commonly cause the board to slightly hang/become unresponsive. 
            // here, we see if we can communicate with the board. If we can, we deactivate and activate
            // RF on the board, and retry. 
            if(rf_cycle()) continue ;
            break;         
        } else {
            networkResponse = true;
        }
        if(!networkConnection && !modem.isNetworkConnected()){
            ERROR(F("No connection to network, retrying"));
            delay(3000);
            if(rf_cycle()) continue;
            break;
        } else{
            networkConnection = true;
        }
        return true;
    }
    LOG(F("Could not register LTE board. Continuing..."));
    return false;
}
//////////////////////////////////////////////////////////////////////////////////////////////////////

//////////////////////////////////////////////////////////////////////////////////////////////////////
bool Loom_LTE::rf_cycle(){   
    bool cleared = false;

    // Try light RF cycle with short timeouts
    if (modem.testAT(3000)) {               // check board responsivness after failed waitForNetwork()
        modem.sendAT(GF("+CFUN=0"));        // deactivate RF
        if (modem.waitResponse(8000) == 1) {
            delay(1000);
            modem.sendAT(GF("+CFUN=1"));    // activate RF
            if (modem.waitResponse(8000) == 1) { // check if board processed the AT command
                delay(2000);
                return true;
            }
        }
    }
    // board is not responding to AT commands. Try to do a soft reset. 

    // Still dead — try soft reset once
    modem.sendAT(GF("+CFUN=15"));
    if (modem.waitResponse(10000) != 1) {
        // Completely unresponsive — give up and let the caller power-cycle
        LOG(F("Modem unresponsive after failed registration. Needs hard reset."));
        return false;   // or set currState = ERROR and return
    }
    delay(4000);   // let it retry network registration after a short delay
    return true;

}
//////////////////////////////////////////////////////////////////////////////////////////////////////

//////////////////////////////////////////////////////////////////////////////////////////////////////
bool Loom_LTE::lteDataConnect(){
    FUNCTION_START;
    char output[OUTPUT_SIZE];
    for(int i = 1; i < 6; i++){
        snprintf(output, OUTPUT_SIZE, "Attempting network connection - Attempt: %d", i);
        if(!modem.gprsConnect(APN, gprsUser, gprsPass)){
            LOG(F("No data packet connection. Retrying..."));
            delay(6000);
            continue;
        }
        LOG(F("Data packet connection established!"));
        FUNCTION_END;
        return true;
    }
    LOG(F("Could not connect LTE board. Continuing..."));
    FUNCTION_END;
    return false;
}
//////////////////////////////////////////////////////////////////////////////////////////////////////

//////////////////////////////////////////////////////////////////////////////////////////////////////
bool Loom_LTE::reconnect(){
    FUNCTION_START;
    getDiagnostics();
    if(diagnostics.modemResponsive){
        if(!diagnostics.registered){

            LOG("LTE dropped registration. Attempting reconnect...");
            return connect();

        } else if(!diagnostics.connected){

            LOG("LTE lost data packet connection. Attempting to restore...");
            
            if(lteDataConnect()){
                currState = LTEState::CONNECTED;
                FUNCTION_END;
                return true;
            }
            else{
                currState = LTEState::ERROR;
                FUNCTION_END;
                return false;
            }
        } else {
            LOG(F("Network is registered and connected. Continuing..."));
            currState = LTEState::CONNECTED;
            FUNCTION_END;
            return true;
        }
    }
    else{
        LOG("LTE board unresponsive. Attempting board recovery");
        reset();
        getDiagnostics();
        if(diagnostics.modemResponsive && currState == LTEState::DISCONNECTED){
            LOG("Board recovery successfull. Attempting connection");
            return connect();
        }
    }
    if(currState == LTEState::CONNECTED){
        LOG("LTE board succesfully reconnected!");
    }
    FUNCTION_END;
    return (currState == LTEState::CONNECTED);
}
//////////////////////////////////////////////////////////////////////////////////////////////////////

//////////////////////////////////////////////////////////////////////////////////////////////////////
bool Loom_LTE::disconnect(){
    FUNCTION_START;
    bool disconnected;

    if(disconnected = modem.gprsDisconnect()){
        delay(200);
    }
    
    FUNCTION_END;
    return disconnected;
}
//////////////////////////////////////////////////////////////////////////////////////////////////////

//////////////////////////////////////////////////////////////////////////////////////////////////////
bool Loom_LTE::verifyConnection(){
    FUNCTION_START;
    LOG(F("Attempting to verify internet connection..."));

    // Connect to TinyGSM's creator's website
    if(!client.connect("vsh.pp.ua", 80)){
        ERROR(F("Failed to contact TinyGSM example your internet connection may not be completely established!"));
        client.stop();
        FUNCTION_END;
        return false;
    }
    else{

        // Request the logo.txt to display
        client.print("GET /TinyGSM/logo.txt HTTP/1.1\r\n");
        client.print("Host: vsh.pp.ua\r\n");
        client.print("Connection: close\r\n\r\n");
        client.println();

        // dont care about what the response is, as long as we got a response.
        uint32_t timeout = millis();
        while (client.connected() && millis() - timeout < 10000) {
            if (client.available()) {
                client.stop();

                LOG(F("Internet connection verified"));
                TIMER_RESET;
                FUNCTION_END;
                return true;
            }
        }
        client.stop();
        LOG(F("Connected to server but received no response"));
        TIMER_RESET;
        FUNCTION_END;
        return false;
    }

}
//////////////////////////////////////////////////////////////////////////////////////////////////////

//////////////////////////////////////////////////////////////////////////////////////////////////////
void Loom_LTE::loadConfigFromJSON(char* json){
    FUNCTION_START;
    char output[OUTPUT_SIZE];
    // Doc to store the JSON data from the SD card in
    StaticJsonDocument<300> doc;
    DeserializationError deserialError = deserializeJson(doc, (const char *)json);

    // Check if an error occurred and if so print it
    if(deserialError != DeserializationError::Ok){
        snprintf(output, OUTPUT_SIZE, "There was an error reading the LTE credentials from SD: %s", deserialError.c_str());
        ERROR(output);
        return;
    }

    // Check if apn is null
    if(!doc["apn"].isNull()){
        strncpy(APN, doc["apn"].as<const char*>(), 100);
        strncpy(gprsUser, doc["user"].as<const char*>(), 100);
        strncpy(gprsPass, doc["pass"].as<const char*>(), 100);
    }

    // If we are supplying a different power pin then use that one
    if(doc.containsKey("pin"))
        powerPin = doc["pin"].as<int>();

    moduleInitialized = true;
    free(json);
    FUNCTION_END;
}
//////////////////////////////////////////////////////////////////////////////////////////////////////

//////////////////////////////////////////////////////////////////////////////////////////////////////
Client* Loom_LTE::getClient() { return (Client*)&client; }
//////////////////////////////////////////////////////////////////////////////////////////////////////

//////////////////////////////////////////////////////////////////////////////////////////////////////
bool Loom_LTE::getNetworkTime(int* year, int* month, int* day, int* hour, int* minute, int* second, float* tz) {
    return (modem.getNetworkTime(year,month,day,hour,minute,second,tz));
}
//////////////////////////////////////////////////////////////////////////////////////////////////////

//////////////////////////////////////////////////////////////////////////////////////////////////////
void Loom_LTE::logDiagnostics(){
    FUNCTION_START;
    getDiagnostics();

    char output[OUTPUT_SIZE];

    snprintf(output, OUTPUT_SIZE, "Signal Quality: %d", diagnostics.signalQuality);
    LOG(output);
    output[0] = '\0';

    snprintf(output, OUTPUT_SIZE, "Registration Status: %s", diagnostics.registered ? "Registered" : "Not Registered");
    LOG(output);
    output[0] = '\0';

    snprintf(output, OUTPUT_SIZE, "Network Connected: %s", diagnostics.connected ? "True" : "False");
    LOG(output);
    FUNCTION_END;
}
//////////////////////////////////////////////////////////////////////////////////////////////////////

//////////////////////////////////////////////////////////////////////////////////////////////////////
NetworkComponent::NetworkDiagnostics Loom_LTE::getDiagnostics(){
    FUNCTION_START;
    // initialize diagnostics. If modem is unresponsive, return these values. 
    diagnostics.modemResponsive = false;
    diagnostics.connected = false;
    diagnostics.registered = false;
    diagnostics.signalQuality = -1;
    diagnostics.isLte = true;

    if(!modemResponsive()){
        FUNCTION_END;
        return diagnostics;
    }

    diagnostics.modemResponsive = true;

    diagnostics.signalQuality = modem.getSignalQuality();
  

    auto registration = modem.getRegistrationStatus();

    diagnostics.registered = (registration == REG_OK_HOME || registration == REG_OK_ROAMING);

    diagnostics.connected = modem.isGprsConnected();

    FUNCTION_END;
    return diagnostics;

}
//////////////////////////////////////////////////////////////////////////////////////////////////////

//////////////////////////////////////////////////////////////////////////////////////////////////////
bool Loom_LTE::modemResponsive(){
    FUNCTION_START;

    if(modem.testAT(3000)){
        FUNCTION_END;
        return true;
    }

    delay(250);
    FUNCTION_END;
    return modem.testAT(3000);
}
//////////////////////////////////////////////////////////////////////////////////////////////////////

//////////////////////////////////////////////////////////////////////////////////////////////////////
