#include "KassenApi.h"
#include <ArduinoJson.h>
#include <cctype>
#include "Kennzeichen.h"
#include "Text.h"
#include "Version.h"

const char *const KassenApi::CONTENT_TYPE_JSON = "application/json; charset=utf-8";

// ------------------------------------------------------------
// Hilfsfunktionen
// ------------------------------------------------------------

static HttpAntwort json(int status, const JsonDocument &doc) {
    HttpAntwort a;
    a.status = status;
    serializeJson(doc, a.body);
    return a;
}

static HttpAntwort fehler(int status, const char *code, const std::string &text) {
    JsonDocument doc;
    doc["fehler"] = text;
    doc["code"] = code;
    return json(status, doc);
}

static HttpAntwort fehlerAusKasse(const KasseErgebnis &e, const std::string &kz, unsigned long betragRappen) {
    switch (e.fehler) {
        case KasseFehler::KENNZEICHEN_FEHLT: return fehler(400, "FELD_LEER", "Feld kennzeichen ist leer");
        case KasseFehler::KENNZEICHEN_UNGUELTIG: return fehler(422, "KENNZEICHEN_UNGUELTIG", "Ungueltiges Kennzeichen");
        case KasseFehler::BEREITS_IM_PARKHAUS: return fehler(409, "BEREITS_IM_PARKHAUS", "Fahrzeug bereits im Parkhaus");
        case KasseFehler::PARKHAUS_VOLL: return fehler(409, "PARKHAUS_VOLL", "Parkhaus voll");
        case KasseFehler::UNBEKANNT: return fehler(404, "KENNZEICHEN_UNBEKANNT", "Kein aktiver Parkvorgang");
        case KasseFehler::BEREITS_BEZAHLT: return fehler(409, "BEREITS_BEZAHLT", "Bereits bezahlt");
        case KasseFehler::NICHT_BEZAHLT:
        case KasseFehler::ZAHLUNG_FEHLGESCHLAGEN: {
            JsonDocument doc;
            bool nichtBezahlt = e.fehler == KasseFehler::NICHT_BEZAHLT;
            doc["fehler"] = nichtBezahlt ? "Nicht bezahlt" : "Zahlung fehlgeschlagen";
            doc["code"] = nichtBezahlt ? "NICHT_BEZAHLT" : "ZAHLUNG_FEHLGESCHLAGEN";
            doc["kennzeichen"] = kz;
            doc["betragRappen"] = betragRappen;
            return json(402, doc);
        }
        case KasseFehler::KEIN: break;
    }
    return fehler(500, "INTERN", "Interner Fehler");
}

static bool istJsonContentType(const std::string &contentType) {
    std::string ct = text::gross(text::trim(contentType));
    return text::beginntMit(ct, "APPLICATION/JSON");
}

// Prueft Content-Type, Groesse und JSON. Bei Erfolg zeigt objekt auf das JSON-Objekt.
static bool leseJsonObjekt(const HttpAnfrage &a, JsonDocument &doc, HttpAntwort &fehlerAntwort) {
    if (!istJsonContentType(a.contentType)) {
        fehlerAntwort = fehler(415, "FALSCHER_CONTENT_TYPE", "Content-Type muss application/json sein");
        return false;
    }
    if (a.body.size() > KassenApi::MAX_BODY_BYTES) {
        fehlerAntwort = fehler(413, "ZU_GROSS", "Anfrage zu gross (max. 1024 Bytes)");
        return false;
    }
    DeserializationError err = deserializeJson(doc, a.body);
    if (err || !doc.is<JsonObject>()) {
        fehlerAntwort = fehler(400, "UNGUELTIGES_JSON", "Ungueltiges JSON");
        return false;
    }
    return true;
}

// Liest das Pflichtfeld "kennzeichen" (String, nicht leer)
static bool leseKennzeichen(JsonDocument &doc, std::string &kz, HttpAntwort &fehlerAntwort) {
    JsonVariant feld = doc["kennzeichen"];
    if (feld.isNull()) {
        fehlerAntwort = fehler(400, "FELD_FEHLT", "Feld kennzeichen fehlt");
        return false;
    }
    if (!feld.is<const char *>()) {
        fehlerAntwort = fehler(400, "FALSCHER_TYP", "Feld kennzeichen muss ein String sein");
        return false;
    }
    kz = kennzeichen::normalisiere(feld.as<const char *>());
    if (kz.empty()) {
        fehlerAntwort = fehler(400, "FELD_LEER", "Feld kennzeichen ist leer");
        return false;
    }
    return true;
}

// ------------------------------------------------------------
// Routing
// ------------------------------------------------------------

HttpAntwort KassenApi::verarbeite(const HttpAnfrage &a) {
    struct Route {
        const char *pfad;
        const char *methode;
        bool nurTest;
    };
    static const Route ROUTEN[] = {
        {"/api/status", "GET", false},      {"/api/bezahlt", "GET", false},  {"/api/einfahrt", "POST", false},
        {"/api/ausfahrt", "POST", false},   {"/api/zahlung", "POST", false}, {"/api/hilfe", "POST", false},
        {"/api/test/reset", "POST", true},  {"/api/test/zeit", "POST", true},
    };

    for (const Route &r : ROUTEN) {
        if (a.pfad != r.pfad) continue;
        if (r.nurTest && test_ == nullptr) break; // auf dem Pico unbekannt
        if (a.methode != r.methode) {
            HttpAntwort antwort = fehler(405, "METHODE_NICHT_ERLAUBT", "Methode nicht erlaubt");
            antwort.allow = r.methode;
            return antwort;
        }
        std::string p = a.pfad;
        if (p == "/api/status") return status();
        if (p == "/api/bezahlt") return bezahlt(a);
        if (p == "/api/einfahrt") return einfahrt(a);
        if (p == "/api/ausfahrt") return ausfahrt(a);
        if (p == "/api/zahlung") return zahlung(a);
        if (p == "/api/hilfe") return hilfe();
        if (p == "/api/test/reset") return testReset();
        if (p == "/api/test/zeit") return testZeit(a);
    }
    return fehler(404, "URL_UNBEKANNT", "Unbekannte URL");
}

// ------------------------------------------------------------
// Endpunkte
// ------------------------------------------------------------

HttpAntwort KassenApi::status() {
    JsonDocument doc;
    doc["status"] = "bereit";
    doc["version"] = parksystem::VERSION;
    doc["belegt"] = kasse_.belegt();
    doc["kapazitaet"] = kasse_.kapazitaet();
    return json(200, doc);
}

HttpAntwort KassenApi::bezahlt(const HttpAnfrage &a) {
    auto it = a.parameter.find("kennzeichen");
    if (it == a.parameter.end()) return fehler(400, "PARAMETER_FEHLT", "Parameter kennzeichen fehlt");
    std::string kz = kennzeichen::normalisiere(it->second);
    if (kz.empty()) return fehler(400, "PARAMETER_LEER", "Parameter kennzeichen ist leer");
    if (!kennzeichen::istGueltig(kz)) return fehler(422, "KENNZEICHEN_UNGUELTIG", "Ungueltiges Kennzeichen");
    const Parkvorgang *p = kasse_.vorgang(kz);
    if (p == nullptr) return fehler(404, "KENNZEICHEN_UNBEKANNT", "Kein aktiver Parkvorgang");

    JsonDocument doc;
    doc["kennzeichen"] = kz;
    doc["bezahlt"] = p->bezahlt;
    doc["betragRappen"] = kasse_.gebuehrRappen(kz);
    return json(200, doc);
}

HttpAntwort KassenApi::einfahrt(const HttpAnfrage &a) {
    JsonDocument eingabe;
    HttpAntwort fehlerAntwort;
    std::string kz;
    if (!leseJsonObjekt(a, eingabe, fehlerAntwort) || !leseKennzeichen(eingabe, kz, fehlerAntwort)) {
        return fehlerAntwort;
    }
    KasseErgebnis e = kasse_.einfahrtBuchen(kz);
    if (!e.ok()) return fehlerAusKasse(e, kz, 0);

    JsonDocument doc;
    doc["kennzeichen"] = kz;
    doc["einfahrt"] = kasse_.zeitText(kasse_.vorgang(kz)->einfahrtMs);
    doc["belegt"] = kasse_.belegt();
    doc["kapazitaet"] = kasse_.kapazitaet();
    return json(201, doc);
}

HttpAntwort KassenApi::ausfahrt(const HttpAnfrage &a) {
    JsonDocument eingabe;
    HttpAntwort fehlerAntwort;
    std::string kz;
    if (!leseJsonObjekt(a, eingabe, fehlerAntwort) || !leseKennzeichen(eingabe, kz, fehlerAntwort)) {
        return fehlerAntwort;
    }
    if (!kennzeichen::istGueltig(kz)) return fehler(422, "KENNZEICHEN_UNGUELTIG", "Ungueltiges Kennzeichen");
    unsigned long betrag = kasse_.gebuehrRappen(kz);
    KasseErgebnis e = kasse_.ausfahrtBuchen(kz);
    if (!e.ok()) return fehlerAusKasse(e, kz, betrag);

    JsonDocument doc;
    doc["kennzeichen"] = kz;
    doc["betragRappen"] = betrag;
    doc["ausfahrt"] = kasse_.zeitText(kasse_.historie().back().ausfahrtMs);
    return json(200, doc);
}

HttpAntwort KassenApi::zahlung(const HttpAnfrage &a) {
    JsonDocument eingabe;
    HttpAntwort fehlerAntwort;
    std::string kz;
    if (!leseJsonObjekt(a, eingabe, fehlerAntwort) || !leseKennzeichen(eingabe, kz, fehlerAntwort)) {
        return fehlerAntwort;
    }
    bool erfolgreich = true;
    JsonVariant feld = eingabe["erfolgreich"];
    if (!feld.isNull()) {
        if (!feld.is<bool>()) return fehler(400, "FALSCHER_TYP", "Feld erfolgreich muss true oder false sein");
        erfolgreich = feld.as<bool>();
    }
    if (!kennzeichen::istGueltig(kz)) return fehler(422, "KENNZEICHEN_UNGUELTIG", "Ungueltiges Kennzeichen");
    KasseErgebnis e = kasse_.zahlungBuchen(kz, erfolgreich);
    if (!e.ok()) return fehlerAusKasse(e, kz, kasse_.gebuehrRappen(kz));

    JsonDocument doc;
    doc["kennzeichen"] = kz;
    doc["bezahlt"] = true;
    doc["betragRappen"] = kasse_.gebuehrRappen(kz);
    return json(200, doc);
}

HttpAntwort KassenApi::hilfe() {
    kasse_.hilferuf();
    JsonDocument doc;
    doc["hilfe"] = true;
    return json(200, doc);
}

HttpAntwort KassenApi::testReset() {
    test_->zuruecksetzen();
    JsonDocument doc;
    doc["zurueckgesetzt"] = true;
    return json(200, doc);
}

HttpAntwort KassenApi::testZeit(const HttpAnfrage &a) {
    JsonDocument eingabe;
    HttpAntwort fehlerAntwort;
    if (!leseJsonObjekt(a, eingabe, fehlerAntwort)) return fehlerAntwort;
    JsonVariant feld = eingabe["sekunden"];
    if (!feld.is<long>() || feld.as<long>() < 0) {
        return fehler(400, "FALSCHER_TYP", "Feld sekunden muss eine ganze Zahl >= 0 sein");
    }
    test_->vorspulen((unsigned long)feld.as<long>() * 1000UL);
    JsonDocument doc;
    doc["vorgespult"] = feld.as<long>();
    return json(200, doc);
}

// ------------------------------------------------------------
// Query-Parameter
// ------------------------------------------------------------

static int hexWert(char c) {
    if (c >= '0' && c <= '9') return c - '0';
    if (c >= 'a' && c <= 'f') return c - 'a' + 10;
    if (c >= 'A' && c <= 'F') return c - 'A' + 10;
    return -1;
}

std::string KassenApi::urlDecode(const std::string &t) {
    std::string out;
    for (size_t i = 0; i < t.size(); i++) {
        if (t[i] == '+') {
            out += ' ';
        } else if (t[i] == '%' && i + 2 < t.size() && hexWert(t[i + 1]) >= 0 && hexWert(t[i + 2]) >= 0) {
            out += (char)(hexWert(t[i + 1]) * 16 + hexWert(t[i + 2]));
            i += 2;
        } else {
            out += t[i];
        }
    }
    return out;
}

std::map<std::string, std::string> KassenApi::parseQuery(const std::string &query) {
    std::map<std::string, std::string> ergebnis;
    size_t start = 0;
    while (start <= query.size()) {
        size_t ende = query.find('&', start);
        if (ende == std::string::npos) ende = query.size();
        std::string paar = query.substr(start, ende - start);
        if (!paar.empty()) {
            size_t gleich = paar.find('=');
            std::string name = urlDecode(paar.substr(0, gleich));
            std::string wert = gleich == std::string::npos ? "" : urlDecode(paar.substr(gleich + 1));
            if (ergebnis.count(name) == 0) ergebnis[name] = wert; // erster Wert gilt
        }
        start = ende + 1;
    }
    return ergebnis;
}
