// Menu > Display > Sound (only on a board with a speaker): the volume, and which of the core's sounds each moment makes
// (or none). Saved by ui_bridge.cpp through ui_on_sound. ui_sound_event() plays a moment's sound; the moments are
// detected where they happen (ui.cpp: Ready after a warm-up; brew.cpp: shot done; steam.cpp: steam at its set point;
// notices.cpp: each pressure-release countdown). Every change here plays what was picked, so it can be heard.
#include "../ui_int.h"

static const char *const SOUND_NAMES[1 + BD_SOUND_KINDS] = {"Off", "Beep", "Two beeps", "Chime", "Rising"};
static const char *const EVENT_NAMES[SE_N] = {"Machine ready", "Shot done", "Steam ready", "Pressure release"};
static int g_snd_vol = BD_SOUND_VOLUME_DEFAULT;    // 10-100 %, steps of 10
static uint8_t g_snd_ev[SE_N];                     // per moment: 0 = off, k + 1 = bd_sound_kind k
static void (*g_sound_cb)(int volume, const uint8_t *events) = NULL;
static lv_obj_t *g_vol_val, *g_ev_val[SE_N];

void ui_on_sound(void (*cb)(int volume, const uint8_t *events)) { g_sound_cb = cb; }
void ui_set_sound(int volume, const uint8_t *events) {
  if (volume >= 10 && volume <= 100) g_snd_vol = volume / 10 * 10;
  for (int i = 0; i < SE_N; i++) g_snd_ev[i] = events[i] <= BD_SOUND_KINDS ? events[i] : 0;
  bd_sound_volume(g_snd_vol);
}

void ui_sound_event(int ev) {
  if (ev < 0 || ev >= SE_N || !g_snd_ev[ev] || !bd_sound_available()) return;
  bd_log("ui: sound for %s", EVENT_NAMES[ev]);
  bd_sound((bd_sound_kind)(g_snd_ev[ev] - 1));
}

int sound_events_on(void) {
  int n = 0;
  for (int i = 0; i < SE_N; i++) n += g_snd_ev[i] != 0;
  return n;
}

void sound_refresh(void) {
  if (!g_vol_val) return;
  char b[8];
  snprintf(b, sizeof b, "%d %%", g_snd_vol);
  set_text(g_vol_val, b);
  for (int i = 0; i < SE_N; i++) {
    set_text(g_ev_val[i], SOUND_NAMES[g_snd_ev[i]]);
    set_tc(g_ev_val[i], g_snd_ev[i] ? COL_TEXT : COL_MUTED);
  }
}

static void sound_changed(void) {
  if (g_sound_cb) g_sound_cb(g_snd_vol, g_snd_ev);
  menu_refresh();
}
static void on_volume(lv_event_t *e) {             // user data: 0 = -, 1 = +; 10 % a step, 10-100 %; plays a sample
  const int v = g_snd_vol + ((int)(intptr_t)lv_event_get_user_data(e) ? 10 : -10);
  if (v < 10 || v > 100) return;
  g_snd_vol = v;
  bd_sound_volume(v);
  bd_sound(BD_SOUND_DOUBLE);
  sound_changed();
}
static void on_event_step(lv_event_t *e) {         // user data: moment * 2 + (0 previous, 1 next); stops at the ends
  const int k = (int)(intptr_t)lv_event_get_user_data(e), ev = k / 2;
  const int n = g_snd_ev[ev] + (k % 2 ? 1 : -1);
  if (n < 0 || n > BD_SOUND_KINDS) return;
  g_snd_ev[ev] = (uint8_t)n;
  if (n) bd_sound((bd_sound_kind)(n - 1));
  sound_changed();
}

// a row of the page: title left; returns the row
static lv_obj_t *sound_row(lv_obj_t *c, const char *title) {
  lv_obj_t *r = box(c, 0, 0, 752, DISP_ROW_H, COL_BG, 0);
  hairline(r, LV_BORDER_SIDE_BOTTOM);
  lv_obj_align(label(r, title, F_ROW, COL_TEXT), LV_ALIGN_LEFT_MID, 0, 0);
  return r;
}
// a 52 px stepper button like Display's: icon 0 = -, 1 = +, 2 = previous (chevron), 3 = next
static void step_btn(lv_obj_t *p, int icon, lv_event_cb_t cb, int k) {
  lv_obj_t *b = box(p, 0, 0, 52, 52, COL_CARD, RAD_CTRL);
  make_button(b, COL_CARD_PR);
  stepper_part(b);
  lv_obj_t *w = flex(b, LV_FLEX_FLOW_ROW, 0);
  lv_obj_center(w);
  if (icon == 0) icon_minus(w, COL_TEXT);
  else if (icon == 1) icon_plus(w, COL_TEXT);
  else if (icon == 3) icon_chevron_right(w, COL_TEXT);
  else {
    static const lv_point_t pts[] = {{10, 4}, {6, 8}, {10, 12}};
    line(icon_box(w, 16, 16), pts, 3, 2, COL_TEXT);
  }
  lv_obj_add_event_cb(b, cb, LV_EVENT_CLICKED, (void *)(intptr_t)k);
}
// a stepper card (240 x 52) at the right of a row: two buttons around a centred value; returns the value label
static lv_obj_t *stepper(lv_obj_t *row, int icon_prev, lv_event_cb_t cb, int k) {
  lv_obj_t *st = flex(row, LV_FLEX_FLOW_ROW, 0);
  lv_obj_set_flex_align(st, LV_FLEX_ALIGN_START, LV_FLEX_ALIGN_CENTER, LV_FLEX_ALIGN_CENTER);
  lv_obj_set_size(st, 240, 52);
  lv_obj_set_style_bg_color(st, COL_CARD, 0);
  lv_obj_set_style_bg_opa(st, LV_OPA_COVER, 0);
  lv_obj_set_style_radius(st, RAD_CTRL, 0);
  lv_obj_align(st, LV_ALIGN_RIGHT_MID, 0, 0);
  step_btn(st, icon_prev, cb, k * 2);
  lv_obj_t *v = label(st, "", F_ROW, COL_TEXT);
  lv_obj_set_width(v, 240 - 2 * 52);
  lv_obj_set_style_text_align(v, LV_TEXT_ALIGN_CENTER, 0);
  step_btn(st, icon_prev + 1, cb, k * 2 + 1);
  return v;
}

void build_sound_page(lv_obj_t *m) {
  lv_obj_t *pg = g_menu_page[MP_SOUND] = box(m, 24, 96, 752, 360, COL_BG, 0);
  tag(pg, "screen.sound");
  lv_obj_t *c = flex(pg, LV_FLEX_FLOW_COLUMN, 0);
  hairline(c, LV_BORDER_SIDE_TOP);
  g_vol_val = stepper(sound_row(c, "Volume"), 0, on_volume, 0);   // -/+, like Display's brightness
  // one stepper per moment: Off, or the sound it makes
  for (int i = 0; i < SE_N; i++) g_ev_val[i] = stepper(sound_row(c, EVENT_NAMES[i]), 2, on_event_step, i);
  lv_obj_set_hidden(pg, true);
}
