#pragma once
// ============================================================
// Client-Seite der Schnittstelle (Schranke -> Kasse).
// HttpKasse baut die Anfragen, IHttpClient fuehrt sie aus (WLAN auf
// dem Pico, Stub im Test). Das Auswerten der Antworten steht in
// eigenen Funktionen (namespace antwort) und ist ohne WLAN testbar.
// ============================================================
#include <string>
#include "Schnittstellen.h"

namespace antwort {

// Auswerten einer HTTP-Antwort der Kasse.
// Regeln (Spezifikation Kapitel 2.4):
//   0 (keine Verbindung)            -> KEINE_VERBINDUNG
//   erwarteter Erfolgscode + gueltiges JSON mit allen Feldern -> OK
//   400 / 402 / 404 / 409 / 422      -> ABGELEHNT (Text aus "fehler")
//   alles andere (5xx, 3xx, 418, kaputtes JSON, falscher Typ,
//   fehlendes Feld, falsches Kennzeichen, falscher Content-Type) -> STOERUNG
KassenAntwort einfahrt(const HttpErgebnis &e, const std::string &kennzeichen);
KassenAntwort bezahlt(const HttpErgebnis &e, const std::string &kennzeichen);
KassenAntwort ausfahrt(const HttpErgebnis &e, const std::string &kennzeichen);
bool status(const HttpErgebnis &e);
bool hilfe(const HttpErgebnis &e);

} // namespace antwort

class HttpKasse : public IKasse {
public:
    // GET-Anfragen werden bei KEINE_VERBINDUNG genau einmal wiederholt,
    // POST-Anfragen nie (nicht idempotent, siehe Spezifikation 2.4).
    static const int VERSUCHE_GET = 2;

    explicit HttpKasse(IHttpClient &http) : http_(http) {}

    KassenAntwort einfahrt(const std::string &kennzeichen) override;
    KassenAntwort bezahlStatus(const std::string &kennzeichen) override;
    KassenAntwort ausfahrt(const std::string &kennzeichen) override;
    bool verbunden() override;
    bool hilfeRufen() override;

    static std::string urlEncode(const std::string &text);
    static std::string kennzeichenJson(const std::string &kennzeichen);

private:
    HttpErgebnis getMitWiederholung(const std::string &pfad);
    IHttpClient &http_;
};
