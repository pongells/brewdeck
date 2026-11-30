#!/usr/bin/env bash
# Renders the core's start-up options screen in each state: sim/out/recovery_*.png (see sim/render_recovery.cpp).
set -euo pipefail
cd "$(dirname "$0")/.."
mkdir -p sim/out
c++ -std=c++17 -O1 -Wall -Wextra -Werror -Ifirmware/src/core sim/render_recovery.cpp firmware/src/core/recovery_view.cpp \
  -o sim/render_recovery
sim/render_recovery sim/out
python3 sim/topng.py sim/out >/dev/null
ls sim/out/recovery_*.png
