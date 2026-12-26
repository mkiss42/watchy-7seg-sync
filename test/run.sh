#!/bin/sh
# Runs the logic tests and the simulator. Screens are saved in build/screens.
set -e
cd "$(dirname "$0")/.."
mkdir -p build/screens
L=${LIBS:-build/libs}
[ -d "$L/Adafruit-GFX-Library" ] || git clone -q --depth 1 https://github.com/adafruit/Adafruit-GFX-Library.git "$L/Adafruit-GFX-Library"
[ -d "$L/Time" ] || git clone -q --depth 1 https://github.com/PaulStoffregen/Time.git "$L/Time"
[ -d "$L/Watchy" ] || git clone -q --depth 1 https://github.com/sqfmi/Watchy.git "$L/Watchy"
mkdir -p build/font && cp "$L/Watchy/src/DSEG7_Classic_Bold_53.h" build/font/
G=$L/Adafruit-GFX-Library; [ -f "$G/Adafruit_GFX.cpp" ] && GS=$G || GS=$G/src
SAN="-g -fsanitize=address,undefined -fno-sanitize=alignment"
g++ -std=c++17 -Wall -Wextra $SAN -I Watchy_7SEG_Sync test/host/test_core.cpp -o build/test_core
build/test_core
g++ -std=c++17 -Wall -Wextra $SAN -I Watchy_7SEG_Sync test/host/test_apps.cpp -o build/test_apps
build/test_apps
SRC="Watchy_7SEG_Sync/actions.cpp Watchy_7SEG_Sync/apps.cpp Watchy_7SEG_Sync/ui.cpp Watchy_7SEG_Sync/faces.cpp Watchy_7SEG_Sync/Watchy_7_SEG.cpp"
build_sim() { # output, then extra arguments
  o=$1; shift
  g++ -std=c++17 -w $SAN -DARDUINO=10819 -I test/sim/stub -I Watchy_7SEG_Sync -I "$G" -I "$GS" -I "$L/Time" -I build/font "$@" \
    test/sim/sim.cpp $SRC "$GS/Adafruit_GFX.cpp" "$L/Time/Time.cpp" "$L/Time/DateStrings.cpp" -o "$o"
}
build_sim build/sim
build/sim build/screens
# The dashboard: run "build/portal build/screens" and open http://localhost:8080
build_sim build/portal -DWITH_PORTAL Watchy_7SEG_Sync/portal.cpp Watchy_7SEG_Sync/storage.cpp
