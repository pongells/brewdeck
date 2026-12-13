#pragma once
#include <stdint.h>

// Minimal GT911 capacitive touch driver (single touch point).
bool    touch_begin();                          // reset + probe; false if no controller found
bool    touch_pressed(int16_t *x, int16_t *y);  // true while a finger is down; x,y in screen pixels
// the touch controller's I2C bus (an i2c_master_bus_handle_t), shared with other chips on it (the P4's audio codec);
// NULL before touch_begin or if it did not start
void   *touch_i2c_bus(void);
