#pragma once
#include <deque>
#include <string>
#include <vector>
#include <Schnittstellen.h>

// STUB (mit Aufzeichnung, also MOCK) fuer IHttpClient (ersetzt HTTPClient + WLAN)
// Liefert der Reihe nach die vorbereiteten Antworten, z. B. kaputtes JSON,
// HTTP 500 oder einen Timeout. Solche Antworten liefert die echte Kasse nie,
// die Schranke muss aber trotzdem sicher reagieren.
class HttpClientStub : public IHttpClient {
public:
    // Vorbereitete Antwort anhaengen; die letzte gilt fuer alle weiteren Aufrufe
    HttpClientStub &antworte(int status, const std::string &body,
                             const std::string &contentType = "application/json; charset=utf-8") {
        HttpErgebnis e;
        e.status = status;
        e.body = body;
        e.contentType = contentType;
        antworten_.push_back(e);
        return *this;
    }
    HttpClientStub &timeout() { return antworte(0, "", ""); }

    HttpErgebnis get(const std::string &pfadMitQuery) override {
        aufrufe.push_back("GET " + pfadMitQuery);
        return naechste();
    }
    HttpErgebnis post(const std::string &pfad, const std::string &jsonBody) override {
        aufrufe.push_back("POST " + pfad + " " + jsonBody);
        return naechste();
    }

    std::vector<std::string> aufrufe;

private:
    HttpErgebnis naechste() {
        if (antworten_.empty()) return HttpErgebnis(); // Timeout
        HttpErgebnis e = antworten_.front();
        if (antworten_.size() > 1) antworten_.pop_front();
        return e;
    }
    std::deque<HttpErgebnis> antworten_;
};
