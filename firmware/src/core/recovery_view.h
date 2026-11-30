#pragma once
// The start-up options screen, drawn by the core itself (no UI, no LVGL): what holding the screen at start shows, so
// any interface can be left and Brewdeck brought back. Portable: draws into an RGB565 buffer, shared by the device
// (recovery.cpp) and the host render (sim/render_recovery.cpp). Look: Brewdeck's dark theme (docs/design-system.md).
#include <stdbool.h>
#include <stdint.h>

enum { RC_W = 800, RC_H = 480 };
typedef enum { RC_HOLD = 0, RC_OPTIONS } rc_stage;
typedef enum { RC_CONTINUE = 0, RC_PREVIOUS, RC_INSTALL, RC_ROWS } rc_row;
typedef enum { RC_NOTE_PLAIN = 0, RC_NOTE_BUSY, RC_NOTE_ERROR } rc_note;

typedef struct {
  rc_stage stage;
  int hold_pct;              // RC_HOLD: 0-100, how much of the 5 s hold is done
  char running[48];          // "Brewdeck v0.4.0": the firmware that starts as usual
  char previous[48];         // the other slot ("Ledger v0.4.0", "v0.4.0, built 30 Nov 2026"); "" = none
  bool can_install;          // this board installs releases over Wi-Fi (the install row is shown)
  bool install_off;          // shown but not now (the note says why)
  char install_note[72];     // the install row's second line: what it does, where it is, or what went wrong
  rc_note install_kind;      // how that line looks: plain, busy (white), error (orange)
  int install_pct;           // -1 = no bar, else the download's percent
  int pressed;               // the row under the finger, -1 = none
  int secs_left;             // starts as usual in this many seconds; -1 = not counting (an install runs)
} rc_view;

void rc_render(const rc_view *v, uint16_t *fb);   // the whole RC_W x RC_H frame
int rc_hit(const rc_view *v, int x, int y);       // the row at a point that can be tapped now, -1 = none
