// The firmware's motion code, unchanged; the sensor it reads, real or made up, is in Chips.cpp. See Board.cpp for how this works.

#include "lcd7.h"
#include "../../firmware/src/boards/touch349/gadget/Motion.h"

#define i2c_master_bus_add_device lcd7_i2c_add_device

#include "../../firmware/src/boards/touch349/gadget/Motion.cpp"
