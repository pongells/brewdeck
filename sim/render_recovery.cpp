// The core's start-up options screen (src/core/recovery_view.cpp) in each state, as RGB565 files for sim/topng.py:
//   sim/build-render-recovery.sh  ->  sim/out/recovery_*.raw  ->  python3 sim/topng.py sim/out
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include "recovery_view.h"

static void save(const char *dir, const char *name, const rc_view *v) {
  static uint16_t fb[RC_W * RC_H];
  rc_render(v, fb);
  char path[256];
  snprintf(path, sizeof path, "%s/recovery_%s.raw", dir, name);
  FILE *f = fopen(path, "wb");
  if (!f) { perror(path); exit(1); }
  fwrite(fb, 2, RC_W * RC_H, f);
  fclose(f);
}

int main(int argc, char **argv) {
  const char *dir = argc > 1 ? argv[1] : "sim/out";
  rc_view v;
  memset(&v, 0, sizeof v);
  v.pressed = -1;
  v.install_pct = -1;
  v.stage = RC_HOLD;
  v.hold_pct = 60;
  save(dir, "hold", &v);
  v.stage = RC_OPTIONS;
  v.secs_left = 54;
  snprintf(v.running, sizeof v.running, "Ledger v0.4.1");
  snprintf(v.previous, sizeof v.previous, "Brewdeck v0.4.0");
  v.can_install = true;
  snprintf(v.install_note, sizeof v.install_note, "Downloads it from GitHub over Wi-Fi and starts it (about 30 s)");
  save(dir, "options", &v);
  v.pressed = RC_PREVIOUS;
  save(dir, "pressed", &v);
  v.pressed = -1;
  v.secs_left = -1;
  v.install_kind = RC_NOTE_BUSY;
  v.install_pct = 45;
  snprintf(v.install_note, sizeof v.install_note, "Downloading Brewdeck v0.4.1 \xC2\xB7 45 %%");
  save(dir, "downloading", &v);
  v.install_pct = -1;
  v.secs_left = 51;
  v.install_kind = RC_NOTE_ERROR;
  snprintf(v.install_note, sizeof v.install_note, "No Wi-Fi within 40 s. Tap to try again.");
  save(dir, "error", &v);
  v.install_kind = RC_NOTE_PLAIN;
  v.install_off = true;
  v.previous[0] = 0;
  snprintf(v.install_note, sizeof v.install_note, "Not right after an update: start as usual, then try again in a minute");
  save(dir, "none", &v);
  return 0;
}
