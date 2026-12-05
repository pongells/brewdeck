// The start-up options screen (recovery_view.h): plain RGB565 drawing with the core's fonts (core_font.h).
#include "recovery_view.h"
#include <math.h>
#include <stdio.h>
#include <string.h>
#include "core_font.h"

// Brewdeck's theme (src/ui/theme.h), as RGB565
#define C565(h) (uint16_t)((((h) >> 19) & 0x1F) << 11 | (((h) >> 10) & 0x3F) << 5 | (((h) >> 3) & 0x1F))
static const uint16_t BG = C565(0x0A0A0B), CARD = C565(0x1A1A1D), CARD_PR = C565(0x2A2A2F), TEXT = C565(0xF2F2F3),
                      MUTED = C565(0x8E8E96), FAINT = C565(0x5E5E66), WARN = C565(0xFFA94D), GOLD = C565(0xF5C04A);

// layout: title in a 52 px header, one line of text, three 88 px rows, the countdown at the bottom
static const int M = 24, ROW_Y0 = 132, ROW_H = 88, ROW_GAP = 12, ROW_R = 14, PAD = 24;

static uint16_t mix(uint16_t fg, uint16_t bg, int a) {   // a 0-255 of fg over bg
  const int r = ((fg >> 11) * a + (bg >> 11) * (255 - a)) / 255;
  const int g = (((fg >> 5) & 63) * a + ((bg >> 5) & 63) * (255 - a)) / 255;
  const int b = ((fg & 31) * a + (bg & 31) * (255 - a)) / 255;
  return (uint16_t)(r << 11 | g << 5 | b);
}
static void px(uint16_t *fb, int x, int y, uint16_t c, int a) {
  if (x < 0 || y < 0 || x >= RC_W || y >= RC_H || a <= 0) return;
  uint16_t *p = &fb[y * RC_W + x];
  *p = a >= 255 ? c : mix(c, *p, a);
}
// a filled rectangle with round corners (r), edges smoothed
static void rrect(uint16_t *fb, int x0, int y0, int w, int h, int r, uint16_t c) {
  for (int y = 0; y < h; y++) {
    float in = 0;                                  // how far the row starts in from the left / right edge
    const float dy = y < r ? r - y - 0.5f : y >= h - r ? y - (h - r) + 0.5f : 0;
    if (dy > 0) in = r - sqrtf((float)r * r - dy * dy);
    const int full = (int)ceilf(in);
    const int edge = (int)(255 * (full - in));     // the partly covered pixel at each end
    for (int x = full; x < w - full; x++) px(fb, x0 + x, y0 + y, c, 255);
    if (full > 0) {
      px(fb, x0 + full - 1, y0 + y, c, edge);
      px(fb, x0 + w - full, y0 + y, c, edge);
    }
  }
}
static int text_w(const cf_font *f, const char *s) {
  int w16 = 0;
  for (const unsigned char *p = (const unsigned char *)s; *p; p++) {
    uint32_t c = *p;
    if (c == 0xC2 && p[1] == 0xB7) { c = 0xB7; p++; }   // UTF-8 middle dot
    const int i = cf_index(c);
    if (i >= 0) w16 += f->g[i].adv16;
  }
  return (w16 + 8) / 16;
}
// text with its line's top at y (line height f->line_h); cut with "..." to fit max_w (0 = no limit)
static void text(uint16_t *fb, const cf_font *f, int x, int y, const char *s, uint16_t c, int max_w) {
  char buf[96];
  strncpy(buf, s, sizeof buf - 1);
  buf[sizeof buf - 1] = 0;
  if (max_w > 0 && text_w(f, buf) > max_w) {
    size_t n = strlen(buf);
    while (n > 0 && (buf[n - 1] & 0xC0) == 0x80) n--;   // never cut inside a UTF-8 character
    for (; n > 0; n--) {
      memcpy(buf + n, "...", 4);
      if (text_w(f, buf) <= max_w) break;
    }
  }
  const int base = y + f->line_h - f->base;        // the baseline
  int pen16 = x * 16;
  for (const unsigned char *p = (const unsigned char *)buf; *p; p++) {
    uint32_t ch = *p;
    if (ch == 0xC2 && p[1] == 0xB7) { ch = 0xB7; p++; }
    const int i = cf_index(ch);
    if (i < 0) continue;
    const cf_glyph *g = &f->g[i];
    const int gx = (pen16 + 8) / 16 + g->x, gy = base - g->y - g->h;
    for (int k = 0; k < g->w * g->h; k++) {
      const uint8_t b = f->bm[g->off + k / 2];
      const int a4 = k & 1 ? b & 15 : b >> 4;
      px(fb, gx + k % g->w, gy + k / g->w, c, a4 * 17);
    }
    pen16 += g->adv16;
  }
}
static void text_c(uint16_t *fb, const cf_font *f, int cx, int y, const char *s, uint16_t c) {
  text(fb, f, cx - text_w(f, s) / 2, y, s, c, 0);
}
static int row_y(int r) { return ROW_Y0 + r * (ROW_H + ROW_GAP); }
// while an install runs (its note is busy) the previous firmware cannot be picked: the install is writing that slot
static bool row_on(const rc_view *v, int r) {
  return r == RC_CONTINUE || (r == RC_PREVIOUS && v->previous[0] && v->install_kind != RC_NOTE_BUSY) ||
         (r == RC_INSTALL && v->can_install && !v->install_off && v->install_kind != RC_NOTE_BUSY);
}

static void render_hold(const rc_view *v, uint16_t *fb) {
  text_c(fb, &cf_bold, RC_W / 2, 196, "Keep holding for the start-up options", TEXT);
  const int bw = 320, bx = (RC_W - bw) / 2, by = 236;
  rrect(fb, bx, by, bw, 6, 3, CARD_PR);
  const int fw = bw * (v->hold_pct < 0 ? 0 : v->hold_pct > 100 ? 100 : v->hold_pct) / 100;
  if (fw >= 6) rrect(fb, bx, by, fw, 6, 3, TEXT);
  text_c(fb, &cf_text, RC_W / 2, 262, "Let go to start as usual", MUTED);
}

static void render_row(const rc_view *v, uint16_t *fb, int r, const char *title, const char *note, uint16_t note_c) {
  const int y = row_y(r);
  const bool on = row_on(v, r);
  rrect(fb, M, y, RC_W - 2 * M, ROW_H, ROW_R, on && v->pressed == r ? CARD_PR : CARD);
  text(fb, &cf_bold, M + PAD, y + 18, title, on || (r == RC_INSTALL && v->install_kind == RC_NOTE_BUSY) ? TEXT : FAINT,
       RC_W - 2 * M - 2 * PAD);
  text(fb, &cf_text, M + PAD, y + 50, note, note_c, RC_W - 2 * M - 2 * PAD);
  if (on) {                                        // a chevron: the row does something
    const int cx = RC_W - M - PAD - 4, cy = y + ROW_H / 2;
    for (int i = -6; i <= 6; i++) {                // two 2 px strokes meeting at the right
      const int dx = 6 - (i < 0 ? -i : i);
      px(fb, cx - 6 + dx, cy + i, MUTED, 255);
      px(fb, cx - 7 + dx, cy + i, MUTED, 255);
    }
  }
  if (r == RC_INSTALL && v->install_pct >= 0) {    // the download's bar along the bottom of the row
    const int bx = M + PAD, bw = RC_W - 2 * M - 2 * PAD, by = y + ROW_H - 12;
    rrect(fb, bx, by, bw, 4, 2, CARD_PR);
    const int fw = bw * (v->install_pct > 100 ? 100 : v->install_pct) / 100;
    if (fw >= 4) rrect(fb, bx, by, fw, 4, 2, GOLD);
  }
}

static void render_options(const rc_view *v, uint16_t *fb) {
  text(fb, &cf_title, M, 32, "Start-up options", TEXT, 0);
  text(fb, &cf_text, M, 96, "The screen was held while it started. How should it start?", MUTED, 0);
  render_row(v, fb, RC_CONTINUE, "Start as usual", v->running, MUTED);
  render_row(v, fb, RC_PREVIOUS, "Start the previous firmware",
             v->previous[0] ? v->previous : "None: only this firmware is installed", MUTED);
  if (v->can_install)
    render_row(v, fb, RC_INSTALL, "Install the newest Brewdeck", v->install_note,
               v->install_kind == RC_NOTE_ERROR ? WARN : v->install_kind == RC_NOTE_BUSY ? TEXT : MUTED);
  char b[64];
  if (v->secs_left >= 0) {
    snprintf(b, sizeof b, "Starts as usual in %d s", v->secs_left);
    text(fb, &cf_text, M, 440, b, FAINT, 0);
  }
}

void rc_render(const rc_view *v, uint16_t *fb) {
  for (int i = 0; i < RC_W * RC_H; i++) fb[i] = BG;
  if (v->stage == RC_HOLD) render_hold(v, fb);
  else render_options(v, fb);
}

int rc_hit(const rc_view *v, int x, int y) {
  if (v->stage != RC_OPTIONS || x < M || x >= RC_W - M) return -1;
  for (int r = 0; r < RC_ROWS; r++)
    if (y >= row_y(r) && y < row_y(r) + ROW_H) return row_on(v, r) ? r : -1;
  return -1;
}
