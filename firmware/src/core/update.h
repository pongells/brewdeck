#pragma once
// Firmware releases over Wi-Fi (bd_release_* in brewdeck_core.h). Looks for the newest release on GitHub at start and
// once a day: https://github.com/<UPDATE_REPO>/releases/latest/download/catalog-<chip>.txt, the release's interfaces
// (signed by the release workflow, tools/uis.py; update-<chip>.txt, Brewdeck alone, for releases before catalogues).
// Both are two-line descriptions (update_parse.h). Installing downloads the chosen interface's image (its `file`)
// into the free app slot (ota.h), checks its size and SHA-256 against the signed description and restarts into it,
// on trial (rolled back if it does not run properly). Checks and downloads run in a short-lived task of their own.
#include <stdint.h>

bool update_here(void);                           // this board installs releases over Wi-Fi (not the S3)
void update_begin(const char *running_version);   // once, at start (the version built into this firmware)
void update_tick(uint32_t now_ms);                // every UI loop pass: starts a check or a download when due

#ifdef BREWDECK_DEBUG_HTTP
// Debug: take releases from another place for tests: base "http://host:8000/dir" -> base/catalog-<chip>.txt (or
// update-<chip>.txt) and base/<file> (the test key in include/update_test_key.h is accepted too); "" = GitHub again.
void update_set_base(const char *base);
const char *update_base(void);
#endif
