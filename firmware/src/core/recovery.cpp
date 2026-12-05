// Start-up options (recovery.h): the hold, the page's touches, and installing the newest Brewdeck from it.
#include "recovery.h"
#include <esp_ota_ops.h>
#include <esp_system.h>
#include <stdarg.h>
#include <stdio.h>
#include <string.h>
#include "brewdeck_core.h"
#include "core_state.h"
#include "net.h"
#include "ota.h"
#include "recovery_view.h"
#include "systime.h"
#include "tlog.h"
#include "update.h"

static const uint32_t HOLD_MS = 5000, LET_GO_MS = 300, UP_MS = 80, IDLE_MS = 60000, WIFI_MS = 40000, CHECK_MS = 45000;
static const char *const INSTALL_WHAT = "Downloads it from GitHub over Wi-Fi and starts it (about 30 s)";

static uint16_t *g_fb;   // the whole frame, PSRAM (750 KB), only while the page is up
static rc_view g_v;
static void show(void) {
  rc_render(&g_v, g_fb);
  bd_display_flush(0, 0, RC_W - 1, RC_H - 1, g_fb);
}
static void leave(void) {   // start as usual: the UI starts on a black screen, as without the page
  cs_blank_screen();
  bd_free(g_fb);
  g_fb = NULL;
}

// installing the newest Brewdeck: Wi-Fi, a release check, then the download (update.cpp), which restarts the screen
enum { IN_IDLE, IN_WIFI, IN_CHECK, IN_LOAD };
static int g_in = IN_IDLE;
static uint32_t g_in_t;
static bool g_in_saw;          // the check has started (CHECKING seen): its end is this check's answer
static bool g_began;           // update_begin called
static void note(rc_note kind, int pct, const char *fmt, ...) {
  va_list a;
  va_start(a, fmt);
  vsnprintf(g_v.install_note, sizeof g_v.install_note, fmt, a);
  va_end(a);
  g_v.install_kind = kind;
  g_v.install_pct = pct;
}
static void install_fail(const char *why) {
  Log.printf("recovery: install of the newest Brewdeck failed: %s\n", why);
  g_in = IN_IDLE;
  note(RC_NOTE_ERROR, -1, "%s. Tap to try again.", why);
}
static void install_start(const char *version) {
  if (!g_began) { update_begin(version); g_began = true; }
  Log.println("recovery: installing the newest Brewdeck");
  g_in = IN_WIFI;
  g_in_t = clock_ms();
  note(RC_NOTE_BUSY, -1, "Joining Wi-Fi...");
}
// one pass; true = the page changed
static bool install_step(uint32_t now) {
  if (g_in == IN_IDLE) return false;
  char old[sizeof g_v.install_note];
  memcpy(old, g_v.install_note, sizeof old);
  const int old_pct = g_v.install_pct;
  if (g_in == IN_WIFI) {
    if (net_wifi_up(NULL)) {
      bd_release_check();
      g_in = IN_CHECK;
      g_in_t = now;
      g_in_saw = false;
      note(RC_NOTE_BUSY, -1, "Looking for the newest release...");
    } else if (now - g_in_t > WIFI_MS) {
      install_fail("No Wi-Fi within 40 s");
    }
  } else if (g_in == IN_CHECK) {
    update_tick(now);
    const bd_release *r = bd_release_info();
    g_in_saw |= r->state == BD_RELEASE_CHECKING;
    if (g_in_saw && r->state == BD_RELEASE_FAILED) {
      char b[72];
      snprintf(b, sizeof b, "Could not get the release list (%s)", r->error[0] ? r->error : "no answer");
      install_fail(b);
    } else if (g_in_saw && (r->state == BD_RELEASE_CURRENT || r->state == BD_RELEASE_AVAILABLE)) {
      if (bd_ui_install("screen") == BD_OK) {
        g_in = IN_LOAD;
        note(RC_NOTE_BUSY, 0, "Downloading Brewdeck %s", r->version);
      } else {
        install_fail("The newest release has no Brewdeck for this screen");
      }
    } else if (now - g_in_t > CHECK_MS) {
      install_fail("No answer from GitHub");
    }
  } else if (g_in == IN_LOAD) {
    update_tick(now);
    bd_event ev;
    while (ota_poll(&ev)) {
      if (ev.u.update.state == BD_UPDATE_RECEIVING)
        note(RC_NOTE_BUSY, ev.u.update.percent, "Downloading Brewdeck %s \xC2\xB7 %d %%", bd_release_info()->version,
             ev.u.update.percent);
      else if (ev.u.update.state == BD_UPDATE_INSTALLED)
        note(RC_NOTE_BUSY, 100, "Installed. Starting it...");   // update.cpp restarts the screen
    }
    const bd_release *r = bd_release_info();
    if (!r->installing && r->error[0]) {
      char b[72];
      snprintf(b, sizeof b, "Not installed (%s)", r->error);
      install_fail(b);
    }
  }
  return strcmp(old, g_v.install_note) != 0 || old_pct != g_v.install_pct;
}

// the 5 s hold, with its bar; false = let go before (start as usual)
static bool hold(void) {
  g_v.stage = RC_HOLD;
  show();
  bd_set_backlight(100);
  const uint32_t t0 = clock_ms();
  uint32_t last = t0;
  int x, y;
  while (clock_ms() - t0 < HOLD_MS) {
    wait_ms(30);
    const uint32_t now = clock_ms();
    if (bd_touch_read(&x, &y)) last = now;
    else if (now - last > LET_GO_MS) return false;   // short gaps are the touch controller's, not the finger's
    const int pct = (int)((now - t0) * 100 / HOLD_MS);
    if (pct / 2 != g_v.hold_pct / 2) {               // every 2 %: smooth enough, ~50 full frames
      g_v.hold_pct = pct;
      show();
    }
  }
  return true;
}

void recovery_check(const char *version) {
  int x, y;
  if (!bd_touch_read(&x, &y)) return;
  const bd_display_info *di = bd_display();
  if (di->width != RC_W || di->height != RC_H) return;   // the page is laid out for 800 x 480
  Log.println("recovery: the screen is pressed at start: hold 5 s for the start-up options");
  g_fb = (uint16_t *)bd_alloc((size_t)RC_W * RC_H * 2, BD_MEM_PSRAM);
  if (!g_fb) {
    Log.println("recovery: no memory for the page: starting as usual");
    return;
  }
  memset(&g_v, 0, sizeof g_v);
  g_v.pressed = -1;
  g_v.install_pct = -1;
  if (!hold()) {
    Log.println("recovery: let go, starting as usual");
    leave();
    return;
  }
  snprintf(g_v.running, sizeof g_v.running, "%s %s", ota_ui_title(BD_UI.name), version);
  const bool other = ota_other_slot(g_v.previous, sizeof g_v.previous);
  g_v.can_install = update_here();
  g_v.install_off = ota_on_trial();   // an install needs a firmware that passed its trial to come back to
  if (g_v.install_off) note(RC_NOTE_PLAIN, -1, "Not during a new firmware's first minute: start as usual, try later");
  else note(RC_NOTE_PLAIN, -1, "%s", INSTALL_WHAT);
  Log.printf("recovery: start-up options shown (running %s; previous: %s)\n", g_v.running,
             other ? g_v.previous : "none");
  g_v.stage = RC_OPTIONS;
  uint32_t last_touch = clock_ms(), up_since = 0;
  bool down = true;                   // the finger of the hold is still on the screen: wait until it is lifted
  g_v.secs_left = (int)(IDLE_MS / 1000);
  show();
  for (;;) {
    wait_ms(20);
    const uint32_t now = clock_ms();
    const int was = g_in;
    bool dirty = install_step(now);
    if (was != IN_IDLE && g_in == IN_IDLE) last_touch = now;   // failed: the 60 s start again
    const bool t = bd_touch_read(&x, &y);
    if (t) {
      last_touch = now;
      up_since = 0;
      if (!down) {                    // a new press: the row under it lights up
        down = true;
        g_v.pressed = rc_hit(&g_v, x, y);
        dirty = true;
      } else if (g_v.pressed >= 0 && rc_hit(&g_v, x, y) != g_v.pressed) {
        g_v.pressed = -1;             // slid off the row: no tap
        dirty = true;
      }
    } else if (down) {
      if (!up_since) up_since = now;
      if (now - up_since >= UP_MS) {  // lifted (not a gap in the touch reports): a tap on the lit row acts
        down = false;
        const int row = g_v.pressed;
        g_v.pressed = -1;
        dirty = true;
        if (row == RC_CONTINUE) {
          Log.println("recovery: start as usual");
          leave();
          return;
        }
        if (row == RC_PREVIOUS) {
          const esp_partition_t *o = esp_ota_get_next_update_partition(NULL);
          Log.printf("recovery: starting the previous firmware (%s)\n", g_v.previous);
          if (o && esp_ota_set_boot_partition(o) == ESP_OK) {
            wait_ms(300);
            esp_restart();
          }
          Log.println("recovery: could not select it");
          g_v.previous[0] = 0;                      // no longer offered; the install row says what happened
          note(RC_NOTE_ERROR, -1, "The previous firmware could not be started");
        }
        if (row == RC_INSTALL && g_in == IN_IDLE) install_start(version);
      }
    }
    const uint32_t idle = now - last_touch < IDLE_MS ? now - last_touch : IDLE_MS;
    const int secs = g_in != IN_IDLE ? -1 : (int)((IDLE_MS - idle + 999) / 1000);
    if (g_in == IN_IDLE && now - last_touch >= IDLE_MS) {
      Log.println("recovery: no touch for 60 s: starting as usual");
      leave();
      return;
    }
    if (secs != g_v.secs_left) { g_v.secs_left = secs; dirty = true; }
    if (dirty) show();
  }
}
