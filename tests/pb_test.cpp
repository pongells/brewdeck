// WebSocket protobuf decoder (firmware/src/core/pb.cpp) on recorded frames (sim/data/ws_idle.bin, machine idle in
// HOME), a shot frame and every truncation. Run via tests/run.sh. Args: ws_idle.bin
#include <stdio.h>
#include <string.h>
#include <math.h>
#include <vector>
#include "pb.h"
#include "test_util.h"
static void vput(std::vector<uint8_t> &v, uint64_t x) { while (x >= 0x80) { v.push_back((x & 0x7F) | 0x80); x >>= 7; } v.push_back(x); }
int main(int, char **argv) {
  size_t n;
  const uint8_t *b = (const uint8_t *)slurp(argv[1], &n);
  int cs = 0, cy = 0, frames = 0; WsSensor ls; WsSystem ly;
  for (size_t i = 0; i + 4 <= n;) {
    uint32_t L = b[i] | b[i+1] << 8 | b[i+2] << 16 | (uint32_t)b[i+3] << 24; const uint8_t *fr = b + i + 4; i += 4 + L; frames++;
    char act[24]; const uint8_t *d; size_t dl;
    CHECK(pb_envelope(fr, L, act, sizeof act, &d, &dl));
    if (!strcmp(act, "d_sensor_snap")) { CHECK(pb_sensor(d, dl, &ls)); cs++; }
    if (!strcmp(act, "d_sys_state")) { CHECK(pb_system(d, dl, &ly)); cy++; }
    for (size_t k = 0; k < L; k++) { char a2[24]; const uint8_t *d2; size_t l2; WsSensor s2; WsSystem y2; WsShot h2;   // truncations: no crash
      if (pb_envelope(fr, k, a2, sizeof a2, &d2, &l2) && d2) { pb_sensor(d2, l2, &s2); pb_system(d2, l2, &y2); pb_shot(d2, l2, &h2); } }
  }
  printf("%d frames, sensor %d, system %d\n", frames, cs, cy);
  printf("last sensor: T %.3f P %.4f W %.1f water %d brew %d\n", ls.temperature, ls.pressure, ls.weight, ls.water_level, ls.brew_active);
  printf("last system: mode %d %s scales %d tare %d persisted %u ready %u warmup %u\n", ly.mode, ws_mode_name(ly.mode), ly.scales_present, ly.tare_pending, ly.persisted_profile, ly.readiness, ly.warmup_remaining);
  CHECK(cs == 51 && cy == 41);
  CHECK(fabsf(ls.temperature - 89.2810f) < 0.001f && fabsf(ls.pressure - 0.41321f) < 0.0001f && ls.water_level == 20);
  CHECK(ly.mode == 7 && !strcmp(ws_mode_name(ly.mode), "HOME") && ly.tare_pending && ly.persisted_profile == 8 && ly.readiness == 3 && !ly.scales_present);
  // shot snapshot built from a recorded shot's last frame
  std::vector<uint8_t> s; uint32_t vals[12] = {0, 255, 66, 10, 13, 900, 211, 518, 900, 15, 67, 11};
  for (int no = 1; no <= 11; no++) { vput(s, no << 3); vput(s, vals[no]); }
  vput(s, (99 << 3) | 2); vput(s, 3); s.push_back(1); s.push_back(2); s.push_back(3);   // unknown field: skipped
  std::vector<uint8_t> e; const char *a = "d_shot_snap";
  vput(e, 1 << 3 | 2); vput(e, strlen(a)); e.insert(e.end(), a, a + strlen(a)); vput(e, 2 << 3 | 2); vput(e, s.size()); e.insert(e.end(), s.begin(), s.end());
  char act[24]; const uint8_t *d; size_t dl; WsShot h;
  CHECK(pb_envelope(e.data(), e.size(), act, sizeof act, &d, &dl) && !strcmp(act, "d_shot_snap"));
  CHECK(pb_shot(d, dl, &h));
  CHECK(h.time10 == 255 && h.pressure10 == 66 && h.pump_flow10 == 10 && h.weight_flow10 == 13 && h.temperature10 == 900 && h.weight10 == 211 && h.water10 == 518 && h.target_temp10 == 900 && h.target_flow10 == 15 && h.target_pressure10 == 67 && h.phase == 11);
  CHECK(!pb_shot(d, dl - 2, &h));   // cut inside the unknown field: reported as malformed
  {   // sensor: brewActive (1) off, brewSwitchActive (12) on: a shot that stopped by itself, switch still on
    std::vector<uint8_t> v; vput(v, 1 << 3); vput(v, 0); vput(v, 11 << 3); vput(v, 1); vput(v, 12 << 3); vput(v, 1);
    WsSensor ss;
    CHECK(pb_sensor(v.data(), v.size(), &ss) && !ss.brew_active && ss.brew_switch);
    CHECK(pb_sensor(v.data(), 4, &ss) && !ss.brew_switch);   // field 12 absent (false in proto3): off
  }
  // the fixed commands, byte for byte (what the machine's web UI sends)
  static const uint8_t tare[] = {0x0A, 11, 'c', '_', 't', 'a', 'r', 'e', '_', 'p', 'e', 'n', 'd', 0x12, 2, 0x10, 1};
  CHECK(PB_TARE_CMD_LEN == sizeof tare && !memcmp(PB_TARE_CMD, tare, sizeof tare));
  // save: the envelope + SettingsContextDto { 1: userRevision }, the revision always written (0 too), as the web UI
  static const uint8_t save[] = {0x0A, 15, 'c', '_', 's', 'a', 'v', 'e', '_', 'a', 'c', 't', '_', 'p', 'r', 'o', 'f',
                                 0x12, 2, 0x08, 0x00};
  uint8_t sv[32];
  CHECK(pb_save_prof_cmd(0, sv, sizeof sv) == sizeof save && !memcmp(sv, save, sizeof save));
  CHECK(pb_save_prof_cmd(300, sv, sizeof sv) == sizeof save + 1 && sv[18] == 3 && sv[20] == 0xAC && sv[21] == 0x02);
  CHECK(pb_save_prof_cmd(0, sv, sizeof save - 1) == 0);
  {   // d_settings: only userRevision (field 10) is read; absent (older firmware) = false
    std::vector<uint8_t> st;
    vput(st, 9 << 3 | 2); vput(st, 2); st.push_back('e'); st.push_back('n');   // languageCode
    vput(st, 10 << 3); vput(st, 300);                                          // userRevision
    vput(st, 11 << 3); vput(st, 2);                                            // nextHomeUserId
    uint32_t rev = 9;
    CHECK(pb_user_revision(st.data(), st.size(), &rev) && rev == 300);
    CHECK(!pb_user_revision(st.data(), 4, &rev) && rev == 0);
    CHECK(!pb_user_revision(st.data(), st.size() - 3, &rev));                  // cut inside a field: malformed
  }
  // flush modes only: anything else (steam, brewing, descaling, ...) is refused
  uint8_t om[32];
  for (int m = 0; m <= 9; m++) {
    const size_t on = pb_opmode_cmd(m, om, sizeof om);
    const bool allowed = m == PB_MODE_FLUSH || m == PB_MODE_FLUSH_AUTO || m == PB_MODE_HOME;
    CHECK(allowed ? on == 14 : on == 0);
  }
  return report("pb_test");
}
