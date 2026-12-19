/**
 * This is an example use case for the SDI-12 implementation WITH the use of a manger to allow for maximum usability
 * This example scans the address space for devices and the requests data from the first device it finds
 * 
 * MANAGER MUST BE INCLUDED FIRST IN ALL CODE
 */

#include <Loom_Manager.h>

#include <Sensors/SDI12/Loom_SDI12/Loom_SDI12.h>


// Manager handles all loom simplicity 
Manager manager("Device", 1);

Loom_SDI12 sdi(manager, 11);

void setup() {

  // Start the serial interface
  manager.beginSerial();

  // Initialize the manager
  manager.initialize();

  sdi.changeSensorAddress('old address', 'new address');
}

void loop() {

}
