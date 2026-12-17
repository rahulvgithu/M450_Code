#pragma once
// Gemeinsame Hardware-Adapter fuer Pico 1 (Kasse) und Pico 2 (Schranke).
// Echte Implementierungen der Schnittstellen aus lib/Parksystem.
#include <Arduino.h>
#include <Schnittstellen.h>

namespace pico {

const unsigned long USB_BAUD = 115200;                  // serieller Monitor
const unsigned long WARTEZEIT_SERIAL_MONITOR_MS = 2000; // Zeit, um den Monitor nach dem Start zu oeffnen

// WLAN: Die Kasse (Pico 1) oeffnet einen eigenen Access Point,
// die Schranke (Pico 2) verbindet sich damit. Kein Router noetig.
const char *const WLAN_SSID = "Parkhaus-Kasse";
const char *const WLAN_PASSWORT = "parkhaus450";
const char *const KASSE_IP = "192.168.42.1"; // Standard-Adresse des Access Points (arduino-pico)
const int KASSE_PORT = 80;
const unsigned long HTTP_TIMEOUT_MS = 2000;

// USB-Monitor starten
inline void starteMonitor() {
    Serial.begin(USB_BAUD);
    delay(WARTEZEIT_SERIAL_MONITOR_MS);
}

} // namespace pico

// IUhr -> millis()
class MillisUhr : public IUhr {
public:
    unsigned long jetztMs() const override { return millis(); }
};

// IAnzeige -> serieller Monitor (USB)
class SerialAnzeige : public IAnzeige {
public:
    void zeige(const std::string &text) override { Serial.println(text.c_str()); }
};
