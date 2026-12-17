#pragma once
// ============================================================
// Schnittstellen zu Hardware und Umgebung.
// Die Logik (KasseLogik, SchrankenLogik, KassenApi, HttpKasse)
// kennt nur diese Schnittstellen. Die echten Implementierungen
// (millis(), Servo, Serial, WLAN/HTTP) stehen in lib/ArduinoAdapter
// und src/main.cpp, die Test Doubles in lib/TestDoubles.
// ============================================================
#include <string>

// Zeit: ersetzt millis()
class IUhr {
public:
    virtual ~IUhr() {}
    virtual unsigned long jetztMs() const = 0;
};

// Ausgabe fuer Fahrer bzw. Kassenpersonal: ersetzt Serial.println()
class IAnzeige {
public:
    virtual ~IAnzeige() {}
    virtual void zeige(const std::string &text) = 0;
};

// Schranke: ersetzt Servo.write()
class ISchranke {
public:
    virtual ~ISchranke() {}
    virtual void oeffnen() = 0;
    virtual void schliessen() = 0;
};

// Antwort der Kasse an die Schranke (bereits ausgewertet)
struct KassenAntwort {
    enum Status {
        OK,               // Anfrage erfolgreich
        ABGELEHNT,        // Kasse hat fachlich abgelehnt (z. B. unbekannt, nicht bezahlt)
        KEINE_VERBINDUNG, // Kasse nicht erreichbar oder Timeout
        STOERUNG          // Kasse hat unerwartet geantwortet (5xx, kein JSON, Feld fehlt ...)
    };
    Status status;
    std::string grund;              // Text fuer den Fahrer bei ABGELEHNT / STOERUNG
    bool bezahlt = false;           // nur bei bezahlStatus()
    unsigned long betragRappen = 0; // nur bei bezahlStatus()
};

// Kasse aus Sicht der Schranke: ersetzt die WLAN/HTTP-Verbindung zu Pico 1
class IKasse {
public:
    virtual ~IKasse() {}
    virtual KassenAntwort einfahrt(const std::string &kennzeichen) = 0;
    virtual KassenAntwort bezahlStatus(const std::string &kennzeichen) = 0;
    virtual KassenAntwort ausfahrt(const std::string &kennzeichen) = 0;
    virtual bool verbunden() = 0;
    virtual bool hilfeRufen() = 0;
};

// Ergebnis eines HTTP-Aufrufs (Client-Seite)
struct HttpErgebnis {
    int status = 0;          // HTTP-Statuscode, 0 = keine Verbindung / Timeout
    std::string contentType; // z. B. "application/json; charset=utf-8"
    std::string body;
};

// HTTP-Transport der Schranke: ersetzt HTTPClient (WLAN)
class IHttpClient {
public:
    virtual ~IHttpClient() {}
    virtual HttpErgebnis get(const std::string &pfadMitQuery) = 0;
    virtual HttpErgebnis post(const std::string &pfad, const std::string &jsonBody) = 0;
};

// Ein Parkvorgang
struct Parkvorgang {
    std::string kennzeichen;
    unsigned long einfahrtMs = 0;
    unsigned long ausfahrtMs = 0;
    unsigned long betragRappen = 0;
    bool bezahlt = false;
};

// Speicherung der Fahrzeuge im Parkhaus
class IParkSpeicher {
public:
    virtual ~IParkSpeicher() {}
    // false, wenn kein Platz mehr frei ist. platz = 1-basierte Platznummer.
    virtual bool hinzufuegen(const Parkvorgang &vorgang, int &platz) = 0;
    virtual Parkvorgang *finde(const std::string &kennzeichen) = 0;
    virtual bool entfernen(const std::string &kennzeichen) = 0;
    virtual void leeren() = 0;
    virtual int anzahl() const = 0;
    virtual int kapazitaet() const = 0;
    // Zugriff auf Platz 1..kapazitaet(), nullptr wenn frei
    virtual const Parkvorgang *platz(int nummer) const = 0;
};
