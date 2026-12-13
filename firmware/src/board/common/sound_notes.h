#pragma once
// The core's sounds (bd_sound_kind) as notes, shared by the ESP32-P4 driver (board/p4/sound.cpp) and the emulator
// (sim/emu.cpp), so both play the same thing. Sine tones; each note fades in and out over SOUND_FADE_MS.
#include <math.h>
#include <stdint.h>
#include "brewdeck_core.h"

struct sound_note { uint16_t hz, ms; float level; };   // hz 0 = silence; level: of full scale (before the volume)
static const int SOUND_FADE_MS = 8;
static const float SOUND_LEVEL = 0.3f;
static const int SOUND_MAX_NOTES = 5;

// per sound, up to SOUND_MAX_NOTES notes (a note with ms 0 ends it)
static const sound_note SOUND_NOTES[BD_SOUND_KINDS][SOUND_MAX_NOTES] = {
    {{1319, 200, SOUND_LEVEL}},                                                          // BEEP: E6
    {{1319, 120, SOUND_LEVEL}, {0, 140, 0}, {1319, 120, SOUND_LEVEL}},                  // DOUBLE: a clear gap
    {{1319, 170, SOUND_LEVEL * 0.7f}, {1047, 340, SOUND_LEVEL * 0.7f}},                 // CHIME: E6, C6
    {{1047, 90, SOUND_LEVEL}, {0, 25, 0}, {1319, 90, SOUND_LEVEL}, {0, 25, 0}, {1568, 200, SOUND_LEVEL}},   // RISING
};

// volume (bd_sound_volume): 10-100 %, 3 dB a step of 10; its level in dB under 100 %
static inline int sound_volume_clamp(int pct) { return pct < 10 ? 10 : pct > 100 ? 100 : pct; }
static inline float sound_volume_db(int pct) { return -0.3f * (100 - sound_volume_clamp(pct)); }

// sample t (0 .. total - 1) of a note of total samples at rate Hz, -1 .. 1
static inline float sound_sample(const sound_note &n, int t, int total, int rate) {
  if (!n.hz) return 0;
  const int fade = rate * SOUND_FADE_MS / 1000;
  const int edge = t < total - t ? t : total - t;
  const float env = edge < fade ? (float)edge / fade : 1.0f;
  return n.level * env * sinf(2.0f * (float)M_PI * n.hz * t / rate);
}
