#include "HttpKasse.h"
#include <ArduinoJson.h>
#include "Text.h"

namespace antwort {

static const char *UNGUELTIGE_ANTWORT = "Ungueltige Antwort der Kasse";

static KassenAntwort ergebnis(KassenAntwort::Status s, const std::string &grund = "") {
    KassenAntwort a;
    a.status = s;
    a.grund = grund;
    return a;
}

static bool istJson(const HttpErgebnis &e) {
    return text::beginntMit(text::gross(text::trim(e.contentType)), "APPLICATION/JSON");
}

// Liest ein JSON-Objekt. false, wenn Content-Type oder JSON nicht stimmt.
static bool leseObjekt(const HttpErgebnis &e, JsonDocument &doc) {
    if (!istJson(e)) return false;
    if (deserializeJson(doc, e.body)) return false;
    return doc.is<JsonObject>();
}

static bool kennzeichenStimmt(JsonDocument &doc, const std::string &kz) {
    return doc["kennzeichen"].is<const char *>() && kz == doc["kennzeichen"].as<const char *>();
}

// Fehlertext aus {"fehler": "..."}, sonst Standardtext
static std::string fehlerText(const HttpErgebnis &e, const std::string &standard) {
    JsonDocument doc;
    if (leseObjekt(e, doc) && doc["fehler"].is<const char *>()) {
        std::string t = doc["fehler"].as<const char *>();
        if (!t.empty()) return t;
    }
    return standard;
}

static bool istFachlicherFehler(int status) {
    return status == 400 || status == 402 || status == 404 || status == 409 || status == 422;
}

// Gemeinsame Behandlung von Verbindungsfehlern, fachlichen Fehlern und Stoerungen.
// true = Antwort ist bereits ausgewertet (in "a").
static bool behandleNichtErfolg(const HttpErgebnis &e, int erfolgsStatus, KassenAntwort &a) {
    if (e.status <= 0) {
        a = ergebnis(KassenAntwort::KEINE_VERBINDUNG);
        return true;
    }
    if (e.status == erfolgsStatus) return false;
    if (istFachlicherFehler(e.status)) {
        a = ergebnis(KassenAntwort::ABGELEHNT, fehlerText(e, "Anfrage abgelehnt (HTTP " + text::zahl(e.status) + ")"));
        return true;
    }
    a = ergebnis(KassenAntwort::STOERUNG, "Stoerung der Kasse (HTTP " + text::zahl(e.status) + ")");
    return true;
}

KassenAntwort einfahrt(const HttpErgebnis &e, const std::string &kz) {
    KassenAntwort a;
    if (behandleNichtErfolg(e, 201, a)) return a;
    JsonDocument doc;
    if (!leseObjekt(e, doc) || !kennzeichenStimmt(doc, kz)) return ergebnis(KassenAntwort::STOERUNG, UNGUELTIGE_ANTWORT);
    return ergebnis(KassenAntwort::OK);
}

KassenAntwort bezahlt(const HttpErgebnis &e, const std::string &kz) {
    KassenAntwort a;
    if (behandleNichtErfolg(e, 200, a)) return a;
    JsonDocument doc;
    if (!leseObjekt(e, doc) || !kennzeichenStimmt(doc, kz) || !doc["bezahlt"].is<bool>() ||
        !doc["betragRappen"].is<long>() || doc["betragRappen"].as<long>() < 0) {
        return ergebnis(KassenAntwort::STOERUNG, UNGUELTIGE_ANTWORT);
    }
    a = ergebnis(KassenAntwort::OK);
    a.bezahlt = doc["bezahlt"].as<bool>();
    a.betragRappen = (unsigned long)doc["betragRappen"].as<long>();
    return a;
}

KassenAntwort ausfahrt(const HttpErgebnis &e, const std::string &kz) {
    KassenAntwort a;
    if (e.status == 402) {
        // Nicht bezahlt: offenen Betrag anzeigen, falls die Kasse ihn mitschickt
        JsonDocument doc;
        std::string t = "Bitte zuerst an der Kasse bezahlen";
        if (leseObjekt(e, doc) && doc["betragRappen"].is<long>() && doc["betragRappen"].as<long>() >= 0) {
            t += " (" + text::betrag((unsigned long)doc["betragRappen"].as<long>()) + ")";
        }
        return ergebnis(KassenAntwort::ABGELEHNT, t);
    }
    if (behandleNichtErfolg(e, 200, a)) return a;
    JsonDocument doc;
    if (!leseObjekt(e, doc) || !kennzeichenStimmt(doc, kz)) return ergebnis(KassenAntwort::STOERUNG, UNGUELTIGE_ANTWORT);
    return ergebnis(KassenAntwort::OK);
}

bool status(const HttpErgebnis &e) {
    JsonDocument doc;
    return e.status == 200 && leseObjekt(e, doc) && doc["status"].is<const char *>() &&
           std::string(doc["status"].as<const char *>()) == "bereit";
}

bool hilfe(const HttpErgebnis &e) {
    JsonDocument doc;
    return e.status == 200 && leseObjekt(e, doc) && doc["hilfe"].is<bool>() && doc["hilfe"].as<bool>();
}

} // namespace antwort

// ------------------------------------------------------------
// HttpKasse
// ------------------------------------------------------------

std::string HttpKasse::urlEncode(const std::string &t) {
    static const char *HEX_ZIFFERN = "0123456789ABCDEF";
    std::string out;
    for (unsigned char c : t) {
        if (std::isalnum(c) || c == '-' || c == '_' || c == '.' || c == '~') {
            out += (char)c;
        } else {
            out += '%';
            out += HEX_ZIFFERN[c >> 4];
            out += HEX_ZIFFERN[c & 0x0F];
        }
    }
    return out;
}

std::string HttpKasse::kennzeichenJson(const std::string &kz) {
    JsonDocument doc;
    doc["kennzeichen"] = kz;
    std::string body;
    serializeJson(doc, body);
    return body;
}

HttpErgebnis HttpKasse::getMitWiederholung(const std::string &pfad) {
    HttpErgebnis e;
    for (int versuch = 1; versuch <= VERSUCHE_GET; versuch++) {
        e = http_.get(pfad);
        if (e.status > 0) break;
    }
    return e;
}

KassenAntwort HttpKasse::einfahrt(const std::string &kz) {
    return antwort::einfahrt(http_.post("/api/einfahrt", kennzeichenJson(kz)), kz);
}

KassenAntwort HttpKasse::bezahlStatus(const std::string &kz) {
    return antwort::bezahlt(getMitWiederholung("/api/bezahlt?kennzeichen=" + urlEncode(kz)), kz);
}

KassenAntwort HttpKasse::ausfahrt(const std::string &kz) {
    return antwort::ausfahrt(http_.post("/api/ausfahrt", kennzeichenJson(kz)), kz);
}

bool HttpKasse::verbunden() { return antwort::status(getMitWiederholung("/api/status")); }

bool HttpKasse::hilfeRufen() { return antwort::hilfe(http_.post("/api/hilfe", "{}")); }
