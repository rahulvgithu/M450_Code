#include <Arduino.h>
#include <HTTPClient.h>
#include <Servo.h>
#include <WiFi.h>
#include <ArduinoAdapter.h>
#include <HttpKasse.h>
#include <SchrankenLogik.h>

// ========================================
// PARKSYSTEM - PICO 2 SCHRANKE  (Version: siehe lib/Parksystem/src/Version.h)
//
// Diese Datei enthaelt nur noch die Hardware-Adapter.
// Logik:            lib/Parksystem/src/SchrankenLogik.cpp
// HTTP-Client:      lib/Parksystem/src/HttpKasse.cpp (Auswertung der Antworten)
// Hier nur noch:    Servo und der reine HTTP-Transport ueber WLAN.
//
// Verkabelung: Servo Einfahrt Signal GP8, Servo Ausfahrt Signal GP9 (5 V an VBUS)
// Verbindung zur Kasse: WLAN "Parkhaus-Kasse", http://192.168.42.1
// ========================================

const int SERVO_EIN_PIN = 8;
const int SERVO_AUS_PIN = 9;
const int WINKEL_GESCHLOSSEN = 0;
const int WINKEL_OFFEN = 90;
const unsigned long SERVO_STELLZEIT_MS = 1000; // Servos fahren beim Start in die Grundstellung

// ---------- Adapter, die nur Pico 2 braucht ----------

// ISchranke -> Servo SG90
class ServoSchranke : public ISchranke {
public:
    explicit ServoSchranke(int pin) : pin_(pin) {}
    void begin() { servo_.attach(pin_); }
    void oeffnen() override { servo_.write(WINKEL_OFFEN); }
    void schliessen() override { servo_.write(WINKEL_GESCHLOSSEN); }

private:
    int pin_;
    Servo servo_;
};

// IHttpClient -> HTTPClient ueber WLAN. Nur Transport, keine Auswertung.
class PicoHttpClient : public IHttpClient {
public:
    HttpErgebnis get(const std::string &pfad) override { return senden("GET", pfad, ""); }
    HttpErgebnis post(const std::string &pfad, const std::string &body) override { return senden("POST", pfad, body); }

private:
    HttpErgebnis senden(const char *methode, const std::string &pfad, const std::string &body) {
        HttpErgebnis e; // status 0 = keine Verbindung
        if (WiFi.status() != WL_CONNECTED) return e;
        HTTPClient http;
        http.setTimeout(pico::HTTP_TIMEOUT_MS);
        String url = String("http://") + pico::KASSE_IP + pfad.c_str();
        if (!http.begin(url)) return e;
        const char *kopfzeilen[] = {"Content-Type"};
        http.collectHeaders(kopfzeilen, 1);
        int code;
        if (String(methode) == "POST") {
            http.addHeader("Content-Type", "application/json");
            code = http.POST(body.c_str());
        } else {
            code = http.GET();
        }
        if (code > 0) {
            e.status = code;
            e.contentType = http.header("Content-Type").c_str();
            e.body = http.getString().c_str();
        }
        http.end();
        return e;
    }
};

MillisUhr uhr;
SerialAnzeige anzeige;
ServoSchranke einfahrtSchranke(SERVO_EIN_PIN);
ServoSchranke ausfahrtSchranke(SERVO_AUS_PIN);
PicoHttpClient http;
HttpKasse kasse(http);
SchrankenLogik logik(einfahrtSchranke, ausfahrtSchranke, kasse, uhr, anzeige);

void setup() {
    pico::starteMonitor();
    WiFi.begin(pico::WLAN_SSID, pico::WLAN_PASSWORT); // verbindet im Hintergrund
    einfahrtSchranke.begin();
    ausfahrtSchranke.begin();
    logik.start(); // schliesst beide Schranken
    delay(SERVO_STELLZEIT_MS);
}

void loop() {
    logik.aktualisieren();
    if (Serial.available()) {
        String eingabe = Serial.readStringUntil('\n');
        logik.befehl(eingabe.c_str());
    }
}
