// The Sunton ESP32-S3 board has no audio hardware: no sound.
#include "brewdeck_core.h"

bool bd_sound_available(void) { return false; }
void bd_sound(bd_sound_kind) {}
void bd_sound_volume(int) {}
