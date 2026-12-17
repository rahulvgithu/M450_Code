// ============================================================
// Kassen-Simulator (C++-Teil): dieselbe KassenApi, KasseLogik und
// derselbe RamParkSpeicher wie auf Pico 1, als DLL fuer den
// Python-HTTP-Server kasse_simulator.py.
//
// Unterschiede zum Pico:
//  - Zeit laeuft nur, wenn ein Test sie vorspult (POST /api/test/zeit),
//    damit Betraege reproduzierbar sind.
//  - Test-Endpunkte /api/test/reset und /api/test/zeit sind aktiv.
// ============================================================
#include <KassenApi.h>
#include <KasseLogik.h>
#include <RamParkSpeicher.h>
#include <cstdio>
#include <cstring>

#ifdef _WIN32
#define EXPORT extern "C" __declspec(dllexport)
#else
#define EXPORT extern "C"
#endif

class SimUhr : public IUhr {
public:
    unsigned long jetztMs() const override { return ms_; }
    void vorspulen(unsigned long ms) { ms_ += ms; }
    void zuruecksetzen() { ms_ = 0; }

private:
    unsigned long ms_ = 0;
};

class KonsolenAnzeige : public IAnzeige {
public:
    void zeige(const std::string &text) override {
        if (ausgabe) std::fprintf(stderr, "[Kasse] %s\n", text.c_str());
    }
    bool ausgabe = false;
};

struct Simulator : public ITestSteuerung {
    SimUhr uhr;
    KonsolenAnzeige anzeige;
    RamParkSpeicher<10> speicher;
    KasseLogik kasse{uhr, speicher, anzeige};
    KassenApi api{kasse, this};

    void zuruecksetzen() override {
        kasse.zuruecksetzen();
        uhr.zuruecksetzen();
    }
    void vorspulen(unsigned long ms) override { uhr.vorspulen(ms); }
};

static Simulator sim;

static void kopiere(const std::string &text, char *ziel, int max) {
    if (ziel == nullptr || max <= 0) return;
    std::strncpy(ziel, text.c_str(), (size_t)max - 1);
    ziel[max - 1] = '\0';
}

EXPORT void kasse_ausgabe(int an) { sim.anzeige.ausgabe = an != 0; }

// Verarbeitet eine HTTP-Anfrage. Rueckgabe: HTTP-Statuscode.
EXPORT int kasse_anfrage(const char *methode, const char *pfad, const char *query, const char *contentType,
                         const char *body, int bodyLaenge, char *antwort, int antwortMax, char *allow, int allowMax) {
    HttpAnfrage a;
    a.methode = methode ? methode : "";
    a.pfad = pfad ? pfad : "";
    a.parameter = KassenApi::parseQuery(query ? query : "");
    a.contentType = contentType ? contentType : "";
    if (body != nullptr && bodyLaenge > 0) a.body.assign(body, (size_t)bodyLaenge);
    HttpAntwort r = sim.api.verarbeite(a);
    kopiere(r.body, antwort, antwortMax);
    kopiere(r.allow, allow, allowMax);
    return r.status;
}
