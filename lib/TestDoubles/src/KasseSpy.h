#pragma once
#include <string>
#include <vector>
#include <HttpKasse.h>
#include <KasseLogik.h>
#include <KassenApi.h>
#include <Schnittstellen.h>

// SPY fuer die HTTP-Verbindung Schranke -> Kasse
// Leitet jede HTTP-Anfrage direkt an die ECHTE KassenApi (mit echter
// KasseLogik) weiter und zeichnet Anfrage und Antwort auf. Nur das WLAN
// faellt weg. Zusammen mit dem echten HttpKasse-Client entsteht ein
// Integrationstest beider Seiten der Schnittstelle (Contract-Test).
class HttpSpy : public IHttpClient {
public:
    explicit HttpSpy(KassenApi &api) : api_(api) {}

    HttpErgebnis get(const std::string &pfadMitQuery) override {
        size_t frage = pfadMitQuery.find('?');
        HttpAnfrage a;
        a.methode = "GET";
        a.pfad = pfadMitQuery.substr(0, frage);
        if (frage != std::string::npos) a.parameter = KassenApi::parseQuery(pfadMitQuery.substr(frage + 1));
        anfragen.push_back("GET " + pfadMitQuery);
        return senden(a);
    }

    HttpErgebnis post(const std::string &pfad, const std::string &jsonBody) override {
        HttpAnfrage a;
        a.methode = "POST";
        a.pfad = pfad;
        a.contentType = "application/json";
        a.body = jsonBody;
        anfragen.push_back("POST " + pfad + " " + jsonBody);
        return senden(a);
    }

    std::vector<std::string> anfragen;     // was die Schranke gesendet hat
    std::vector<HttpErgebnis> antworten;   // was die Kasse geantwortet hat

private:
    HttpErgebnis senden(const HttpAnfrage &a) {
        HttpAntwort r = api_.verarbeite(a);
        HttpErgebnis e;
        e.status = r.status;
        e.contentType = KassenApi::CONTENT_TYPE_JSON;
        e.body = r.body;
        antworten.push_back(e);
        return e;
    }

    KassenApi &api_;
};

// SPY fuer IKasse: echter HttpKasse-Client ueber den HttpSpy an die echte Kasse
class KasseSpy : public IKasse {
public:
    explicit KasseSpy(KasseLogik &echteKasse) : api_(echteKasse), http(api_), client_(http) {}

    KassenAntwort einfahrt(const std::string &kz) override { return client_.einfahrt(kz); }
    KassenAntwort bezahlStatus(const std::string &kz) override { return client_.bezahlStatus(kz); }
    KassenAntwort ausfahrt(const std::string &kz) override { return client_.ausfahrt(kz); }
    bool verbunden() override { return client_.verbunden(); }
    bool hilfeRufen() override { return client_.hilfeRufen(); }

private:
    KassenApi api_;

public:
    HttpSpy http; // http.anfragen / http.antworten fuer die Pruefung im Test

private:
    HttpKasse client_;
};
