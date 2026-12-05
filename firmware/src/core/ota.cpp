// Firmware updates: writing a new image, the update page's events, keeping or rolling back a new image (see ota.h).
#include <esp_ota_ops.h>
#include <esp_app_format.h>
#include <esp_image_format.h>
#include <stdio.h>
#include <string.h>
#include "ota.h"
#include "brewdeck_core.h"
#include "kv.h"
#include "net.h"
#include "stamp.h"
#include "systime.h"
#include "tlog.h"

static const uint32_t KEEP_AFTER_MS = 60000, STALL_MS = 20000, WIFI_WITHIN_MS = 180000;
// the trial's limits count from ota_begin (the firmware itself starting), not from boot: the start-up options page
// (recovery.cpp) can run for minutes before it, and a trial counted from boot would keep a new firmware after ~1 s
static volatile uint32_t g_trial_t0;
static uint32_t trial_ms(void) { return g_trial_t0 ? clock_ms() - g_trial_t0 : 0; }
static void slot_note(const esp_partition_t *p, const char *title, const char *version);   // below

// A new image stays "pending verify" until watch() marks it good (ESP-IDF never does by itself); restarted before that,
// the bootloader goes back to the previous one.

// what the UI shows (BD_EV_UPDATE): written by the writing task, read by the UI loop (ota_poll)
static portMUX_TYPE g_umux = portMUX_INITIALIZER_UNLOCKED;
static struct {
  bd_update state;
  uint32_t received, total, seq;
  char built[24], from[24], version[16], title[24];
} g_up = {BD_UPDATE_NONE, 0, 0, 0, "", "", "", ""};
static void up_set(bd_update st, uint32_t got, uint32_t total) {
  portENTER_CRITICAL(&g_umux);
  g_up.state = st;
  g_up.received = got;
  g_up.total = total;
  g_up.seq++;
  portEXIT_CRITICAL(&g_umux);
}
bool ota_poll(bd_event *ev) {
  static uint32_t seen = 0, sent_at = 0;
  static char built[sizeof g_up.built], from[sizeof g_up.from], version[sizeof g_up.version], title[sizeof g_up.title];
  portENTER_CRITICAL(&g_umux);
  const uint32_t seq = g_up.seq;
  const bd_update st = g_up.state;
  const uint32_t got = g_up.received, total = g_up.total;
  memcpy(built, g_up.built, sizeof built);
  memcpy(from, g_up.from, sizeof from);
  memcpy(version, g_up.version, sizeof version);
  memcpy(title, g_up.title, sizeof title);
  portEXIT_CRITICAL(&g_umux);
  if (seq == seen) return false;
  if (st == BD_UPDATE_RECEIVING && seen && clock_ms() - sent_at < 250) return false;   // progress: 4 per second is plenty
  seen = seq;
  sent_at = clock_ms();
  ev->type = BD_EV_UPDATE;
  ev->u.update.state = st;
  ev->u.update.received = got;
  ev->u.update.total = total;
  ev->u.update.percent = total ? (int)((uint64_t)got * 100 / total) : 0;
  ev->u.update.built = built;
  ev->u.update.from = from;
  ev->u.update.version = version;
  ev->u.update.title = title;
  return true;
}
// the new image's build date from its app description ("Nov 24 2026", "21:40:12") as "24 Nov 2026 21:40"
static void image_built(const uint8_t *b, size_t n, char *out, size_t cap) {
  out[0] = 0;
  const size_t off = sizeof(esp_image_header_t) + sizeof(esp_image_segment_header_t);
  if (n < off + sizeof(esp_app_desc_t)) return;
  const esp_app_desc_t *d = (const esp_app_desc_t *)(b + off);
  if (d->magic_word != ESP_APP_DESC_MAGIC_WORD) return;
  char mon[4] = "";
  int day = 0, year = 0;
  if (sscanf(d->date, "%3s %d %d", mon, &day, &year) != 3) return;
  snprintf(out, cap, "%d %s %d %.5s", day, mon, year, d->time);
}

static esp_ota_img_states_t run_state(void) {
  esp_ota_img_states_t st = ESP_OTA_IMG_UNDEFINED;
  esp_ota_get_state_partition(esp_ota_get_running_partition(), &st);
  return st;
}
bool ota_on_trial(void) { return run_state() == ESP_OTA_IMG_PENDING_VERIFY; }

bool ota_machine_busy(char *why, size_t cap) {
  const bd_machine *m = bd_machine_state();     // read from another task: flags only, a stale value costs one retry
  if (m->link != BD_LINK_ONLINE) return false;  // machine off or unreachable: nothing can be running
  const char *w = m->brewing ? "a shot" : m->steaming || !strcmp(m->mode, "STEAM") ? "steam" : m->hot_water ? "hot water"
                : !strncmp(m->mode, "FLUSH", 5) ? "a flush" : NULL;
  if (w) snprintf(why, cap, "refused: %s is running\n", w);
  return w != NULL;
}

// the image being written (one at a time)
static struct {
  bool open;
  esp_ota_handle_t h;
  const esp_partition_t *part;
  uint32_t len, got, t0, last_log, flash_us;
} g_w;

// taken before anything is checked or erased, under g_umux: two writers (a catalogue install and, in debug builds, a
// push over the network) run on different tasks and must not both pass the "open" check
static bool g_w_claim;
static void w_release(void) { portENTER_CRITICAL(&g_umux); g_w_claim = false; portEXIT_CRITICAL(&g_umux); }
static bool open_claimed(uint32_t len, const uint8_t *first, size_t n, const char *version, const char *title,
                         const char *from, char *msg, size_t cap);
bool ota_open(uint32_t len, const uint8_t *first, size_t n, const char *version, const char *title, const char *from,
              char *msg, size_t cap) {
  portENTER_CRITICAL(&g_umux);
  const bool taken = g_w_claim;
  g_w_claim = true;
  portEXIT_CRITICAL(&g_umux);
  if (taken) return snprintf(msg, cap, "refused: another update is being written\n"), false;
  const bool ok = open_claimed(len, first, n, version, title, from, msg, cap);
  if (!g_w.open) w_release();                       // refused, or failed before / while writing the first block
  return ok;
}
static bool open_claimed(uint32_t len, const uint8_t *first, size_t n, const char *version, const char *title,
                         const char *from, char *msg, size_t cap) {
  if (ota_machine_busy(msg, cap)) return false;
  if (ota_on_trial())   // the way back must lead to a firmware that passed its trial
    return snprintf(msg, cap, "refused: the running firmware is still on trial (%lu s left); try again then\n",
                    (unsigned long)(trial_ms() < KEEP_AFTER_MS ? (KEEP_AFTER_MS - trial_ms()) / 1000 + 1 : 1)), false;
  const esp_partition_t *next = esp_ota_get_next_update_partition(NULL);
  if (!next || len < sizeof(esp_image_header_t) || len > next->size)
    return snprintf(msg, cap, "refused: image size %u (slot %u)\n", (unsigned)len, next ? (unsigned)next->size : 0), false;
  const esp_image_header_t *hd = (const esp_image_header_t *)first;   // an app image for this chip
  if (n < sizeof *hd || hd->magic != ESP_IMAGE_HEADER_MAGIC || hd->chip_id != CONFIG_IDF_FIRMWARE_CHIP_ID)
    return snprintf(msg, cap, "refused: not a firmware image for this chip (chip id %u, this is %u)\n",
                    n >= sizeof *hd ? (unsigned)hd->chip_id : 0, (unsigned)CONFIG_IDF_FIRMWARE_CHIP_ID), false;
  memset(&g_w, 0, sizeof g_w);
  g_w.t0 = clock_ms();
  // the image's flash is erased here in one go, in 64 KB blocks where aligned (sector by sector as the data arrives
  // took ~twice as long); with flash encryption on, the chip encrypts what is written
  const esp_err_t e = esp_ota_begin(next, len, &g_w.h);
  g_w.flash_us = (clock_ms() - g_w.t0) * 1000;
  if (e != ESP_OK) return snprintf(msg, cap, "failed to start: %s\n", esp_err_to_name(e)), false;
  char built[sizeof g_up.built];
  image_built(first, n, built, sizeof built);
  portENTER_CRITICAL(&g_umux);   // only copies inside (interrupts are off here)
  memcpy(g_up.built, built, sizeof built);
  snprintf(g_up.from, sizeof g_up.from, "%s", from ? from : "");
  snprintf(g_up.version, sizeof g_up.version, "%s", version ? version : "");
  snprintf(g_up.title, sizeof g_up.title, "%s", title ? title : "");
  portEXIT_CRITICAL(&g_umux);
  g_w.open = true;
  g_w.part = next;
  g_w.len = len;
  Log.printf("ota: writing %u bytes into %s%s%s\n", (unsigned)len, next->label, version && *version ? ", release " : "",
             version ? version : "");
  return ota_write(first, n, msg, cap);
}

void ota_abort(const char *why) {
  if (!g_w.open) return;
  esp_ota_abort(g_w.h);
  g_w.open = false;
  w_release();
  up_set(BD_UPDATE_STOPPED, g_w.got, g_w.len);
  const size_t n = strlen(why);
  Log.printf("ota: stopped after %u of %u bytes, nothing changed: %s%s", (unsigned)g_w.got, (unsigned)g_w.len, why,
             n && why[n - 1] == '\n' ? "" : "\n");
}

bool ota_write(const uint8_t *b, size_t n, char *msg, size_t cap) {
  if (!g_w.open) return snprintf(msg, cap, "write without an open image\n"), false;
  if (g_w.got + n > g_w.len) {
    snprintf(msg, cap, "more data than the image size (%u)\n", (unsigned)g_w.len);
    ota_abort(msg);
    return false;
  }
  const uint32_t w0 = clock_us();
  const esp_err_t e = esp_ota_write(g_w.h, b, n);
  g_w.flash_us += clock_us() - w0;
  if (e != ESP_OK) {
    snprintf(msg, cap, "write failed at %u: %s\n", (unsigned)g_w.got, esp_err_to_name(e));
    ota_abort(msg);
    return false;
  }
  g_w.got += n;
  up_set(BD_UPDATE_RECEIVING, g_w.got, g_w.len);
  if (clock_ms() - g_w.last_log > 5000) {
    g_w.last_log = clock_ms();
    Log.printf("ota: %u %%\n", (unsigned)((uint64_t)g_w.got * 100 / g_w.len));
  }
  return true;
}

bool ota_finish(char *msg, size_t cap) {
  if (!g_w.open) return snprintf(msg, cap, "finish without an open image\n"), false;
  if (g_w.got != g_w.len) {
    snprintf(msg, cap, "the image ended after %u of %u bytes; nothing changed\n", (unsigned)g_w.got, (unsigned)g_w.len);
    ota_abort(msg);
    return false;
  }
  const uint32_t c0 = clock_ms();
  esp_err_t e = esp_ota_end(g_w.h);                            // checks the whole image (segments, hash)
  g_w.open = false;                                            // esp_ota_end frees the handle either way
  w_release();
  if (e == ESP_OK) e = esp_ota_set_boot_partition(g_w.part);   // the next boot, on trial (rollback)
  const uint32_t check_ms = clock_ms() - c0;
  if (e != ESP_OK) {
    snprintf(msg, cap, "image check failed: %s; nothing changed\n", esp_err_to_name(e));
    up_set(BD_UPDATE_STOPPED, g_w.got, g_w.len);
    Log.printf("ota: %s", msg);
    return false;
  }
  up_set(BD_UPDATE_INSTALLED, g_w.len, g_w.len);
  if (g_up.title[0]) slot_note(g_w.part, g_up.title, g_up.version);   // for the start-up options
  snprintf(msg, cap, "installed into %s (%u bytes in %.1f s: flash %.1f s, image check %.1f s); restarting, kept if "
           "it runs properly for 60 s\n", g_w.part->label, (unsigned)g_w.len, (clock_ms() - g_w.t0) / 1000.0f,
           g_w.flash_us / 1e6f, check_ms / 1000.0f);
  Log.printf("ota: %s", msg);
  return true;
}

// ---- what each app slot holds (the start-up options name the previous firmware) --------------------------------
// NVS "core" / "slot_<label>" = "<title>|<version>|<elf>": written by a firmware when it starts (its own slot) and by
// an install (the slot it wrote); <elf> = the first 8 bytes of the image's ELF SHA-256 (app description), so a record
// left from an image that was replaced since (a USB flash, an older firmware's update) is not believed.
static void elf_hex(const esp_app_desc_t *d, char out[17]) {
  for (int i = 0; i < 8; i++) snprintf(out + 2 * i, 3, "%02x", d->app_elf_sha256[i]);
}
static void slot_note(const esp_partition_t *p, const char *title, const char *version) {
  esp_app_desc_t d;
  if (!p || esp_ota_get_partition_description(p, &d) != ESP_OK) return;
  char key[16], elf[17], val[80];
  snprintf(key, sizeof key, "slot_%s", p->label);
  elf_hex(&d, elf);
  snprintf(val, sizeof val, "%s|%s|%s", title, version, elf);
  char old[80];
  if (kv_get_str("core", key, old, sizeof old) && !strcmp(old, val)) return;   // unchanged: no flash write
  kv_set_str("core", key, val);
}
const char *ota_ui_title(const char *name) {   // a UI's name as people read it: "screen" is Brewdeck's own
  static char t[24];
  if (!strcmp(name, "screen")) return "Brewdeck";
  snprintf(t, sizeof t, "%s", name);
  if (t[0] >= 'a' && t[0] <= 'z') t[0] = (char)(t[0] - 'a' + 'A');
  return t;
}
void ota_note_running(const char *version) {
  slot_note(esp_ota_get_running_partition(), ota_ui_title(BD_UI.name), version);
}
bool ota_other_slot(char *out, size_t cap) {
  const esp_partition_t *o = esp_ota_get_next_update_partition(NULL);
  esp_app_desc_t d;
  esp_ota_img_states_t st = ESP_OTA_IMG_UNDEFINED;
  if (o) esp_ota_get_state_partition(o, &st);
  // the whole image is checked (segments, hash; ~0.2 s): a download that stopped part-way leaves a readable
  // description on an image that cannot start, and offering it would be a tap that does nothing
  esp_image_metadata_t md;
  const esp_partition_pos_t pos = {o ? o->address : 0, o ? o->size : 0};
  if (!o || esp_ota_get_partition_description(o, &d) != ESP_OK || st == ESP_OTA_IMG_INVALID ||
      st == ESP_OTA_IMG_ABORTED || esp_image_verify(ESP_IMAGE_VERIFY_SILENT, &pos, &md) != ESP_OK) {
    if (cap) out[0] = 0;
    return false;
  }
  char key[16], val[80], elf[17];
  snprintf(key, sizeof key, "slot_%s", o->label);
  elf_hex(&d, elf);
  char *t = val, *v = NULL, *e = NULL;
  if (kv_get_str("core", key, val, sizeof val) && (v = strchr(val, '|')) && (e = strchr(v + 1, '|'))) {
    *v++ = 0;
    *e++ = 0;
    if (!strcmp(e, elf)) {
      snprintf(out, cap, "%s %s", t, v);
      return true;
    }
  }
  // not recorded (installed by an older firmware or by USB): its version and build date ("Nov 30 2026")
  snprintf(out, cap, "%s, built %.6s %s", d.version, d.date, d.date + 7);
  return true;
}

void ota_restart(void) {
  wait_ms(2500);   // the screen shows "Update installed" for ~2 s; the last lines reach the log server
  esp_restart();
}

const char *ota_slot(void) {
  static char b[40];
  const esp_ota_img_states_t st = run_state();
  snprintf(b, sizeof b, "%s (%s)", esp_ota_get_running_partition()->label,
           st == ESP_OTA_IMG_PENDING_VERIFY ? "new, on trial" : st == ESP_OTA_IMG_VALID ? "kept" : "flashed by USB");
  return b;
}

static volatile uint32_t g_loop_ms = 0;
void ota_loop_alive(void) { g_loop_ms = clock_ms(); }

static void watch(void *) {
  for (;;) {
    vTaskDelay(pdMS_TO_TICKS(1000));
    const uint32_t now = clock_ms(), el = trial_ms(), loop = g_loop_ms;
    const bool loop_ok = loop && now - loop < 5000, wifi = net_wifi_up(NULL);
    const char *bad = (!loop && el > STALL_MS) || (loop && now - loop >= STALL_MS) ? "the UI loop stopped"
                    : el >= WIFI_WITHIN_MS && !wifi ? "no Wi-Fi within 3 min" : NULL;
    if (bad) {
      Log.printf("ota: the new firmware does not run properly (%s): going back to the previous one\n", bad);
      wait_ms(1500);
      esp_ota_mark_app_invalid_rollback_and_reboot();
      // only returns when there is nothing valid to go back to: keep this one (the trial would otherwise log every
      // second and refuse installs for good, and nothing else could start anyway)
      Log.println("ota: no previous firmware to go back to: this one is kept");
      esp_ota_mark_app_valid_cancel_rollback();
      vTaskDelete(NULL);
    }
    if (el >= KEEP_AFTER_MS && loop_ok && wifi) {
      esp_ota_mark_app_valid_cancel_rollback();
      Log.printf("ota: new firmware kept (%s ran properly for %u s)\n", esp_ota_get_running_partition()->label,
                 (unsigned)(el / 1000));
      vTaskDelete(NULL);
    }
  }
}

void ota_begin(void) {
  const esp_partition_t *run = esp_ota_get_running_partition();
  if (!ota_on_trial()) {
    Log.printf("ota: running %s\n", ota_slot());
    return;
  }
  g_trial_t0 = stamp_nz(clock_ms());
  Log.printf("ota: running new firmware in %s, on trial for 60 s\n", run->label);
  xTaskCreatePinnedToCore(watch, "ota_watch", 3072, NULL, 2, NULL, 0);
}

#ifdef BREWDECK_DEBUG_HTTP
#if __has_include("ota_token.h")
#include "ota_token.h"
#endif
#ifndef OTA_TOKEN
#define OTA_TOKEN ""
#endif

bool ota_receive(TcpConn &c, size_t len, const char *token, char *msg, size_t cap) {
  if (!OTA_TOKEN[0]) return snprintf(msg, cap, "refused: this build has no OTA_TOKEN (build.sh makes it)\n"), false;
  if (!token || strcmp(token, OTA_TOKEN) != 0) {
    Log.println("ota: refused a push with a wrong password");
    return snprintf(msg, cap, "refused: wrong password\n"), false;
  }
  static uint8_t buf[2048];   // not on the stack: the debug server's task has ~1.8 KB to spare (it overflowed)
  size_t got = 0;
  while (got < len) {
    const size_t want = len - got < sizeof buf ? len - got : sizeof buf;
    const size_t n = c.read(buf, want);
    if (!n) break;
    if (!got) {
      char from[16];
      c.peer_ip(from, sizeof from);   // outside any lock: peer_ip() waits on lwIP
      if (!ota_open(len, buf, n, "", "", from, msg, cap)) return false;
    } else if (!ota_write(buf, n, msg, cap)) {
      return false;
    }
    got += n;
  }
  if (got < len) {
    snprintf(msg, cap, "connection ended after %u of %u bytes; nothing changed\n", (unsigned)got, (unsigned)len);
    if (got) ota_abort(msg);
    else Log.printf("ota: %s", msg);
    return false;
  }
  return ota_finish(msg, cap);
}
#endif  // BREWDECK_DEBUG_HTTP
