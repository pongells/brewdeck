<img src="docs/images/logo.svg" width="72" alt="Brewdeck logo">

# Brewdeck

**Unofficial Wi-Fi screen for Gaggiuino machines.**

[![CI](https://github.com/pongells/brewdeck/actions/workflows/ci.yml/badge.svg)](https://github.com/pongells/brewdeck/actions/workflows/ci.yml)
[License: PolyForm Noncommercial 1.0.0](#license) · [Web demo](https://pongells.github.io/brewdeck/) ·
[User manual](docs/manual.md)

Brewdeck is an unofficial touchscreen for everyday brewing on a [Gaggiuino](https://gaggiuino.github.io/)-modded
espresso machine, talking to it over Wi-Fi. It shows the machine at a glance, draws every shot live, lets you review it
against the profile or your previous shot, and handles the everyday controls: profile, brew temperature, stop weight,
flushing.
Use it on a [headless](https://gaggiuino.github.io/#/guides/interface-headless) machine or with the built-in screen
tucked away; everything else (editing profiles, settings, maintenance) stays in the machine's web UI.

**Try it** in the [web demo](https://pongells.github.io/brewdeck/) (no hardware, a recorded machine). **You need** a
spare 4.3" ESP32 touchscreen, best the Guition JC4880P443 (ESP32-P4; a Sunton ESP32-8048S043-style ESP32-S3 board
also works, with less: see [Hardware](#hardware)), and a Mac or Linux computer to flash it once
([Installing](#installing)).

It is also a base for your own screens and interfaces on Gaggiuino's network API. Wi-Fi, finding the machine, live
data, shots and the few commands live in a core behind one C header, so a new interface (any graphics library) or
another screen does not touch the network code ([Your own interface](#your-own-interface)).

The machine's built-in screen does not take custom firmware, so Brewdeck takes the other route: it is a separate
screen on the same network, using the machine's documented network API (REST and the WebSocket the official web UI
uses). Nothing on the machine is rewired or reflashed; the changes you make on Brewdeck (profile, brew temperature, stop
weight) are saved on the machine, as the web UI saves them.

> **Brewdeck is not an official Gaggiuino project** and is not affiliated with or endorsed by the Gaggiuino team.
> It works with Gaggiuino machines; all machine logic, safety and control stay in Gaggiuino's own firmware. Please
> report Brewdeck problems here, not to the Gaggiuino team.

> **Safety and liability.** Brewdeck sends commands to a machine that is hot and under pressure. Use it at your own
> risk: it comes as is, without any warranty, and its authors are not liable for any damage or injury that comes from
> using it (see the [License](LICENSE)). Never leave the machine unattended while it is in use.

<p>
  <img src="docs/images/ready.png" width="400" alt="Ready screen: boiler temperature, brew temp and stop weight controls, profile preview">
  <img src="docs/images/brewing.png" width="400" alt="Brewing: live chart of pressure, flow, weight and temperature">
  <img src="docs/images/review.png" width="400" alt="Shot review: the finished shot against the profile's targets, with a scrubber">
  <img src="docs/images/steam.png" width="400" alt="Steam: boiler temperature against the set point, and pressure">
</p>

## Features

A tour of every screen, with animations: **[User manual](docs/manual.md)**.

- **Ready at a glance**: boiler temperature and state (warming up, heating, ready, cooling), the active profile with a
  preview of its pressure and flow curve, pressure / scale / water status, and a warning while pressure is left in the
  system.
- **Everyday controls**: pick a profile, set brew temperature and stop weight (+/- or a keypad). Changes are saved on
  the machine, and each profile keeps its original values on the screen, so **Reset** brings them back.
- **Live shots**: pressure, flow, weight and temperature drawn as the shot runs, with the profile's targets dashed.
- **Shot review**: scrub through the finished shot and compare it with the profile's targets or your previous shot of
  the same profile. The machine's stored shots are one tap away in **Shot history**.
- **Steam**: boiler temperature against the steam set point, with pressure, from the moment steam is switched on.
- **Flush**: tap for flush mode, hold for the machine's timed flush.
- **Machine notices**: the machine's notifications as banners and in a list; an edge glow warns before the machine
  releases pressure.
- **Sounds** (ESP32-P4 with a small speaker): pick a sound, or none, for the machine being ready after warming up, a
  shot done, steam ready and each pressure release, and the volume (Menu > Display > Sound; all off by default).
- **Standby**: a dimmed clock after a while (optionally bouncing around), and the screen switches itself off when
  it has been unused for a long time or the machine is switched off.
- **Setup on the screen**: join Wi-Fi with the on-screen keyboard; find the machine by name (mDNS) or IP. If something
  is wrong, the screen says what (Wi-Fi out of range, wrong password, machine not answering) and offers the fix.
- **Updates over Wi-Fi** (ESP32-P4, from v0.3.0): a newer Brewdeck release shows in Menu > About; Install
  downloads it, checks its signature and checksum, and keeps the old version as a fallback.
- **Other interfaces** (ESP32-P4, from v0.4.0): Menu > Interface lists the interfaces of the newest release, such as
  [Ledger](https://github.com/pongells/brewdeck-ui-ledger), and installs one. Holding the screen for 5 s while it
  starts shows the start-up options: start as usual, the previous firmware, or (ESP32-P4) the newest Brewdeck.

## What Brewdeck sends to the machine

Brewdeck mostly reads. It sends only these commands, from Gaggiuino's documented REST and WebSocket APIs, and only while
the machine is idle on its home screen (to end a flush, while flushing; never during a shot, steam or hot water):

| Action on the screen | Sent to the machine |
|---|---|
| Pick a profile | `POST /api/profile-select/<id>`, then `c_save_act_prof` (makes it the boot profile) |
| Brew temperature, stop weight | `c_upd_act_prof` with only that field changed, then `c_save_act_prof` |
| Flush button | `c_opmode` FLUSH / FLUSH_AUTO / back to HOME |
| Tare (hidden by default) | `c_tare_pend` |

A flush runs the machine's own flush mode, as the web UI does: the machine then runs the pump (the brew switch in
FLUSH, a timed flush in FLUSH_AUTO). Nothing else: no brewing, steam, descaling or calibration commands, no direct
control of the pump, valves or heater, and never a delete.

### Other network traffic

Besides the machine, the screen talks only to: your router (Wi-Fi, DHCP), mDNS on your network (finding the machine,
announcing itself), time servers (`pool.ntp.org`, `time.google.com`, for the clock) and, on the ESP32-P4, GitHub:
once at start and once a day it fetches the signed description of the latest Brewdeck release (a few hundred bytes),
and the release image itself only when you tap Install. Nothing about you or your machine is sent. Debug builds can
also send their log to a log server you set.

## Hardware

> **Brewdeck needs its own screen.** Do not flash the screen fitted to your machine: on a Gaggiuino Gen 3 machine that
> screen also runs the machine's Wi-Fi, web UI and network API, which Brewdeck itself needs. Use a spare screen.

- **Screen**: one of two tested 4.3" touchscreens, both powered over USB-C:
  - **the Guition JC4880P443** (ESP32-P4, 480x800 MIPI-DSI panel shown in landscape, Wi-Fi through an ESP32-C6): the
    main board, the one Brewdeck is developed and tested on. Installing: [below](#esp32-p4-board). Optional: a small
    8 ohm speaker in its 2-pin speaker socket (CN1, MX1.25; not CN4 "BAT", the battery's) for the sound before a
    sounds.
  - a Sunton ESP32-8048S043-style 800x480 RGB panel with an ESP32-S3 (16 MB flash, 8 MB PSRAM) and GT911 capacitive
    touch. It runs the same screens, shots and steam, but has less: see [ESP32-S3 screen](#esp32-s3-screen). Pins and
    timings: [`firmware/src/board/s3/board.h`](firmware/src/board/s3/board.h).
- **Machine**: a Gaggiuino machine with its Wi-Fi web UI, on the same 2.4 GHz network as the screen. Tested with one
  machine (Gaggiuino core 8aaf6f0 on an STM32U585 board, release c929939, then 11a5ca1 and 12fe499: fine on the
  machine; only a *spare screen* that received such an update is locked, see below); a Gaggiuino update can change
  the protocol.
  Brewdeck keeps one of the machine's three WebSocket connections open and shows up to 24 profiles.

**The Sunton was tested on one unit only**: a spare Gaggiuino Gen 3 screen (the Sunton hardware above) that had not yet
received Gaggiuino's update [v.8aaf6f0](https://github.com/Zer0-bit/gaggiuino/releases/tag/main-8aaf6f0). That update
locks the Gen 3 screen it runs on (it migrates the partitions and sets eFuses), so a screen that has had it cannot take
other firmware; the Gen 3.5 screen is locked too. The same Sunton model bought on its own should work (the flash script
then writes it plainly), but that is untested: if you try one, please say how it went in the
[discussions](https://github.com/pongells/brewdeck/discussions).

## Installing

The ESP32-P4 board first; the ESP32-S3 screen [below](#esp32-s3-screen).

### ESP32-P4 board

The Guition JC4880P443 is a retail board with no flash encryption. It runs every screen live from the machine, through
shots (brewing, review, previous shot, history) and steam, updates itself over Wi-Fi (Menu > About) and can switch to
another interface (Menu > Interface). You need [esptool](https://github.com/espressif/esptool) v5 (`brew install
esptool` or `pip install esptool`) and bash (macOS, Linux). Use the USB-C socket that carries data (on our board the
top one, marked D4D5; the other one only powers it). Its port is `/dev/cu.usbmodem…` on macOS, `/dev/ttyACM0` or
similar on Linux.

**1. Fit a 2.4 GHz antenna.** The board's Wi-Fi (the ESP32-C6) is wired to the small IPEX Gen3 (MHF3) socket on the
module, next to its shield: without an antenna it still joins, but weakly. On our board, by the machine: about -83 dBm
without one, -60 dBm with a 3 cm flexible 2.4 GHz antenna stuck inside the case, away from the board's metal. Plug it
in only with the board unpowered, and press it straight on.

**2. Download a release.** Download `brewdeck-<version>-esp32p4.zip` from
[Releases](https://github.com/pongells/brewdeck/releases), unzip it and open a terminal in its folder. Its INSTALL.txt
holds the same steps.

**3. Back up its flash** (the whole 16 MB), into that folder's `backup/`. It is the only way back to Guition's
firmware: keep a copy somewhere safe too.

```sh
mkdir -p backup
esptool --port /dev/cu.usbmodemXXXX --baud 460800 read-flash 0 0x1000000 backup/p4-guition-original.bin
ls -l backup/p4-guition-original.bin    # must be exactly 16777216 bytes
```

**4. Flash it** (`DRY_RUN=1` shows what it would do):

```sh
GAGGI_BACKUP=backup/p4-guition-original.bin PORT=/dev/cu.usbmodemXXXX ./flash.sh
```

**5. Update its Wi-Fi chip, once.** Boards ship with older ESP32-C6 firmware (with very old versions the first Wi-Fi
join drops at every start). The package's `c6-update/` sends the ESP-Hosted version Brewdeck uses over the board's own
link to the C6 (no network needed; the C6 boots it only when it arrived complete, else it keeps its current firmware;
progress in the [serial log](docs/development.md#serial-log)). Then flash Brewdeck again (step 4):

```sh
GAGGI_BACKUP=backup/p4-guition-original.bin PORT=/dev/cu.usbmodemXXXX ./flash.sh c6-update
```

**6. Set it up on the screen.** It starts on "No Wi-Fi set up": choose your network and type the password. It then
looks for the machine as `gaggiuino.local`; another name or an IP can be set under Menu > Wi-Fi (tap the connected
network, then Machine). On the network the screen is `brewdeck-p4`.

**Updating**: over Wi-Fi. Menu > About shows a newer release with an Install button (the screen checks once a day); if
a new version does not run properly, it goes back to the old one by itself.

**Back to Guition's firmware**: check the backup's size again, then write it back:
`esptool --port /dev/cu.usbmodemXXXX --baud 460800 write-flash 0x0 backup/p4-guition-original.bin`.

**Building it yourself** instead of a release: [Building](#building), then from `firmware/`, with the backup at
`backup/p4-guition-original.bin` in the repository root (or `GAGGI_BACKUP=` pointing at it): `./build.sh ui-p4 --flash`
and, once, `./build.sh p4-c6-update --flash` followed by `ui-p4` again.

Pins: [`firmware/src/board/p4/board.h`](firmware/src/board/p4/board.h).

### ESP32-S3 screen

The Sunton ESP32-8048S043-style board runs the same screens as the P4, live from the machine through shots and steam,
but has less:
- **No updates over Wi-Fi**: it lacks the internal memory for the secure connection to GitHub. Each new release is
  flashed over USB (Updating, below).
- **No other interfaces**: Menu > Interface, and so other UIs such as Ledger, are ESP32-P4 only.
- **Start-up options**: "the previous firmware" only, not "install the newest Brewdeck".
- **No sound**: it has no audio hardware, so Menu > Display has no Sound page.
- **Tested on one unit**: a spare Gaggiuino Gen 3 screen (see [Hardware](#hardware)); a Sunton bought on its own is
  untested.

You need [esptool](https://github.com/espressif/esptool) v5 (`brew install esptool` or `pip install esptool`; esptool
4.x spells the commands `read_flash` / `write_flash`) and bash (macOS, Linux; on Windows untested, WSL may work). The
serial port is `/dev/cu.usbserial-…` on macOS, `/dev/ttyUSB0` or similar on Linux: to find it, list `ls /dev/cu.*`
(Linux: `ls /dev/tty*`) before and after plugging the screen in; the new entry is the screen.

**1. Check the screen** (reads only, writes nothing). "Flash Encryption: Enabled" is a Gaggiuino Gen 3 screen,
"Disabled" a plain board; "Secure download mode" means it is locked and cannot take other firmware.

```sh
esptool --port /dev/cu.usbserial-XXXX get-security-info
```

**2. Download a release.** Download `brewdeck-<version>-esp32s3.zip` from
[Releases](https://github.com/pongells/brewdeck/releases), unzip it and open a terminal in its folder
(`cd brewdeck-<version>-esp32s3`). The next steps run there.

**3. Back up its flash** (the whole 16 MB), into that folder's `backup/`, where `flash.sh` looks for it. It is the only
way back to the original firmware: keep a copy somewhere safe too.

```sh
mkdir -p backup
esptool --port /dev/cu.usbserial-XXXX --baud 460800 read-flash 0 0x1000000 backup/gaggiuino-screen-backup.bin
ls -l backup/gaggiuino-screen-backup.bin    # must be exactly 16777216 bytes
```

**4. Flash it** (a backup kept elsewhere: point `GAGGI_BACKUP` at it):

```sh
PORT=/dev/cu.usbserial-XXXX ./flash.sh
```

`flash.sh` checks the images against their checksums, asks the chip before writing, and never guesses (a wrong choice
would leave the screen unbootable):
- **Encrypted** (a Gaggiuino Gen 3 screen): it writes with `--encrypt` and refuses to run without the 16 MB backup.
- **Plain** (a Sunton board bought on its own): a plain write. It also wants a backup; `NO_BACKUP=1` flashes without
  one (accepted only for a plain board).
- **Locked** (secure download mode) or no answer: it stops without writing anything.

`FLASH_ENC=encrypted` or `plain` states what you expect (the script stops if the chip disagrees); `DRY_RUN=1` shows
the decision and the esptool command without writing. If esptool cannot connect, hold BOOT, tap RST, release BOOT. The
screen restarts by itself after flashing; if the picture looks wrong (stripes, shifted or frozen), unplug and replug
USB.

**5. Set it up on the screen.** It starts on "No Wi-Fi set up": choose your network and type the password. It then
looks for the machine as `gaggiuino.local`; another name or an IP can be set under Menu > Wi-Fi (tap the connected
network, then Machine).

**Updating**: download the new release and flash it the same way (step 4, with your backup). The backup stays valid,
and the screen keeps its Wi-Fi, machine address and settings. (The ESP32-P4 board updates itself over Wi-Fi from
v0.3.0 on: Menu > About.)

**Back to the original firmware**: check the backup's size again (a short file would leave the screen unbootable), then
write it back as it is, **without** `--encrypt` (a Gen 3 backup already holds the encrypted contents):

```sh
esptool --port /dev/cu.usbserial-XXXX --baud 460800 write-flash 0x0 backup/gaggiuino-screen-backup.bin
```

## Building

To build it yourself instead of using a release. Each board is a plain ESP-IDF project, built with ESP-IDF's own
`idf.py`, compiled from source with the settings in `firmware/sdkconfig.base.<chip>` and
`firmware/sdkconfig.brewdeck.<chip>` (on the S3: code and data run from PSRAM, cache line 64 B, an IRAM-safe panel
interrupt, which keeps the picture steady while Wi-Fi is busy).

You need [ESP-IDF](https://docs.espressif.com/projects/esp-idf/en/v5.5.6/esp32s3/get-started/index.html) **v5.5.6**
(the version `build.sh` checks for), CMake, Ninja, git and esptool. On macOS:

```sh
brew install cmake ninja esptool
mkdir -p ~/esp && cd ~/esp
git clone -b v5.5.6 --depth 1 --recurse-submodules --shallow-submodules https://github.com/espressif/esp-idf.git esp-idf-v5.5.6
esp-idf-v5.5.6/install.sh esp32s3,esp32p4,esp32c6
```

`tools/install-idf.sh` does the same (the exact version `build.sh` uses, as CI does). `build.sh` finds it there (or
set `IDF_PATH` to another folder) and loads its environment itself. The first build of
each env downloads the components and compiles everything (a few minutes); later builds take about 30 s.

Make the backup first (step 3 above, into `backup/` at the repository root), then:

```sh
cd firmware
./build.sh ui            # the first run creates include/wifi_config.h (see below)
./build.sh ui --flash    # build, then flash with flash.sh (env PORT=..., GAGGI_BACKUP=path to the backup)
```

`build.sh --flash` runs the same `flash.sh` as a release, on the build's images (in `build/<env>/`). Never flash with
`idf.py flash`: it skips all these checks. `include/wifi_config.h` (git-ignored) can hold your Wi-Fi network and
the machine's name or IP; left as created, the screen starts on "No Wi-Fi set up" and you choose the network there.
Other envs (debug builds, the P4), the touch test and the debug tools: [development](docs/development.md). A release
package is made with `tools/make-release.sh <version> [s3|p4]` (CI makes both for each `v*` tag; notes from
[CHANGELOG.md](CHANGELOG.md)).

## Without hardware

The emulator runs the real UI code in a desktop window against a fake machine that plays a recorded shot and steam
session (`sim/build-emu.sh && sim/emu`, needs SDL2). The same runs in a browser as the
[web demo](https://pongells.github.io/brewdeck/). Tests, renders and the other tools: [development](docs/development.md).

## Your own interface

A UI is built on the core's API and compiled with it into one image; it can live in its own repository, pinned to a
Brewdeck release. Start from the [UI template](https://github.com/pongells/brewdeck-ui-template) and the
[custom UI guide](docs/custom-ui.md). Ideas, ports and interfaces of your own are welcome in the
[discussions](https://github.com/pongells/brewdeck/discussions). UIs in their own repositories can be listed in
[`uis.json`](uis.json): Brewdeck's CI then builds and checks them against every core change
([Getting your UI listed](docs/custom-ui.md#getting-your-ui-listed)).

For an idea of how far that goes, [Ledger](https://github.com/pongells/brewdeck-ui-ledger) is a whole different UI on
the same core: light and printed-looking, sharing no code or look with Brewdeck's own.

<a href="https://github.com/pongells/brewdeck-ui-ledger"><img src="https://raw.githubusercontent.com/pongells/brewdeck-ui-ledger/main/docs/images/ready.png" alt="Ledger, another UI on the Brewdeck core" width="400"></a>

## Project layout

How the parts fit together (board, core, UI, the network tasks, the emulator): [architecture](docs/architecture.md).

| Path | What |
|---|---|
| `firmware/src/core/` | the core: `brewdeck_core.h` (the API a UI is built on), `core.cpp` (setup, loop, settings), `core_state.cpp` (machine state, events, the command rules), the network task (`net.cpp`: finding the machine, REST; `wifi.cpp`: the screen's Wi-Fi; `net_data.cpp`: hand-over to the loop), the WebSocket (`ws.cpp`, decoder `pb.cpp`), REST parsers (`parse.cpp`), profile previews (`preview.cpp`), updates over Wi-Fi (`update.cpp`: finding and checking a release; `ota.cpp`: writing it, the trial and rollback), the start-up options (`recovery.cpp`, drawn by `recovery_view.cpp` with the core's own fonts), the debug web server (`debug_http.cpp`) |
| `firmware/src/board/` | the board layer: `common/` (start-up, GT911 touch, backlight, memory: shared by both boards; `board_core.h` is what the core uses), `s3/` (the Sunton ESP32-S3 RGB panel), `p4/` (the Guition ESP32-P4 DSI panel); each board folder has its `board.h` (pins) |
| `firmware/src/ui_minimal/` | an example UI on the core API alone, to start your own from ([writing your own UI](docs/custom-ui.md)) |
| `firmware/src/touchtest/`, `firmware/src/c6update/` | a touch test (a small UI, both boards), the P4 board's Wi-Fi chip updater |
| `firmware/src/ui/` | Brewdeck's UI: `ui_bridge.cpp` (the core's `bd_ui_*` entry points), screens (`screens/`, one file per screen; `ui.cpp` starts them and takes the live data; `ui_int.h` is what they share; design tokens in `theme.h`) |
| `sim/` | emulator, renderer and recorded machine data |
| `tests/` | host unit tests |
| `docs/` | the [user manual](docs/manual.md) and its animations, [development](docs/development.md), the [architecture](docs/architecture.md), [writing your own UI](docs/custom-ui.md), the [design system](docs/design-system.md), [machine API notes](docs/gaggiuino-api.md), the [WebSocket protocol](docs/ws/README.md) |
| `tools/` | release packaging (`make-release.sh`, `sign-update.sh` for updates over Wi-Fi), the list of outside UIs (`uis.py`, for `uis.json`), protocol listener, manual recorder, screenshot and screen recorder helpers, offline cup picture (`gen_cup.py`), a fake machine from the community profiles (`community_profiles.py`), font edge contrast (`font_contrast.py`), the core's font (`gen_core_font.py`), the ESP-IDF installer (`install-idf.sh`), interface pictures for releases (`release-preview.sh`), frame-time check (`frames.sh`), Wi-Fi signal log (`rssi_log.sh`), a log server (`logserver.py`, `victorialogs/`) |

Debug builds (`ui-debug`, `ui-p4-debug`) add a small web server for screenshots, a screen recorder and remote touch; it has no
password, so use them only on a network you trust ([development](docs/development.md#debug-web-server)).

## Contributing

Pull requests are welcome: see [CONTRIBUTING.md](CONTRIBUTING.md), especially the safety rules for anything that
talks to the machine. Security problems: please report them privately, see [SECURITY.md](SECURITY.md).

## Roadmap

Plans, not promises:

- **Updates over Wi-Fi**: done for the ESP32-P4 (v0.3.0); the ESP32-S3 needs its memory first
  ([#3](https://github.com/pongells/brewdeck/issues/3)).
- **Switching between UIs** from the screen itself ([#5](https://github.com/pongells/brewdeck/issues/5)): done for
  the ESP32-P4 (v0.4.0).
- Maybe: **sounds**, off by default: a beep before the pressure release, perhaps when a shot ends. The ESP32-P4 board
  has a speaker output; the ESP32-S3 board needs a small piezo added.
- Maybe, for fun: **a camera on the ESP32-P4**, watching the shot pour, or taking a picture of you waiting for
  your morning espresso (the chip has a camera interface).

## License

Brewdeck is source-available under the [PolyForm Noncommercial License 1.0.0](LICENSE): you may use, change and share
it for any noncommercial purpose (personal use, hobby projects, research, teaching, charities). Selling it, or using it
in a commercial product or service, is not allowed without the author's permission.

In short: free to use, change and share at home, and contributions are welcome. Selling it, or selling screens that
run it, needs the author's permission: the noncommercial license is there so that the work cannot simply be taken and
sold. To ask about commercial use, open an issue.

The example UI in [`firmware/src/ui_minimal`](firmware/src/ui_minimal) is under the [MIT License](firmware/src/ui_minimal/LICENSE),
so it can be the start of your own UI; it runs on the core, which stays under the noncommercial license.

Brewdeck contains no Gaggiuino code: it talks to the machine through Gaggiuino's documented
[REST API](https://gaggiuino.github.io/#/rest-api/rest-api) and
[WebSocket protocol](https://gaggiuino.github.io/#/rest-api/websocket), with its own decoder. The few WebSocket
fields it reads that those pages do not list are described in [docs/ws/README.md](docs/ws/README.md).

Not covered by Brewdeck's license:
- The recorded machine data in `sim/data/` (test fixtures, and the web demo's fake machine) includes Gaggiuino
  profiles as a machine reports them: built-in ones (as in Gaggiuino's published default profiles) and community ones
  (from [Gaggiuino's community library](https://github.com/Zer0-bit/gaggiuino/tree/community/profiles)). They belong to
  their authors and the Gaggiuino project ([CC BY-NC 4.0](https://creativecommons.org/licenses/by-nc/4.0/)) and are
  here only as test and demo data; they will be replaced if the Gaggiuino project asks.
- The fonts in `firmware/src/ui/fonts/` are generated from [Inter Tight](https://github.com/rsms/inter-tight) and stay under
  the SIL Open Font License 1.1 ([OFL.txt](firmware/src/ui/fonts/OFL.txt)).
- Libraries fetched at build time (LVGL, ESP-IDF and its components) keep their own licenses. Release images
  and the web demo contain them compiled in: their notices and license texts are in
  [THIRD_PARTY_NOTICES.txt](THIRD_PARTY_NOTICES.txt), which every release package includes.

## Status

A personal project, in daily use on one machine, where every screen above has been checked. The first-run setup on a
new Sunton board is untested.
