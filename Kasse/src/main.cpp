#include <Arduino.h>
#include <WebServer.h>
#include <WiFi.h>
#include <ArduinoAdapter.h>
#include <KassenApi.h>
#include <KasseLogik.h>
#include <RamParkSpeicher.h>

// ========================================
// PARKSYSTEM - PICO 1 KASSE  (Version: siehe lib/Parksystem/src/Version.h)
//
// Diese Datei enthaelt nur noch die Hardware-Adapter.
// Logik:          lib/Parksystem/src/KasseLogik.cpp
// HTTP-Schnittstelle: lib/Parksystem/src/KassenApi.cpp (Spezifikation: docs/Schnittstellentest_Parksystem.pdf)
//
// Die Kasse oeffnet den WLAN-Access-Point "Parkhaus-Kasse" und beantwortet
// HTTP-Anfragen der Schranke unter http://192.168.42.1/api/...
// ========================================

const int MAX_PARKPLAETZE = 10;

MillisUhr uhr;
SerialAnzeige anzeige;
RamParkSpeicher<MAX_PARKPLAETZE> speicher;
KasseLogik kasse(uhr, speicher, anzeige);
KassenApi api(kasse); // ohne Teststeuerung: /api/test/... ist auf dem Pico abgeschaltet
WebServer server(pico::KASSE_PORT);

static std::string methodeAlsText(HTTPMethod m) {
    switch (m) {
        case HTTP_GET: return "GET";
        case HTTP_POST: return "POST";
        case HTTP_PUT: return "PUT";
        case HTTP_DELETE: return "DELETE";
        case HTTP_PATCH: return "PATCH";
        case HTTP_HEAD: return "HEAD";
        case HTTP_OPTIONS: return "OPTIONS";
        default: return "ANDERE";
    }
}

// Jede Anfrage geht an die KassenApi, der Webserver uebersetzt nur.
void beantworteAnfrage() {
    HttpAnfrage a;
    a.methode = methodeAlsText(server.method());
    a.pfad = server.uri().c_str();
    a.contentType = server.header("Content-Type").c_str();
    for (int i = 0; i < server.args(); i++) {
        if (server.argName(i) == "plain") {
            a.body = server.arg(i).c_str(); // Request-Body
        } else {
            a.parameter[server.argName(i).c_str()] = server.arg(i).c_str();
        }
    }
    HttpAntwort r = api.verarbeite(a);
    if (!r.allow.empty()) server.sendHeader("Allow", r.allow.c_str());
    server.send(r.status, KassenApi::CONTENT_TYPE_JSON, r.body.c_str());
}

void setup() {
    pico::starteMonitor();
    WiFi.softAP(pico::WLAN_SSID, pico::WLAN_PASSWORT);
    server.collectHeaders("Content-Type");
    server.onNotFound(beantworteAnfrage); // alle URLs: Routing macht die KassenApi
    server.begin();
    kasse.start();
    Serial.print("WLAN ");
    Serial.print(pico::WLAN_SSID);
    Serial.print(" bereit, Kasse unter http://");
    Serial.println(WiFi.softAPIP());
}

void loop() {
    server.handleClient();
    if (Serial.available()) {
        String eingabe = Serial.readStringUntil('\n');
        kasse.befehl(eingabe.c_str());
    }
}
