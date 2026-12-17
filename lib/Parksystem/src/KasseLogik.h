#pragma once
// ============================================================
// Logik von Pico 1 (Kasse). Keine Hardware-Aufrufe:
// Zeit, Ausgabe und Speicherung werden ueber den Konstruktor
// uebergeben (Dependency Injection).
// ============================================================
#include <deque>
#include <string>
#include "Schnittstellen.h"
#include "Wanduhr.h"

// Fachlicher Fehler einer Buchung (R-16: Code statt leerem String)
enum class KasseFehler {
    KEIN,
    KENNZEICHEN_FEHLT,
    KENNZEICHEN_UNGUELTIG,
    BEREITS_IM_PARKHAUS,
    PARKHAUS_VOLL,
    UNBEKANNT,
    NICHT_BEZAHLT,
    BEREITS_BEZAHLT,
    ZAHLUNG_FEHLGESCHLAGEN
};

struct KasseErgebnis {
    KasseFehler fehler = KasseFehler::KEIN;
    std::string text; // Meldung fuer den Fahrer, leer bei Erfolg
    bool ok() const { return fehler == KasseFehler::KEIN; }
};

class KasseLogik {
public:
    static const int MAX_HISTORIE = 20;
    static const int MAX_LOG = 30;

    KasseLogik(IUhr &uhr, IParkSpeicher &speicher, IAnzeige &anzeige);

    // Startmeldung und Hilfe
    void start();

    // Eine Zeile vom Kassen-Terminal (T, G, B, X, L, P, H)
    void befehl(const std::string &eingabe);

    // Buchungen (von der Schranke ueber die HTTP-Schnittstelle)
    KasseErgebnis einfahrtBuchen(const std::string &kennzeichen);
    KasseErgebnis ausfahrtBuchen(const std::string &kennzeichen);
    KasseErgebnis zahlungBuchen(const std::string &kennzeichen, bool erfolgreich);
    void hilferuf();

    // Kurzformen (Rueckgabe: leer = OK, sonst Fehlertext)
    std::string einfahrt(const std::string &kennzeichen) { return einfahrtBuchen(kennzeichen).text; }
    std::string ausfahrt(const std::string &kennzeichen) { return ausfahrtBuchen(kennzeichen).text; }

    // Kassen-Terminal
    void bezahlen(const std::string &kennzeichen);
    void zahlungAbbrechen(const std::string &kennzeichen);

    // Abfragen fuer Anzeige, Schnittstelle und Tests
    const Parkvorgang *vorgang(const std::string &kennzeichen) const { return finde(kennzeichen); }
    unsigned long gebuehrRappen(const std::string &kennzeichen) const;
    std::string zeitText(unsigned long ms) const;
    int belegt() const { return speicher_.anzahl(); }
    int kapazitaet() const { return speicher_.kapazitaet(); }

    // Nur fuer Testbetrieb: alle Parkvorgaenge, Historie und Protokoll loeschen
    void zuruecksetzen();
    const std::deque<Parkvorgang> &historie() const { return historie_; }
    const std::deque<std::string> &protokoll() const { return log_; }

private:
    void gebuehrAnzeigen(const std::string &kz);
    void listeAnzeigen();
    void protokollAnzeigen();
    void uhrStellen(const std::string &argument);
    void hilfe();
    void protokolliere(const std::string &text);
    Parkvorgang *finde(const std::string &kz) const;
    unsigned long aktuelleGebuehr(const Parkvorgang &vorgang) const;
    Parkvorgang *findeOderMelde(const std::string &kz);
    Parkvorgang *findeUnbezahltOderMelde(const std::string &kz);
    void verbucheZahlung(Parkvorgang &p);
    KasseErgebnis abgelehnt(KasseFehler fehler, const std::string &text);

    IUhr &uhr_;
    IParkSpeicher &speicher_;
    IAnzeige &anzeige_;
    Wanduhr wanduhr_;

    std::deque<Parkvorgang> historie_;
    std::deque<std::string> log_;
};
