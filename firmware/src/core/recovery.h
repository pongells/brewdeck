#pragma once
// Start-up options: holding the screen while it starts shows, after 5 s, a page drawn by the core itself (no UI runs
// yet), so any interface can be left and Brewdeck brought back:
//   - Start as usual
//   - Start the previous firmware (the other app slot: the interface or version that ran before)
//   - Install the newest Brewdeck (boards that install releases): joins Wi-Fi, downloads it like an update, restarts
// Letting go before 5 s, or 60 s without a touch on the page, starts as usual. Returns at once when the screen is not
// pressed; returns when it starts as usual (the other choices restart the screen). Drawing: recovery_view.h.
void recovery_check(const char *version);   // version: this firmware's ("v0.4.0"), shown on the page
