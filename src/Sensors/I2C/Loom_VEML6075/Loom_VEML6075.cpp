#include "Loom_VEML6075.h"
#include "Logger.h"

////////////////////////////////////////////////////////////////////////////////////////////////////
Loom_VEML6075::Loom_VEML6075(Manager &man, int address, bool useMux,
                              veml6075_integrationtime_t integrationTime, bool highDynamic)
    : I2CDevice("VEML6075"), manInst(&man), veml(), integrationTime(integrationTime),
      highDynamic(highDynamic) {
    module_address = address;

    // Register the module with the manager
    if (!useMux) {
        manInst->registerModule(this);
    }
}
////////////////////////////////////////////////////////////////////////////////////////////////////

////////////////////////////////////////////////////////////////////////////////////////////////////
void Loom_VEML6075::initialize() {
    FUNCTION_START;
    if (!veml.begin(integrationTime, highDynamic)) {
        ERROR(F("Failed to initialize VEML6075! Check connections and try again..."));
        moduleInitialized = false;
    } else {
        LOG(F("Successfully initialized VEML6075!"));
        moduleInitialized = true;
        needsReinit = false;
    }
    FUNCTION_END;
}
////////////////////////////////////////////////////////////////////////////////////////////////////

void Loom_VEML6075::power_up() {
    if (moduleInitialized && (integrationTime != VEML6075_100MS || highDynamic)) {
        // Reuse the initialized bus objects. begin() allocates new driver objects.
        veml.setIntegrationTime(integrationTime);
        veml.setHighDynamic(highDynamic);
    }
}

////////////////////////////////////////////////////////////////////////////////////////////////////
void Loom_VEML6075::measure() {
    FUNCTION_START;
    if (!moduleInitialized) {
        return;
    }

    // Get the current connection status
    bool connectionStatus = checkDeviceConnection();

    // If we are connected and we need to reinit
    if (connectionStatus && needsReinit) {
        initialize();
        needsReinit = false;
    }

    // If we are not connected
    else if (!connectionStatus) {
        ERROR(F("No acknowledge received from the device"));
        return;
    }
    LOG(F("Measure VEML6075"));
    // Pull the data from the sensor
    UVA = veml.readUVA();
    UVB = veml.readUVB();
    UVI = veml.readUVI();
    FUNCTION_END;
}
////////////////////////////////////////////////////////////////////////////////////////////////////

////////////////////////////////////////////////////////////////////////////////////////////////////
void Loom_VEML6075::package() {
    FUNCTION_START;
    if (moduleInitialized) {
        JsonObject json = manInst->get_data_object(getModuleName());
        // Unitless, higher values indicate more light
        json["UltravioletA_counts/(µW/cm^-2)"] = UVA;
        json["UltravioletB_counts/(µW/cm^-2)"] = UVB;
        json["UltravioletIndex"] = UVI;
    }
    FUNCTION_END;
}
////////////////////////////////////////////////////////////////////////////////////////////////////
