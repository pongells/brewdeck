#pragma once
#include <stdint.h>

// Minimal GT911 capacitive touch driver (single touch point).
bool    touch_begin();                          // reset + probe; false if no controller found
bool    touch_pressed(int16_t *x, int16_t *y);  // true while a finger is down; x,y in screen pixels
