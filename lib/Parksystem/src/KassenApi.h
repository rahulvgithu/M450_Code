#pragma once
// ============================================================
// HTTP-Schnittstelle der Kasse (Server-Seite), unabhaengig vom
// Transport: Der Webserver auf Pico 1 und der Kassen-Simulator auf
// dem Notebook rufen beide verarbeite() auf. Spezifikation: siehe
// docs/Schnittstellentest_Parksystem.pdf bzw. Kapitel 2 im abgegebenen PDF.
// ============================================================
#include <map>
#include <string>
#include "KasseLogik.h"

struct HttpAnfrage {
    std::string methode;                          // "GET", "POST", ...
    std::string pfad;                             // "/api/bezahlt" (ohne Query)
    std::map<std::string, std::string> parameter; // Query-Parameter, bereits dekodiert
    std::string contentType;                      // Header Content-Type der Anfrage
    std::string body;
};

struct HttpAntwort {
    int status = 200;
    std::string body;  // immer JSON
    std::string allow; // nur bei 405: erlaubte Methoden
};

// Nur im Testbetrieb (Simulator): Kasse zuruecksetzen und Zeit vorspulen
class ITestSteuerung {
public:
    virtual ~ITestSteuerung() {}
    virtual void zuruecksetzen() = 0;
    virtual void vorspulen(unsigned long ms) = 0;
};

class KassenApi {
public:
    static const size_t MAX_BODY_BYTES = 1024;
    static const char *const CONTENT_TYPE_JSON; // "application/json; charset=utf-8"

    // test = nullptr: Test-Endpunkte /api/test/... sind abgeschaltet (Pico)
    explicit KassenApi(KasseLogik &kasse, ITestSteuerung *test = nullptr) : kasse_(kasse), test_(test) {}

    HttpAntwort verarbeite(const HttpAnfrage &anfrage);

    // "kennzeichen=lu%2012345&x=1" -> {kennzeichen: "lu 12345", x: "1"}
    static std::map<std::string, std::string> parseQuery(const std::string &query);
    static std::string urlDecode(const std::string &text);

private:
    HttpAntwort status();
    HttpAntwort bezahlt(const HttpAnfrage &a);
    HttpAntwort einfahrt(const HttpAnfrage &a);
    HttpAntwort ausfahrt(const HttpAnfrage &a);
    HttpAntwort zahlung(const HttpAnfrage &a);
    HttpAntwort hilfe();
    HttpAntwort testReset();
    HttpAntwort testZeit(const HttpAnfrage &a);

    KasseLogik &kasse_;
    ITestSteuerung *test_;
};
