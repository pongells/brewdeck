// The menu (its layer, header and list), its Display, Scale and About pages, and the Interface pages.
#include "../ui_int.h"

// ---- menu -----------------------------------------------------------------------------------------------------------
// One column of rows that open a page; profiles and maintenance are left to the machine's web UI (one line under the
// list). Display: this screen's settings (saved by ui_bridge.cpp through ui_on_settings). Scale / Wi-Fi / About:
// status pages.
lv_obj_t *g_menu;              // the menu layer
static lv_obj_t *g_menu_title, *g_menu_back, *g_menu_main;
lv_obj_t *g_menu_page[MENU_PAGES];
int g_menu_cur = -1;           // the page shown, -1 = the menu list
int g_menu_entry = -1;         // page opened straight from the offline screen: its Back returns there
bool g_in_wifi_pages = false;  // menu open on Wi-Fi list / details / password / address: offline screen away
enum { MR_HISTORY, MR_SCALE, MR_DISPLAY, MR_WIFI, MR_INTERFACE, MR_ABOUT, MR_N };   // the main rows, top to bottom
static lv_obj_t *g_mrow_val[MR_N];                 // value text of each main row
static lv_obj_t *g_info[MENU_PAGES][7];            // status page values: [page][row]
static lv_obj_t *g_disp_val[2];                    // Display page: brightness, idle time
// Display page toggles: [0] idle clock Still / Bouncing, [1] splash at start On / Off
static lv_obj_t *g_disp_tog[2][2], *g_disp_tog_l[2][2];
static lv_obj_t *g_disp_sound, *g_disp_sound_v;   // Display: the Sound row (boards with a speaker) and its summary
static void (*g_settings_cb)(int bright, int idle_min, bool bounce, bool splash) = NULL;
bd_machine g_menu_live;
int g_menu_link = BD_LINK_CONNECTING;
static char g_sys_txt[3][64] = {"", "", ""};   // build (version + date), uptime (+ restart reason), memory
static char g_sys_ver[40] = "";                  // the firmware version, "" when not known
// Brewdeck's own releases (ui_set_release): the About page's version row gets an Install button while one is out
static int g_rel_state = BD_RELEASE_UNKNOWN;
static char g_rel_ver[16] = "", g_rel_err[48] = "";
static bool g_rel_installing = false;
static lv_obj_t *g_rel_btn, *g_rel_lbl;
static uint32_t g_rel_armed = 0;                 // lv_tick when Install was tapped once, 0 = not armed
static uint32_t g_rel_note_at = 0;               // lv_tick of a refusal shown in the row ("machine busy")
static const uint32_t REL_ARM_MS = 3000, REL_NOTE_MS = 4000;
static void on_rel_install(lv_event_t *e) {
  (void)e;
  if (!g_rel_armed) {                            // first tap: "Tap again" for 3 s (like Forget this network)
    g_rel_armed = stamp_nz(lv_tick_get());
    menu_refresh();
    return;
  }
  g_rel_armed = 0;
  const bd_result r = bd_release_install();      // OK: the update page takes over (BD_EV_UPDATE)
  if (r == BD_ERR_BUSY) {
    snprintf(g_rel_err, sizeof g_rel_err, "Not while the machine is busy");
    g_rel_note_at = stamp_nz(lv_tick_get());
  }
  bd_log("ui: install %s: %s", g_rel_ver, r == BD_OK ? "started" : r == BD_ERR_BUSY ? "machine busy" : "not available");
  menu_refresh();
}
// Interface pages (menu row "Interface"): the interfaces of the newest release (bd_ui_catalog), each with a picture of
// its Ready screen (bd_ui_preview, copied here: the core's copy lasts one tick); a row opens its details, Install is
// only there (tap, then "Tap again" within 3 s)
static const int IF_ROWS = BD_MAX_UIS, PV_W = 320, PV_H = 192, TH_W = 160, TH_H = 96;
static lv_obj_t *g_if_row[IF_ROWS], *g_if_title[IF_ROWS], *g_if_state[IF_ROWS], *g_if_about[IF_ROWS];
static lv_obj_t *g_if_thumb[IF_ROWS], *g_if_empty, *g_if_check;   // g_if_check: "Check now", while the list is empty
static uint16_t *g_if_px[IF_ROWS], *g_if_th[IF_ROWS];   // our copies: 320 x 192 each picture, the 160 x 96 thumbnail
static int g_if_nf[IF_ROWS];                     // pictures in g_if_px: Ready, then brewing and steam if the release has them
static lv_image_dsc_t g_if_tdsc[IF_ROWS], g_ifd_dsc;
static char g_if_ver[16];                        // the release the copies belong to
static int g_if_sel = -1;                        // the entry the details page shows
static lv_obj_t *g_ifd_img, *g_ifd_about, *g_ifd_size, *g_ifd_state, *g_ifd_btn, *g_ifd_btn_lbl;
static const int IFD_PICS = 3;
static lv_obj_t *g_ifd_tog, *g_ifd_seg[IFD_PICS], *g_ifd_seg_l[IFD_PICS];   // Ready | Brewing | Steam under the picture
static int g_ifd_pic = 0;                        // the picture shown
static uint32_t g_ifd_armed = 0;                 // lv_tick of the first Install tap, 0 = not armed
static char g_ifd_title[24];

static void dsc_init(lv_image_dsc_t *d, const uint16_t *px, int w, int h) {
  memset(d, 0, sizeof *d);
  d->header.magic = LV_IMAGE_HEADER_MAGIC;
  d->header.cf = LV_COLOR_FORMAT_RGB565;
  d->header.w = w;
  d->header.h = h;
  d->header.stride = w * 2;
  d->data = (const uint8_t *)px;
  d->data_size = (uint32_t)(w * h * 2);
}
// the details page's picture: the chosen one of the selected entry, and the toggle for the pictures it has
static void ifd_show_pic(void) {
  if (!g_ifd_tog) return;                        // the page is not built yet
  const int k = g_if_sel, n = k >= 0 && k < IF_ROWS && g_if_px[k] ? g_if_nf[k] : 0;
  if (g_ifd_pic >= n) g_ifd_pic = 0;
  if (n) {
    dsc_init(&g_ifd_dsc, g_if_px[k] + g_ifd_pic * PV_W * PV_H, PV_W, PV_H);
    lv_image_set_src(g_ifd_img, &g_ifd_dsc);
  } else {
    lv_image_set_src(g_ifd_img, NULL);
  }
  set_hidden(g_ifd_tog, n < 2);
  for (int i = 0; i < IFD_PICS; i++) {
    set_hidden(g_ifd_seg[i], i >= n);
    lv_obj_set_style_bg_opa(g_ifd_seg[i], i == g_ifd_pic ? LV_OPA_COVER : LV_OPA_TRANSP, 0);
    set_tc(g_ifd_seg_l[i], i == g_ifd_pic ? COL_TEXT : COL_MUTED);
  }
}
static void on_ifd_seg(lv_event_t *e) {
  g_ifd_pic = (int)(intptr_t)lv_event_get_user_data(e);
  ifd_show_pic();
}
// takes the core's pictures of entry k once they are there: a copy, and a thumbnail of the first (2 x 2 averages)
static void if_take_preview(int k, const char *name) {
  if (g_if_px[k]) return;
  const bd_picture *p = bd_ui_preview(name);    // asking starts the download
  if (!p || p->w != PV_W || p->h != PV_H || p->frames < 1) return;
  const int nf = p->frames < IFD_PICS ? p->frames : IFD_PICS;
  g_if_px[k] = (uint16_t *)bd_alloc((size_t)nf * PV_W * PV_H * 2, BD_MEM_PSRAM);
  g_if_th[k] = (uint16_t *)bd_alloc(TH_W * TH_H * 2, BD_MEM_PSRAM);
  if (!g_if_px[k] || !g_if_th[k]) {
    bd_free(g_if_px[k]);
    bd_free(g_if_th[k]);
    g_if_px[k] = g_if_th[k] = NULL;
    return;
  }
  memcpy(g_if_px[k], p->px, (size_t)nf * PV_W * PV_H * 2);
  g_if_nf[k] = nf;
  for (int y = 0; y < TH_H; y++)
    for (int x = 0; x < TH_W; x++) {
      const uint16_t *s = g_if_px[k] + 2 * y * PV_W + 2 * x;
      const uint16_t q[4] = {s[0], s[1], s[PV_W], s[PV_W + 1]};
      int r = 0, g = 0, b = 0;
      for (int i = 0; i < 4; i++) { r += q[i] >> 11; g += (q[i] >> 5) & 63; b += q[i] & 31; }
      g_if_th[k][y * TH_W + x] = (uint16_t)((r / 4) << 11 | (g / 4) << 5 | (b / 4));
    }
  dsc_init(&g_if_tdsc[k], g_if_th[k], TH_W, TH_H);
  lv_image_set_src(g_if_thumb[k], &g_if_tdsc[k]);
  if (g_if_sel == k) ifd_show_pic();
}
static void if_forget_previews(void) {           // another release: other pictures
  for (int k = 0; k < IF_ROWS; k++) {
    lv_image_set_src(g_if_thumb[k], NULL);
    bd_free(g_if_px[k]);
    bd_free(g_if_th[k]);
    g_if_px[k] = g_if_th[k] = NULL;
    g_if_nf[k] = 0;
  }
  ifd_show_pic();
}
static bool g_pull_moved;                        // this press is a drag: no row opens (pull down to check)
static void on_if_row(lv_event_t *e) {
  if (g_pull_moved) return;                       // a drag (pull down), not a tap
  g_if_sel = (int)(intptr_t)lv_event_get_user_data(e);
  g_ifd_armed = 0;
  const bd_catalog *c = bd_ui_catalog();
  if (g_if_sel >= c->n) return;
  snprintf(g_ifd_title, sizeof g_ifd_title, "%s", c->ui[g_if_sel].title);
  g_ifd_pic = 0;
  ifd_show_pic();
  menu_show_page(MP_IFACE_DETAIL);
}
static void on_ifd_install(lv_event_t *e) {
  (void)e;
  const bd_catalog *c = bd_ui_catalog();
  if (g_if_sel < 0 || g_if_sel >= c->n) return;
  if (!g_ifd_armed) {                            // first tap: "Tap again" for 3 s
    g_ifd_armed = stamp_nz(lv_tick_get());
    menu_refresh();
    return;
  }
  g_ifd_armed = 0;
  const bd_result r = bd_ui_install(c->ui[g_if_sel].name);   // OK: the update page takes over (BD_EV_UPDATE)
  if (r == BD_ERR_BUSY) {
    snprintf(g_rel_err, sizeof g_rel_err, "Not while the machine is busy");
    g_rel_note_at = stamp_nz(lv_tick_get());
  }
  bd_log("ui: switch to interface \"%s\": %s", c->ui[g_if_sel].name,
         r == BD_OK ? "started" : r == BD_ERR_BUSY ? "machine busy" : "not available");
  menu_refresh();
}
static void on_if_check(lv_event_t *e) {
  (void)e;
  bd_release_check();                            // the state goes to CHECKING, which hides the button
  bd_log("ui: release check from the Interface page");
}
// pull down to check (the list at its top), as on phones: the list follows the finger with growing resistance over a
// spinner whose arc grows; let go past PULL_ARM px and the list holds there with the arc spinning until the check has
// answered (at least PULL_MIN_MS), then slides back; let go earlier and it slides back at once. A pull never opens a row.
enum { PS_IDLE, PS_PULL, PS_CHECK, PS_BACK };
static const int PULL_ARM = 56, PULL_ROOM = 140, PULL_K = 160, SPIN_D = 28;
static const uint32_t PULL_MIN_MS = 600, PULL_NO_START_MS = 1500, PULL_MAX_MS = 35000, PULL_BACK_MS = 220;
static lv_obj_t *g_if_list, *g_if_spin;
static lv_point_t g_pull_p0;
static int g_pull_st = PS_IDLE, g_pull_off;
static bool g_pull_saw;                          // CHECKING came after the pull
static uint32_t g_pull_t0;
static void pull_set(int off) {                  // the list (and Check now) down by off px, the spinner in the gap
  g_pull_off = off;
  lv_obj_set_style_translate_y(g_if_list, off, 0);
  lv_obj_set_style_translate_y(g_if_check, off, 0);
  lv_obj_set_y(g_if_spin, LV_MAX(off / 2 - SPIN_D / 2, 4));
  set_hidden(g_if_spin, off < 8);
  lv_obj_invalidate(g_if_spin);
}
static void pull_anim_cb(void *, int32_t v) { pull_set((int)v); }
static void pull_anim_done(lv_anim_t *) { g_pull_st = PS_IDLE; }
static void pull_back(void) {
  if (g_pull_off == 0) { g_pull_st = PS_IDLE; return; }   // a plain tap: nothing to slide back (a pull can start at once)
  g_pull_st = PS_BACK;
  lv_anim_t a;
  lv_anim_init(&a);
  lv_anim_set_exec_cb(&a, pull_anim_cb);
  lv_anim_set_values(&a, g_pull_off, 0);
  lv_anim_set_duration(&a, PULL_BACK_MS);
  lv_anim_set_path_cb(&a, lv_anim_path_ease_out);
  lv_anim_set_completed_cb(&a, pull_anim_done);
  lv_anim_start(&a);
}
static bool pointer_down(void) {
  for (lv_indev_t *in = lv_indev_get_next(NULL); in; in = lv_indev_get_next(in))
    if (lv_indev_get_type(in) == LV_INDEV_TYPE_POINTER && lv_indev_get_state(in) == LV_INDEV_STATE_PRESSED) return true;
  return false;
}
static void on_pull_tick(lv_timer_t *) {         // while checking: spin; end once the check answered
  // a pull whose release never reached the list (the page was hidden mid-drag: steam, idle, screen-off) slides back
  if (g_pull_st == PS_PULL && !pointer_down()) { pull_back(); return; }
  if (g_pull_st != PS_CHECK) return;
  lv_obj_invalidate(g_if_spin);
  const uint32_t el = lv_tick_elaps(g_pull_t0);
  const bool checking = g_rel_state == BD_RELEASE_CHECKING;
  g_pull_saw |= checking;
  if ((g_pull_saw && !checking && el >= PULL_MIN_MS) || (!g_pull_saw && el >= PULL_NO_START_MS) || el >= PULL_MAX_MS)
    pull_back();
}
static void spin_draw(lv_event_t *e) {
  lv_obj_t *o = (lv_obj_t *)lv_event_get_current_target(e);
  lv_area_t a;
  lv_obj_get_coords(o, &a);
  const lv_point_t c = {(a.x1 + a.x2) / 2, (a.y1 + a.y2) / 2};
  lv_draw_arc_dsc_t d;
  lv_draw_arc_dsc_init(&d);
  d.width = 3;
  d.rounded = 1;
  int a0 = 270, a1;
  if (g_pull_st == PS_CHECK || (g_pull_st == PS_BACK && g_pull_saw)) {   // spinning: a 270 degree arc going round
    a0 = (int)(lv_tick_get() * 360 / 900 % 360);
    a1 = a0 + 270;
    d.color = COL_TEXT;
  } else {                                       // pulling: grows to a full ring at PULL_ARM
    const int pct = LV_MIN(g_pull_off * 100 / PULL_ARM, 100);
    a1 = a0 + pct * 330 / 100;
    d.color = pct >= 100 ? COL_TEXT : COL_MUTED;
  }
  if (a1 > a0) darc(lv_event_get_layer(e), &d, &c, SPIN_D / 2 - 2, a0 % 360, a1 % 360);   // LVGL wraps past 360
}
static void on_if_pull(lv_event_t *e) {
  const lv_event_code_t code = lv_event_get_code(e);
  lv_indev_t *in = lv_indev_active();
  if (!in) return;
  lv_point_t p;
  lv_indev_get_point(in, &p);
  if (code == LV_EVENT_PRESSED) {
    g_pull_moved = false;
    if (g_pull_st != PS_IDLE) return;
    g_pull_p0 = p;
    g_pull_saw = false;
    g_pull_st = lv_obj_get_scroll_y(g_if_list) <= 0 ? PS_PULL : PS_IDLE;
  } else if (code == LV_EVENT_PRESSING) {
    const int dy = p.y - g_pull_p0.y, dx = LV_ABS(p.x - g_pull_p0.x);
    if (!g_pull_moved && (LV_ABS(dy) > 12 || dx > 12)) {   // a drag: the row under the finger is not pressed
      g_pull_moved = true;
      lv_obj_t *t = lv_indev_get_active_obj();
      if (t && t != g_if_list) lv_obj_remove_state(t, LV_STATE_PRESSED);
    }
    if (g_pull_st != PS_PULL) return;
    const int d = dy > 0 && dx < dy ? dy : 0;
    pull_set(PULL_ROOM * d / (d + PULL_K));      // resistance: 80 px -> 46, 120 -> 60, 200 -> 77
  } else if (code == LV_EVENT_RELEASED || code == LV_EVENT_PRESS_LOST) {
    if (g_pull_st != PS_PULL) return;
    if (code == LV_EVENT_RELEASED && g_pull_off >= PULL_ARM) {
      g_pull_st = PS_CHECK;
      g_pull_saw = false;
      g_pull_t0 = lv_tick_get();
      pull_set(PULL_ARM);
      bd_release_check();
      bd_log("ui: release check (pulled down on the Interface page)");
    } else pull_back();
  }
}
static void if_refresh(void) {
  if (!g_if_empty) return;
  const bd_catalog *c = bd_ui_catalog();
  if (strcmp(g_if_ver, c->version)) {
    if_forget_previews();
    snprintf(g_if_ver, sizeof g_if_ver, "%s", c->version);
  }
  const bool shown = g_menu_cur == MP_INTERFACE || g_menu_cur == MP_IFACE_DETAIL;
  for (int k = 0; k < IF_ROWS; k++) {
    const bool on = k < c->n;
    set_hidden(g_if_row[k], !on);
    if (!on) continue;
    const bd_ui_entry *u = &c->ui[k];
    set_text(g_if_title[k], u->title);
    set_text(g_if_about[k], u->about);
    set_text(g_if_state[k], u->current ? "Running" : "");
    if (shown && u->has_preview) if_take_preview(k, u->name);   // only while shown: the download is on demand
  }
  // before the first check (90 s after the start) the core has one scheduled: "Looking" too
  const char *empty = c->n ? NULL
                    : g_rel_state == BD_RELEASE_FAILED ? "Could not reach the release list. The screen tries again later."
                    : g_rel_state == BD_RELEASE_CURRENT ? "The newest release has no list of interfaces."
                    : "Looking for the newest release...";
  set_hidden(g_if_empty, !empty);
  if (empty) set_text(g_if_empty, empty);
  set_hidden(g_if_check, !empty || g_rel_state == BD_RELEASE_CHECKING);
  // details
  if (g_if_sel < 0 || g_if_sel >= c->n) return;
  if (g_ifd_armed && lv_tick_elaps(g_ifd_armed) > REL_ARM_MS) g_ifd_armed = 0;
  if (g_rel_note_at && lv_tick_elaps(g_rel_note_at) > REL_NOTE_MS) { g_rel_note_at = 0; g_rel_err[0] = 0; }
  const bd_ui_entry *u = &c->ui[g_if_sel];
  char b[64];
  set_text(g_ifd_about, u->about[0] ? u->about : "");
  snprintf(b, sizeof b, "%.1f MB \xC2\xB7 %s", u->size / 1048576.0, c->version);
  set_text(g_ifd_size, b);
  const bool can = !u->current && !g_rel_installing;
  set_hidden(g_ifd_btn, !can);
  set_text(g_ifd_state, u->current ? "Running now" : g_rel_err[0] ? g_rel_err : "");
  set_tc(g_ifd_state, u->current ? COL_GREEN : COL_WARN);
  set_bg(g_ifd_btn, g_ifd_armed ? COL_WARN_BG : COL_CARD);
  set_tc(g_ifd_btn_lbl, g_ifd_armed ? COL_WARN : COL_TEXT);
  set_text(g_ifd_btn_lbl, g_ifd_armed ? "Tap again to install" : "Install");
}
static void build_interface_page(void) {
  // the list: one 112 px row per interface (thumbnail, title, one line), the note at the bottom
  lv_obj_t *pg = g_menu_page[MP_INTERFACE] = box(g_menu, 24, 96, 752, 360, COL_BG, 0);
  tag(pg, "screen.interface");
  g_if_spin = box(pg, (752 - SPIN_D) / 2, 4, SPIN_D, SPIN_D, COL_BG, 0);   // behind the list: pull down to check
  lv_obj_set_style_bg_opa(g_if_spin, LV_OPA_TRANSP, 0);
  lv_obj_add_event_cb(g_if_spin, spin_draw, LV_EVENT_DRAW_MAIN, NULL);
  set_hidden(g_if_spin, true);
  lv_timer_create(on_pull_tick, 33, NULL);
  lv_obj_t *c = g_if_list = flex(pg, LV_FLEX_FLOW_COLUMN, 0);
  lv_obj_set_size(c, 752, 304);
  lv_obj_set_scrollable(c, true);    // more interfaces than fit: the list scrolls
  lv_obj_set_clickable(c, true);     // pull down to check (rows pass their presses up)
  lv_obj_set_scroll_elastic(c, false);      // no bounce of its own under the pull,
  lv_obj_set_scroll_chain_ver(c, false);    // and nothing behind it scrolls instead
  lv_obj_add_event_cb(c, on_if_pull, LV_EVENT_ALL, NULL);
  tag(c, "list.interface");
  hairline(c, LV_BORDER_SIDE_TOP);
  static const char *const ROW_TAG[2] = {"row.interface.0", "row.interface.1"};
  for (int k = 0; k < IF_ROWS; k++) {
    lv_obj_t *r = g_if_row[k] = box(c, 0, 0, 752, 112, COL_BG, 0);
    hairline(r, LV_BORDER_SIDE_BOTTOM);
    make_button(r, COL_CARD);
    lv_obj_set_event_bubble(r, true);   // presses reach the list too (pull down to check)
    lv_obj_add_event_cb(r, on_if_row, LV_EVENT_CLICKED, (void *)(intptr_t)k);
    if (k < 2) tag(r, ROW_TAG[k]);
    lv_obj_t *frame = box(r, 0, 8, TH_W, TH_H, COL_CARD, RAD_INNER);   // grey until the picture is there
    lv_obj_set_style_clip_corner(frame, true, 0);
    lv_obj_set_style_border_width(frame, 1, 0);   // a dark interface on the dark page still has an edge
    lv_obj_set_style_border_color(frame, COL_BORDER, 0);
    lv_obj_set_style_border_post(frame, true, 0);
    lv_obj_set_clickable(frame, false);
    g_if_thumb[k] = lv_image_create(frame);
    lv_obj_set_pos(g_if_thumb[k], 0, 0);
    g_if_title[k] = label(r, "", F_ROW_B, COL_TEXT);
    lv_obj_set_pos(g_if_title[k], TH_W + 20, 24);
    g_if_about[k] = label(r, "", F_TEXT, COL_MUTED);
    lv_label_set_long_mode(g_if_about[k], LV_LABEL_LONG_MODE_WRAP);
    lv_obj_set_width(g_if_about[k], 752 - TH_W - 20 - 120);
    lv_obj_set_pos(g_if_about[k], TH_W + 20, 54);
    g_if_state[k] = label(r, "", F_TEXT, COL_GREEN);
    lv_obj_align(g_if_state[k], LV_ALIGN_RIGHT_MID, -28, 0);
    lv_obj_t *ch = icon_box(r, 16, 16);
    lv_obj_align(ch, LV_ALIGN_RIGHT_MID, 0, 0);
    icon_chevron_right(ch, COL_MUTED);
    lv_obj_set_hidden(r, true);
  }
  g_if_empty = label(c, "", F_TEXT, COL_MUTED);
  lv_obj_set_style_pad_top(g_if_empty, 16, 0);
  g_if_check = box(pg, 0, 0, 200, 52, COL_GOLD, RAD_CTRL);    // like the offline screen's main button
  lv_obj_align(g_if_check, LV_ALIGN_TOP_MID, 0, 72);           // under the message (centred)
  make_button(g_if_check, COL_GOLD_PR);
  lv_obj_add_event_cb(g_if_check, on_if_check, LV_EVENT_CLICKED, NULL);
  tag(g_if_check, "action.interface_check");
  lv_obj_center(label(g_if_check, "Check now", F_TEXT_B, COL_BG));
  set_hidden(g_if_check, true);
  lv_obj_t *n = label(pg, "Tap one to see it. To go back after installing another, hold the screen for 5 s while it "
                          "starts.", F_TEXT, COL_MUTED);
  lv_label_set_long_mode(n, LV_LABEL_LONG_MODE_WRAP);
  lv_obj_set_width(n, 752);
  lv_obj_align(n, LV_ALIGN_BOTTOM_LEFT, 0, -4);

  // the details: the picture at full size with a toggle under it for its other pictures (brewing, steam), the
  // description, size and release, Install (or "Running now")
  lv_obj_t *d = g_menu_page[MP_IFACE_DETAIL] = box(g_menu, 24, 96, 752, 360, COL_BG, 0);
  tag(d, "screen.interface_detail");
  lv_obj_t *frame = box(d, 0, 0, PV_W, PV_H, COL_CARD, RAD_CARD);
  lv_obj_set_style_clip_corner(frame, true, 0);
  lv_obj_set_style_border_width(frame, 1, 0);
  lv_obj_set_style_border_color(frame, COL_BORDER, 0);
  lv_obj_set_style_border_post(frame, true, 0);
  g_ifd_img = lv_image_create(frame);
  lv_obj_set_pos(g_ifd_img, 0, 0);
  g_ifd_tog = flex(d, LV_FLEX_FLOW_ROW, 2);     // like the shot review's Target | Previous
  lv_obj_set_pos(g_ifd_tog, 0, PV_H + 12);
  lv_obj_set_size(g_ifd_tog, PV_W, 54);
  lv_obj_set_style_pad_all(g_ifd_tog, 3, 0);
  lv_obj_set_style_radius(g_ifd_tog, RAD_CTRL, 0);
  lv_obj_set_style_bg_opa(g_ifd_tog, LV_OPA_COVER, 0);
  lv_obj_set_style_bg_color(g_ifd_tog, COL_WELL, 0);
  static const char *pics[IFD_PICS] = {"Ready", "Brewing", "Steam"};
  static const char *tags[IFD_PICS] = {"action.interface_pic_ready", "action.interface_pic_brewing",
                                       "action.interface_pic_steam"};
  for (int i = 0; i < IFD_PICS; i++) {
    g_ifd_seg[i] = flex(g_ifd_tog, LV_FLEX_FLOW_ROW, 0);
    lv_obj_set_flex_align(g_ifd_seg[i], LV_FLEX_ALIGN_CENTER, LV_FLEX_ALIGN_CENTER, LV_FLEX_ALIGN_CENTER);
    lv_obj_set_height(g_ifd_seg[i], 48);
    lv_obj_set_flex_grow(g_ifd_seg[i], 1);
    lv_obj_set_style_radius(g_ifd_seg[i], RAD_INNER, 0);
    lv_obj_set_style_bg_color(g_ifd_seg[i], COL_PK_BTN, 0);
    lv_obj_set_clickable(g_ifd_seg[i], true);
    lv_obj_add_event_cb(g_ifd_seg[i], on_ifd_seg, LV_EVENT_CLICKED, (void *)(intptr_t)i);
    tag(g_ifd_seg[i], tags[i]);
    g_ifd_seg_l[i] = label(g_ifd_seg[i], pics[i], F_TEXT_B, COL_MUTED);
  }
  set_hidden(g_ifd_tog, true);
  g_ifd_about = label(d, "", F_TEXT, COL_TEXT);
  lv_label_set_long_mode(g_ifd_about, LV_LABEL_LONG_MODE_WRAP);
  lv_obj_set_width(g_ifd_about, 752 - PV_W - 24);
  lv_obj_set_pos(g_ifd_about, PV_W + 24, 0);
  g_ifd_size = label(d, "", F_TEXT, COL_MUTED);
  lv_obj_set_pos(g_ifd_size, PV_W + 24, 120);
  g_ifd_state = label(d, "", F_TEXT, COL_GREEN);
  lv_obj_set_pos(g_ifd_state, PV_W + 24, 152);
  g_ifd_btn = box(d, PV_W + 24, PV_H - 52, 260, 52, COL_CARD, RAD_CTRL);
  make_button(g_ifd_btn, COL_CARD_PR);
  lv_obj_add_event_cb(g_ifd_btn, on_ifd_install, LV_EVENT_CLICKED, NULL);
  tag(g_ifd_btn, "action.interface_install");
  g_ifd_btn_lbl = label(g_ifd_btn, "Install", F_TEXT_B, COL_TEXT);
  lv_obj_center(g_ifd_btn_lbl);
  lv_obj_t *n2 = label(d, "Installing it restarts the screen with this interface; your Wi-Fi and machine stay set, and "
                          "it keeps its own settings. To go back, hold the screen for 5 s while it starts.", F_TEXT,
                       COL_MUTED);
  lv_label_set_long_mode(n2, LV_LABEL_LONG_MODE_WRAP);
  lv_obj_set_width(n2, 752);
  lv_obj_align(n2, LV_ALIGN_BOTTOM_LEFT, 0, -4);
}

void ui_set_release(int state, const char *version, bool installing, const char *error) {
  g_rel_state = state;
  snprintf(g_rel_ver, sizeof g_rel_ver, "%s", version ? version : "");
  g_rel_installing = installing;
  if (!g_rel_note_at) snprintf(g_rel_err, sizeof g_rel_err, "%s", error ? error : "");
  if (state == BD_RELEASE_AVAILABLE) ntc_release(g_rel_ver);
  menu_refresh();
}
static const int IDLE_OPTS[] = {0, 1, 2, 5, 10, 20, 30, 60};
static const char *const PAGE_NAMES[MENU_PAGES] = {"Display", "Scale", "Wi-Fi", "About", "", "", "Machine address",
                                                     "Shot history",
                                                     "Interface", "", "Sound"};

void ui_on_settings(void (*cb)(int bright, int idle_min, bool bounce, bool splash)) { g_settings_cb = cb; }
void ui_set_settings(int bright, int idle_min, bool bounce, bool splash) {
  g_splash_on = splash;
  if (bright >= 20 && bright <= 100) g_bright = bright;
  if (idle_min >= 0 && idle_min <= 60) g_idle_min = idle_min;
  g_idle_bounce = bounce;
  bl_set(g_bright);
}
void ui_set_sysinfo(const char *build, const char *version, const char *uptime, const char *memory) {
  // the compiler's "Nov  5 2026 00:40:12" as "5 Nov 2026, 00:40", after the version when there is one
  char mon[4], when[40]; int day, year, hh, mm;
  const bool emu = !strncmp(build, "emulator ", 9);
  if (sscanf(build + (emu ? 9 : 0), "%3s %d %d %d:%d", mon, &day, &year, &hh, &mm) == 5)
    snprintf(when, sizeof when, "%s%d %s %d, %02d:%02d", emu ? "emulator " : "", day, mon, year, hh, mm);
  else snprintf(when, sizeof when, "%s", build);
  snprintf(g_sys_ver, sizeof g_sys_ver, "%s", version ? version : "");
  if (g_sys_ver[0]) snprintf(g_sys_txt[0], sizeof g_sys_txt[0], "%s \xC2\xB7 %s", g_sys_ver, when);
  else snprintf(g_sys_txt[0], sizeof g_sys_txt[0], "%s", when);
  snprintf(g_sys_txt[1], sizeof g_sys_txt[1], "%s", uptime);
  snprintf(g_sys_txt[2], sizeof g_sys_txt[2], "%s", memory);
}

static const char *scale_kind_text(const bd_machine *d) {
  switch (d->scale_type) {
    case BD_SCALE_BT: return "Bluetooth";
    case BD_SCALE_WIRED: return "Wired";
    case BD_SCALE_PREDICTIVE: return "Predictive (no scale)";
    default: return "Unknown";
  }
}

void menu_refresh(void) {
  char b[64];
  const bd_machine *d = &g_menu_live;
  const bool on = g_menu_link == BD_LINK_ONLINE;
  set_text(g_mrow_val[MR_SCALE], !on ? "Unknown" : d->scale_type == BD_SCALE_PREDICTIVE ? "Predictive"
                                       : d->scale_present ? "Connected" : "Not connected");
  if (g_idle_min) snprintf(b, sizeof b, "%d %%, dims after %d min", g_bright, g_idle_min);
  else snprintf(b, sizeof b, "%d %%, always on", g_bright);
  set_text(g_mrow_val[MR_DISPLAY], b);
  set_text(g_mrow_val[MR_WIFI], g_wifi_ssid[0] ? g_wifi_ssid : "Not connected");
  {
    // build date ("15 Nov 2026, ..." / "emulator 15 Nov 2026, ...") -> "Built 15 Nov"
    char mon[4] = "";
    int day = 0;
    const char *bd = g_sys_txt[0];
    if (!strncmp(bd, "emulator ", 9)) bd += 9;
    const bool rel = g_rel_state == BD_RELEASE_AVAILABLE;
    set_tc(g_mrow_val[MR_ABOUT], rel ? COL_BLUE : COL_MUTED);
    if (rel) snprintf(b, sizeof b, "Update available");
    else if (g_upd_known) snprintf(b, sizeof b, "Machine update available");
    else if (g_sys_ver[0]) snprintf(b, sizeof b, "%s", g_sys_ver);
    else if (sscanf(bd, "%d %3s", &day, mon) == 2 || sscanf(bd, "%3s %d", mon, &day) == 2)
      snprintf(b, sizeof b, "Built %d %s", day, mon);
    else snprintf(b, sizeof b, "Screen firmware");
    set_text(g_mrow_val[MR_ABOUT], b);
  }
  {                                               // Interface: the running one's title
    const bd_catalog *c = bd_ui_catalog();
    const char *t = "Brewdeck";
    for (int k = 0; k < c->n; k++) if (c->ui[k].current) t = c->ui[k].title;
    set_text(g_mrow_val[MR_INTERFACE], t);
  }
  if_refresh();
  if (g_hx_ok && g_hx->n > 0) {                   // newest stored shot
    char w[32];
    fmt_when(g_hx->e[0].ts, w, sizeof w);
    snprintf(b, sizeof b, "Latest %s", w);
    set_text(g_mrow_val[MR_HISTORY], b);
  } else set_text(g_mrow_val[MR_HISTORY], on ? "Loading..." : "Unknown");
  // Display
  snprintf(b, sizeof b, "%d %%", g_bright);
  set_text(g_disp_val[0], b);
  if (g_idle_min) snprintf(b, sizeof b, "%d min", g_idle_min); else snprintf(b, sizeof b, "Off");
  set_text(g_disp_val[1], b);
  // toggles (like the review's): idle clock Still / Bouncing, splash On / Off
  for (int t = 0; t < 2; t++)
    for (int i = 0; i < 2; i++) {
      const bool on = t == 0 ? (i == 1) == g_idle_bounce : (i == 0) == g_splash_on;
      lv_obj_set_style_bg_opa(g_disp_tog[t][i], on ? LV_OPA_COVER : LV_OPA_TRANSP, 0);
      set_tc(g_disp_tog_l[t][i], on ? COL_TEXT : COL_MUTED);
    }
  // Sound
  if (g_disp_sound_v) {
    const int n = sound_events_on();
    if (n) snprintf(b, sizeof b, "%d on", n); else snprintf(b, sizeof b, "Off");
    set_text(g_disp_sound_v, b);
  }
  sound_refresh();
  // Scale
  set_text(g_info[MP_SCALE][0], on ? scale_kind_text(d) : "Unknown");
  set_text(g_info[MP_SCALE][1], !on ? "Unknown" : d->scale_present ? "Connected" : "Not connected");
  if (on && d->scale_present && d->scale_type != BD_SCALE_PREDICTIVE) snprintf(b, sizeof b, "%.1f g", d->weight);
  else snprintf(b, sizeof b, "-");
  set_text(g_info[MP_SCALE][2], b);
  set_text(g_info[MP_SCALE][3], "Automatic at the start of a shot");
  // Wi-Fi
  set_text(g_info[MP_WIFI_DETAILS][0], g_wifi_ssid[0] ? g_wifi_ssid : "Not connected");
  if (g_wifi_ssid[0]) snprintf(b, sizeof b, "%d dBm  \xC2\xB7  channel %d", g_wifi_rssi, g_wifi_ch);
  else snprintf(b, sizeof b, "-");
  set_text(g_info[MP_WIFI_DETAILS][1], b);
  set_text(g_info[MP_WIFI_DETAILS][2], g_wifi_ap[0] ? g_wifi_ap : "-");
  set_text(g_info[MP_WIFI_DETAILS][3], g_off_sip[0] ? g_off_sip : "-");
  snprintf(b, sizeof b, "%s  \xC2\xB7  %s", g_off_mach, on ? "online" : "not reachable");
  set_text(g_info[MP_WIFI_DETAILS][4], b);
  forget_refresh();
  // About
  for (int i = 0; i < 3; i++) set_text(g_info[MP_ABOUT][i], g_sys_txt[i][0] ? g_sys_txt[i] : "-");
  if (g_rel_btn) {                                // Brewdeck version: + the newest release and Install while one is out
    if (g_rel_armed && lv_tick_elaps(g_rel_armed) > REL_ARM_MS) g_rel_armed = 0;
    if (g_rel_note_at && lv_tick_elaps(g_rel_note_at) > REL_NOTE_MS) { g_rel_note_at = 0; g_rel_err[0] = 0; }
    const bool avail = g_rel_state == BD_RELEASE_AVAILABLE && !g_rel_installing;
    set_hidden(g_rel_btn, !avail);
    lv_obj_align(g_info[MP_ABOUT][0], LV_ALIGN_RIGHT_MID, avail ? -(132 + 12) : 0, 0);
    if (avail || g_rel_installing) {
      if (g_rel_err[0]) snprintf(b, sizeof b, "%s", g_rel_err);
      else if (g_rel_installing) snprintf(b, sizeof b, "Installing %s...", g_rel_ver);
      else snprintf(b, sizeof b, "%s available", g_rel_ver);
      set_text(g_info[MP_ABOUT][0], b);
      set_tc(g_info[MP_ABOUT][0], g_rel_err[0] ? COL_WARN : COL_BLUE);
    } else {
      set_tc(g_info[MP_ABOUT][0], COL_TEXT);
    }
    set_bg(g_rel_btn, g_rel_armed ? COL_WARN_BG : COL_CARD);
    set_tc(g_rel_lbl, g_rel_armed ? COL_WARN : COL_TEXT);
    set_text(g_rel_lbl, g_rel_armed ? "Tap again" : "Install");
  }
  if (g_upd_rel[0]) snprintf(b, sizeof b, "Release %s \xC2\xB7 install in the web UI", g_upd_rel);
  else snprintf(b, sizeof b, "%s", g_upd_known ? "Available \xC2\xB7 install in the web UI" : "None reported");
  set_tc(g_info[MP_ABOUT][6], g_upd_known ? COL_BLUE : COL_TEXT);
  set_text(g_info[MP_ABOUT][6], b);
  if (d->core_version[0] && d->core_board[0]) snprintf(b, sizeof b, "%s \xC2\xB7 %s", d->core_version, d->core_board);
  else snprintf(b, sizeof b, "%s", d->core_version[0] ? d->core_version : "Unknown");
  set_text(g_info[MP_ABOUT][3], b);
  set_text(g_info[MP_ABOUT][4], d->screen_version[0] ? d->screen_version : "Unknown");
  set_text(g_info[MP_ABOUT][5], d->web_version[0] ? d->web_version : "Unknown");
}

void menu_show_page(int k) {            // MP_LIST = the menu list
  lv_obj_set_hidden(g_menu_main, true);
  for (int i = 0; i < MENU_PAGES; i++) lv_obj_set_hidden(g_menu_page[i], true);
  g_menu_cur = k;
  g_in_wifi_pages = k == MP_WIFI || k == MP_WIFI_DETAILS || k == MP_PASSWORD || k == MP_ADDRESS;
  if (g_in_wifi_pages && !lv_obj_is_hidden(g_off)) lv_obj_set_hidden(g_off, true);
  wifi_page_shown(k);
  if (k == MP_HISTORY) hist_page_shown();
  if (k == MP_LIST) {
    lv_obj_set_hidden(g_menu_main, false);
    lv_obj_set_hidden(g_menu_back, true);
    set_text(g_menu_title, "Menu");
    lv_obj_set_x(g_menu_title, 24);
  } else {
    lv_obj_set_hidden(g_menu_page[k], false);
    lv_obj_set_hidden(g_menu_back, false);
    set_text(g_menu_title, k == MP_IFACE_DETAIL ? g_ifd_title
                           : k == MP_WIFI_DETAILS ? (g_wifi_ssid[0] ? g_wifi_ssid : "Wi-Fi")
                           : k == MP_PASSWORD   ? g_wj_ssid
                                                : PAGE_NAMES[k]);
    lv_obj_set_x(g_menu_title, 92);
  }
  menu_refresh();
}
void on_menu_open(lv_event_t *e) {
  (void)e;
  picker_close();
  menu_show_page(MP_LIST);
  lv_obj_set_hidden(g_menu, false);
  lv_obj_move_to_index(g_menu, -1);
  if (!lv_obj_is_hidden(g_off)) lv_obj_move_to_index(g_off, -1);
}
void open_wifi_menu(void) {
  on_menu_open(NULL);
  menu_show_page(MP_WIFI);
}
void menu_close(void) {
  lv_obj_set_hidden(g_menu, true);
  g_in_wifi_pages = false;
  g_menu_cur = g_menu_entry = -1;
  if (g_off) on_off_timer(NULL);        // offline screen back in the same frame (no Ready flash in between)
}
static void on_menu_close(lv_event_t *e) { (void)e; menu_close(); }
static void on_menu_back(lv_event_t *e) {
  (void)e;
  if (g_menu_cur >= 0 && g_menu_cur == g_menu_entry) { menu_close(); return; }   // back to the offline screen
  menu_show_page(g_menu_cur == MP_WIFI_DETAILS || g_menu_cur == MP_PASSWORD ? MP_WIFI
                 : g_menu_cur == MP_ADDRESS ? MP_WIFI_DETAILS : g_menu_cur == MP_IFACE_DETAIL ? MP_INTERFACE
                 : g_menu_cur == MP_SOUND ? MP_DISPLAY : MP_LIST);
}
static void on_menu_row(lv_event_t *e) { menu_show_page((int)(intptr_t)lv_event_get_user_data(e)); }
static void menu_timer(lv_timer_t *t) {
  (void)t;
  hist_timer();
  if (!lv_obj_is_hidden(g_menu)) menu_refresh();
}

static void settings_changed(void) {
  bl_set(g_bright);
  if (g_settings_cb) g_settings_cb(g_bright, g_idle_min, g_idle_bounce, g_splash_on);
  menu_refresh();
}
static void on_disp_step(lv_event_t *e) {
  const int k = (int)(intptr_t)lv_event_get_user_data(e);   // 0/1 brightness -/+, 2/3 idle -/+
  if (k < 2) {
    const int v = g_bright + (k ? 10 : -10);
    if (v < 20 || v > 100) return;          // 20 % floor (never dark)
    g_bright = v;
  } else {
    int i = 0;
    const int n = (int)(sizeof IDLE_OPTS / sizeof IDLE_OPTS[0]);
    while (i < n - 1 && IDLE_OPTS[i] < g_idle_min) i++;
    i += k == 3 ? 1 : -1;
    if (i < 0 || i >= n) return;
    g_idle_min = IDLE_OPTS[i];
  }
  settings_changed();
}
static void on_disp_tog(lv_event_t *e) {          // user data: toggle * 2 + option
  const int v = (int)(intptr_t)lv_event_get_user_data(e);
  bool *f = v / 2 == 0 ? &g_idle_bounce : &g_splash_on;
  const bool b = v / 2 == 0 ? (v % 2) == 1 : (v % 2) == 0;   // idle: 1 = Bouncing; splash: 0 = On
  if (b == *f) return;
  *f = b;
  settings_changed();
}
// a Display row with a two-option toggle (idle clock, splash at start)
static void disp_toggle_row(lv_obj_t *c, int t, const char *title, const char *a, const char *b) {
  lv_obj_t *r = box(c, 0, 0, 752, DISP_ROW_H, COL_BG, 0);
  hairline(r, LV_BORDER_SIDE_BOTTOM);
  lv_obj_align(label(r, title, F_ROW, COL_TEXT), LV_ALIGN_LEFT_MID, 0, 0);
  lv_obj_t *tg = flex(r, LV_FLEX_FLOW_ROW, 2);
  lv_obj_set_style_pad_all(tg, 3, 0);
  lv_obj_set_style_radius(tg, RAD_CTRL, 0);
  lv_obj_set_style_bg_opa(tg, LV_OPA_COVER, 0);
  lv_obj_set_style_bg_color(tg, COL_WELL, 0);
  const char *const T[2] = {a, b};
  for (int i = 0; i < 2; i++) {
    lv_obj_t *o = g_disp_tog[t][i] = flex(tg, LV_FLEX_FLOW_ROW, 0);
    lv_obj_set_flex_align(o, LV_FLEX_ALIGN_CENTER, LV_FLEX_ALIGN_CENTER, LV_FLEX_ALIGN_CENTER);
    lv_obj_set_size(o, 116, 46);
    lv_obj_set_style_radius(o, RAD_INNER, 0);
    lv_obj_set_style_bg_color(o, COL_PK_BTN, 0);
    lv_obj_set_clickable(o, true);
    lv_obj_add_event_cb(o, on_disp_tog, LV_EVENT_CLICKED, (void *)(intptr_t)(t * 2 + i));
    g_disp_tog_l[t][i] = label(o, T[i], F_TEXT_B, COL_MUTED);
  }
  lv_obj_align(tg, LV_ALIGN_RIGHT_MID, 0, 0);
}

// a main row (752 x 56): icon and name left, value and chevron right; bottom hairline
static lv_obj_t *menu_row(lv_obj_t *col, const char *name, lv_obj_t **val) {
  lv_obj_t *r = box(col, 0, 0, 752, 56, COL_BG, 0);
  hairline(r, LV_BORDER_SIDE_BOTTOM);
  lv_obj_t *l = label(r, name, F_ROW, COL_TEXT);
  lv_obj_align(l, LV_ALIGN_LEFT_MID, 0, 0);
  lv_obj_t *right = flex(r, LV_FLEX_FLOW_ROW, 12);
  lv_obj_align(right, LV_ALIGN_RIGHT_MID, 0, 0);
  *val = label(right, "", F_TEXT, COL_MUTED);
  icon_chevron_right(right, COL_MUTED);
  make_button(r, COL_CARD);
  return r;
}
static lv_obj_t *small_btn(lv_obj_t *p, bool plus, int k) {
  lv_obj_t *b = box(p, 0, 0, 52, 52, COL_CARD, RAD_CTRL);
  make_button(b, COL_CARD_PR);
  stepper_part(b);                                // part of a stepper card (like Ready's)
  lv_obj_t *w = flex(b, LV_FLEX_FLOW_ROW, 0);
  lv_obj_center(w);
  if (plus) icon_plus(w, COL_TEXT);                // the same -/+ as Ready's steppers
  else icon_minus(w, COL_TEXT);
  lv_obj_add_event_cb(b, on_disp_step, LV_EVENT_CLICKED, (void *)(intptr_t)k);
  return b;
}

// ---- building the menu and its pages --------------------------------------------------------------------------------
void build_menu(lv_obj_t *scr) {
  g_menu = box(scr, 0, 0, 800, 480, COL_BG, 0);
  lv_obj_set_clickable(g_menu, true);
  g_menu_title = label(g_menu, "Menu", F_TITLE, COL_TEXT);
  lv_obj_set_pos(g_menu_title, 24, 32);
  g_menu_back = box(g_menu, 24, 24, 52, 52, COL_CARD, RAD_CTRL);
  tag(g_menu_back, "action.back");
  make_button(g_menu_back, COL_CARD_PR);
  static const lv_point_t lt[] = {{12, 4}, {7, 10}, {12, 16}};
  lv_obj_t *bw = icon_box(g_menu_back, 20, 20);
  lv_obj_center(bw);
  line(bw, lt, 3, 2, COL_TEXT);
  lv_obj_add_event_cb(g_menu_back, on_menu_back, LV_EVENT_CLICKED, NULL);
  lv_obj_t *cl = box(g_menu, 724, 24, 52, 52, COL_CARD, RAD_CTRL);
  tag(cl, "action.close");
  make_button(cl, COL_CARD_PR);
  lv_obj_t *cw = flex(cl, LV_FLEX_FLOW_ROW, 0);
  lv_obj_center(cw);
  icon_close(cw, COL_TEXT);
  lv_obj_add_event_cb(cl, on_menu_close, LV_EVENT_CLICKED, NULL);

  // main list: one full-width column of the rows that open a page, a blue line icon each; the web-UI-only items
  // (editing profiles, maintenance) are one line at the bottom
  g_menu_main = box(g_menu, 24, 96, 752, 360, COL_BG, 0);   // lists start at 96
  tag(g_menu_main, "screen.menu");
  static const struct { const char *name; int page, icon; } R[MR_N] = {
    {"Shot history", MP_HISTORY, IC_HISTORY}, {"Scale", MP_SCALE, IC_SCALE}, {"Display", MP_DISPLAY, IC_DISPLAY},
    {"Wi-Fi", MP_WIFI, IC_WIFI}, {"Interface", MP_INTERFACE, IC_INTERFACE}, {"About", MP_ABOUT, IC_ABOUT}};
  lv_obj_t *col = flex(g_menu_main, LV_FLEX_FLOW_COLUMN, 0);
  hairline(col, LV_BORDER_SIDE_TOP);
  for (int i = 0; i < MR_N; i++) {
    lv_obj_t *r = menu_row(col, R[i].name, &g_mrow_val[i]);
    lv_obj_t *ic = line_icon(r, R[i].icon, 24, COL_BLUE);
    lv_obj_align(ic, LV_ALIGN_LEFT_MID, 0, 0);
    lv_obj_align(lv_obj_get_child(r, 0), LV_ALIGN_LEFT_MID, 40, 0);   // the name, after the icon
    lv_obj_add_event_cb(r, on_menu_row, LV_EVENT_CLICKED, (void *)(intptr_t)R[i].page);
    if (R[i].page == MP_WIFI) tag(r, "action.wifi_settings");
    if (R[i].page == MP_INTERFACE) tag(r, "action.interface");
  }
  lv_obj_align(label(g_menu_main, "Profiles and maintenance are in the machine's web UI.", F_TEXT, COL_MUTED),
               LV_ALIGN_BOTTOM_LEFT, 0, -4);

  // pages
  // About: the screen's own 3 rows, then the machine's versions and its update notice
  static const char *const INFO[5][7] = {
    {NULL}, {"Type", "Status", "Weight", "Tare"}, {NULL},
    {"Brewdeck version", "Running for", "Free memory", "Machine firmware", "Machine screen", "Machine web UI",
     "Machine update"},
    {"Network", "Signal", "Access point", "Screen", "Machine"}};
  build_wifi(g_menu);                              // the Wi-Fi list and password / address pages
  build_hist(g_menu);                              // shot history
  build_interface_page();                          // interfaces of the newest release
  build_sound_page(g_menu);                        // Display > Sound
  for (int k = 0; k < 5; k++) {
    if (k == MP_WIFI) continue;
    g_menu_page[k] = box(g_menu, 24, 96, 752, 360, COL_BG, 0);
    static const char *const PAGE_TAG[5] = {"screen.display", "screen.scale", NULL, "screen.about", "screen.wifi_details"};
    tag(g_menu_page[k], PAGE_TAG[k]);
    lv_obj_t *c = flex(g_menu_page[k], LV_FLEX_FLOW_COLUMN, 0);
    hairline(c, LV_BORDER_SIDE_TOP);
    if (k == MP_DISPLAY) {                        // Display: two steppers
      static const char *const D[2] = {"Brightness", "Dim after"};
      for (int i = 0; i < 2; i++) {
        lv_obj_t *r = box(c, 0, 0, 752, DISP_ROW_H, COL_BG, 0);
        hairline(r, LV_BORDER_SIDE_BOTTOM);
        lv_obj_align(label(r, D[i], F_ROW, COL_TEXT), LV_ALIGN_LEFT_MID, 0, 0);
        // one stepper card, as wide as the toggles below (2 x 116 + 2 + 2 x 3)
        lv_obj_t *st = flex(r, LV_FLEX_FLOW_ROW, 0);
        lv_obj_set_flex_align(st, LV_FLEX_ALIGN_START, LV_FLEX_ALIGN_CENTER, LV_FLEX_ALIGN_CENTER);
        lv_obj_set_size(st, 240, 52);
        lv_obj_set_style_bg_color(st, COL_CARD, 0);
        lv_obj_set_style_bg_opa(st, LV_OPA_COVER, 0);
        lv_obj_set_style_radius(st, RAD_CTRL, 0);
        lv_obj_align(st, LV_ALIGN_RIGHT_MID, 0, 0);
        small_btn(st, false, i * 2);
        g_disp_val[i] = label(st, "", F_ROW, COL_TEXT);
        lv_obj_set_width(g_disp_val[i], 240 - 2 * 52);
        lv_obj_set_style_text_align(g_disp_val[i], LV_TEXT_ALIGN_CENTER, 0);
        small_btn(st, true, i * 2 + 1);
      }
      disp_toggle_row(c, 0, "Idle clock", "Still", "Bouncing");
      disp_toggle_row(c, 1, "Splash at start", "On", "Off");     // the boot splash (ui_splash)
      // Sound: opens its page; only on a board with a speaker (the ESP32-P4's socket)
      lv_obj_t *r = g_disp_sound = box(c, 0, 0, 752, DISP_ROW_H, COL_BG, 0);
      tag(r, "action.sound");
      hairline(r, LV_BORDER_SIDE_BOTTOM);
      lv_obj_align(label(r, "Sound", F_ROW, COL_TEXT), LV_ALIGN_LEFT_MID, 0, 0);
      lv_obj_t *right = flex(r, LV_FLEX_FLOW_ROW, 12);
      lv_obj_set_flex_align(right, LV_FLEX_ALIGN_START, LV_FLEX_ALIGN_CENTER, LV_FLEX_ALIGN_CENTER);
      lv_obj_align(right, LV_ALIGN_RIGHT_MID, 0, 0);
      g_disp_sound_v = label(right, "", F_TEXT, COL_MUTED);
      icon_chevron_right(right, COL_MUTED);
      make_button(r, COL_CARD);
      lv_obj_add_event_cb(r, on_menu_row, LV_EVENT_CLICKED, (void *)(intptr_t)MP_SOUND);
      lv_obj_set_hidden(r, !bd_sound_available());
      continue;
    }
    if (k == MP_ABOUT) {                          // About, first row: what this is (not an official product)
      lv_obj_t *r = box(c, 0, 0, 752, 44, COL_BG, 0);
      hairline(r, LV_BORDER_SIDE_BOTTOM);
      lv_obj_align(logo(r, 32), LV_ALIGN_LEFT_MID, -3, 0);   // 32 px: at 28 the 2 px wisps nearly touch
      lv_obj_align(label(r, "Brewdeck", F_TEXT, COL_TEXT), LV_ALIGN_LEFT_MID, 36, 0);
      lv_obj_t *un = label(r, "Unofficial Wi-Fi screen for Gaggiuino machines", F_TEXT, COL_MUTED);
      lv_obj_align(un, LV_ALIGN_RIGHT_MID, 0, 0);
      tag(un, "info.unofficial");
    }
    for (int i = 0; i < 7 && INFO[k][i]; i++) {
      // Wi-Fi details: room for Forget below; About: the Brewdeck row + 7 rows of 44 px in the 360 px page
      lv_obj_t *r = box(c, 0, 0, 752, k == MP_WIFI_DETAILS ? 52 : k == MP_ABOUT ? 44 : 60, COL_BG, 0);
      hairline(r, LV_BORDER_SIDE_BOTTOM);
      lv_obj_align(label(r, INFO[k][i], F_TEXT, COL_MUTED), LV_ALIGN_LEFT_MID, 0, 0);
      g_info[k][i] = label(r, "", F_TEXT, COL_TEXT);
      if (k == MP_ABOUT && i == 6) tag(g_info[k][i], "info.update");   // the machine's update notice, kept
      lv_obj_align(g_info[k][i], LV_ALIGN_RIGHT_MID, 0, 0);
      if (k == MP_ABOUT && i == 0) {                // Install a newer Brewdeck release (hidden until one is out)
        tag(g_info[k][i], "info.release");
        g_rel_btn = box(r, 0, 0, 132, 36, COL_CARD, RAD_CTRL);
        lv_obj_align(g_rel_btn, LV_ALIGN_RIGHT_MID, 0, 0);
        make_button(g_rel_btn, COL_CARD_PR);
        lv_obj_add_event_cb(g_rel_btn, on_rel_install, LV_EVENT_CLICKED, NULL);
        lv_obj_set_ext_click_area(g_rel_btn, 6);    // 48 px touch height (X6) from the 36 px button
        tag(g_rel_btn, "action.release_install");
        g_rel_lbl = label(g_rel_btn, "Install", F_TEXT_B, COL_TEXT);
        lv_obj_center(g_rel_lbl);
        lv_obj_set_hidden(g_rel_btn, true);
      }
      if (k == MP_WIFI_DETAILS && i == 4) {         // Machine row: change the machine's address
        lv_obj_align(g_info[k][i], LV_ALIGN_RIGHT_MID, -28, 0);
        lv_obj_t *ch = icon_box(r, 16, 16);
        lv_obj_align(ch, LV_ALIGN_RIGHT_MID, 0, 0);
        icon_chevron_right(ch, COL_MUTED);
        make_button(r, COL_CARD);
        lv_obj_add_event_cb(r, on_addr_row, LV_EVENT_CLICKED, NULL);
        tag(r, "action.machine_address");
      }
    }
    if (k == MP_WIFI_DETAILS) {                     // Forget this network (like a phone), 2-tap confirm
      g_fg_btn = box(g_menu_page[MP_WIFI_DETAILS], 0, 360 - 56, 260, 56, COL_CARD, RAD_CTRL);
      make_button(g_fg_btn, COL_CARD_PR);
      lv_obj_add_event_cb(g_fg_btn, on_forget, LV_EVENT_CLICKED, NULL);
      tag(g_fg_btn, "action.forget");
      g_fg_lbl = label(g_fg_btn, "Forget this network", F_TEXT_B, COL_TEXT);
      lv_obj_center(g_fg_lbl);
    }
  }
  lv_obj_set_hidden(g_menu, true);
  lv_timer_create(menu_timer, 1000, NULL);
}
