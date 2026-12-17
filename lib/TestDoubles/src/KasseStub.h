#pragma once
#include <string>
#include <Schnittstellen.h>

// STUB fuer IKasse (ersetzt die WLAN/HTTP-Verbindung zu Pico 1)
// Keine Logik, ignoriert das Kennzeichen und liefert immer die fest
// eingestellte Antwort. So kann die Schranke isoliert getestet werden,
// auch fuer schwer herstellbare Faelle wie "keine Verbindung".
class KasseStub : public IKasse {
public:
    KassenAntwort einfahrt(const std::string &) override { return antwortEinfahrt; }
    KassenAntwort bezahlStatus(const std::string &) override { return antwortBezahlt; }
    KassenAntwort ausfahrt(const std::string &) override { return antwortAusfahrt; }
    bool verbunden() override { return istVerbunden; }
    bool hilfeRufen() override { return istVerbunden; }

    static KasseStub erlaubtAlles() {
        KassenAntwort bezahlt = {KassenAntwort::OK, ""};
        bezahlt.bezahlt = true;
        return KasseStub({KassenAntwort::OK, ""}, bezahlt, {KassenAntwort::OK, ""}, true);
    }
    static KasseStub lehntAb(const std::string &grund) {
        KassenAntwort a = {KassenAntwort::ABGELEHNT, grund};
        return KasseStub(a, a, a, true);
    }
    static KasseStub ohneVerbindung() {
        KassenAntwort a = {KassenAntwort::KEINE_VERBINDUNG, ""};
        return KasseStub(a, a, a, false);
    }
    static KasseStub stoerung(const std::string &grund) {
        KassenAntwort a = {KassenAntwort::STOERUNG, grund};
        return KasseStub(a, a, a, true);
    }
    static KasseStub nichtBezahlt(unsigned long betragRappen) {
        KassenAntwort bezahlt = {KassenAntwort::OK, ""};
        bezahlt.bezahlt = false;
        bezahlt.betragRappen = betragRappen;
        return KasseStub({KassenAntwort::OK, ""}, bezahlt, {KassenAntwort::OK, ""}, true);
    }

    KassenAntwort antwortEinfahrt;
    KassenAntwort antwortBezahlt;
    KassenAntwort antwortAusfahrt;
    bool istVerbunden;

private:
    KasseStub(KassenAntwort ein, KassenAntwort bezahlt, KassenAntwort aus, bool verbunden)
        : antwortEinfahrt(ein), antwortBezahlt(bezahlt), antwortAusfahrt(aus), istVerbunden(verbunden) {}
};
