#!/usr/bin/env bash
# Baut den Kassen-Simulator (kasse_sim.dll unter Windows/MinGW, sonst kasse_sim.so).
# Voraussetzung: g++ und einmal "pio test -e native" im Ordner Kasse (laedt ArduinoJson).
set -e
HIER="$(cd "$(dirname "$0")" && pwd)"
REPO="$(cd "$HIER/../.." && pwd)"
JSON="$REPO/Kasse/.pio/libdeps/native/ArduinoJson/src"
[ -d "$JSON" ] || { echo "ArduinoJson fehlt. Zuerst im Ordner Kasse: pio test -e native"; exit 1; }
case "$(uname -s)" in
  MINGW*|MSYS*|CYGWIN*) ZIEL="$HIER/kasse_sim.dll"; EXTRA="-static" ;;
  *) ZIEL="$HIER/kasse_sim.so"; EXTRA="-fPIC" ;;
esac
g++ -std=gnu++17 -O2 -shared $EXTRA -o "$ZIEL" "$HIER/kasse_sim.cpp" "$REPO"/lib/Parksystem/src/*.cpp \
    -I"$REPO/lib/Parksystem/src" -I"$JSON"
echo "gebaut: $ZIEL"
