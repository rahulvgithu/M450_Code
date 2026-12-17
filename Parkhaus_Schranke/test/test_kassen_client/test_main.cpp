// ============================================================
// Schnittstellentests Client-Seite (Schranke) - A07-01
// Ausfuehren: pio test -e native   (im Ordner Parkhaus_Schranke)
//
// Die Schranke muss mit JEDER Antwort der Kasse umgehen koennen, auch mit
// solchen, die die echte Kasse nie liefert. HttpClientStub liefert diese
// Antworten; geprueft werden die Auswertung (antwort::...), der HTTP-Client
// (HttpKasse: Anfragen, Wiederholung) und das Verhalten der Schranke.
// Testfall-IDs C-xx: siehe Spezifikation, Kapitel 4.
// ============================================================
#include <unity.h>
#include <HttpKasse.h>
#include <SchrankenLogik.h>
#include <AnzeigeDoubles.h>
#include <HttpClientStub.h>
#include <SchrankeMock.h>
#include <UhrFake.h>

static const char *JSON = "application/json; charset=utf-8";

// Schranke mit echtem HttpKasse-Client, nur der HTTP-Transport ist ein Stub
struct Schranke {
    HttpClientStub http;
    HttpKasse kasse{http};
    SchrankeMock ein, aus;
    UhrFake uhr;
    AnzeigeMock anzeige;
    SchrankenLogik logik{ein, aus, kasse, uhr, anzeige};
};

static HttpErgebnis antwortVon(int status, const std::string &body, const std::string &contentType = JSON) {
    HttpErgebnis e;
    e.status = status;
    e.body = body;
    e.contentType = contentType;
    return e;
}

void setUp() {}
void tearDown() {}

// ---------------- Positivfaelle ----------------

void test_C01_bezahlt_true_oeffnet_ausfahrt() {
    Schranke s;
    s.http.antworte(200, R"({"kennzeichen":"LU12345","bezahlt":true,"betragRappen":130})")
        .antworte(200, R"({"kennzeichen":"LU12345","betragRappen":130,"ausfahrt":"13:50:02"})");
    s.logik.fahrzeugAnAusfahrt("LU12345");
    TEST_ASSERT_EQUAL_INT(1, s.aus.anzahlOeffnen);
    TEST_ASSERT_EQUAL_INT(2, (int)s.http.aufrufe.size());
    TEST_ASSERT_EQUAL_STRING("GET /api/bezahlt?kennzeichen=LU12345", s.http.aufrufe[0].c_str());
    TEST_ASSERT_EQUAL_STRING("POST /api/ausfahrt {\"kennzeichen\":\"LU12345\"}", s.http.aufrufe[1].c_str());
}

void test_C02_bezahlt_false_bleibt_zu_ohne_ausfahrt_buchung() {
    Schranke s;
    s.http.antworte(200, R"({"kennzeichen":"LU12345","bezahlt":false,"betragRappen":110})");
    s.logik.fahrzeugAnAusfahrt("LU12345");
    TEST_ASSERT_EQUAL_INT(0, s.aus.anzahlOeffnen);
    TEST_ASSERT_EQUAL_INT(1, (int)s.http.aufrufe.size()); // kein POST /api/ausfahrt
    TEST_ASSERT_TRUE(s.anzeige.enthaelt("ABGELEHNT: Bitte zuerst an der Kasse bezahlen (CHF 1.10)."));
}

void test_C16_einfahrt_201_oeffnet_und_sendet_json() {
    Schranke s;
    s.http.antworte(201, R"({"kennzeichen":"LU12345","einfahrt":"13:36:12","belegt":1,"kapazitaet":10})");
    s.logik.fahrzeugAnEinfahrt("lu 12345");
    TEST_ASSERT_EQUAL_INT(1, s.ein.anzahlOeffnen);
    TEST_ASSERT_EQUAL_STRING("POST /api/einfahrt {\"kennzeichen\":\"LU12345\"}", s.http.aufrufe[0].c_str());
}

// ---------------- Fachliche Fehler der Kasse (4xx) ----------------

void test_C03_404_unbekannt_bleibt_zu() {
    Schranke s;
    s.http.antworte(404, R"({"fehler":"Kein aktiver Parkvorgang","code":"KENNZEICHEN_UNBEKANNT"})");
    s.logik.fahrzeugAnAusfahrt("ZH54321");
    TEST_ASSERT_EQUAL_INT(0, s.aus.anzahlOeffnen);
    TEST_ASSERT_TRUE(s.anzeige.enthaelt("ABGELEHNT: Kein aktiver Parkvorgang."));
}

void test_C04_400_und_409_zeigen_text_der_kasse() {
    KassenAntwort a = antwort::bezahlt(antwortVon(400, R"({"fehler":"Parameter kennzeichen fehlt","code":"PARAMETER_FEHLT"})"), "LU1");
    TEST_ASSERT_EQUAL_INT(KassenAntwort::ABGELEHNT, a.status);
    TEST_ASSERT_EQUAL_STRING("Parameter kennzeichen fehlt", a.grund.c_str());

    Schranke s;
    s.http.antworte(409, R"({"fehler":"Parkhaus voll","code":"PARKHAUS_VOLL"})");
    s.logik.fahrzeugAnEinfahrt("LU12345");
    TEST_ASSERT_EQUAL_INT(0, s.ein.anzahlOeffnen);
    TEST_ASSERT_TRUE(s.anzeige.enthaelt("ABGELEHNT: Parkhaus voll."));
}

void test_C14_402_bei_ausfahrt_mit_und_ohne_betrag() {
    KassenAntwort mit = antwort::ausfahrt(
        antwortVon(402, R"({"fehler":"Nicht bezahlt","code":"NICHT_BEZAHLT","betragRappen":120})"), "LU1");
    TEST_ASSERT_EQUAL_INT(KassenAntwort::ABGELEHNT, mit.status);
    TEST_ASSERT_EQUAL_STRING("Bitte zuerst an der Kasse bezahlen (CHF 1.20)", mit.grund.c_str());

    KassenAntwort ohne = antwort::ausfahrt(antwortVon(402, "kaputt", "text/plain"), "LU1");
    TEST_ASSERT_EQUAL_INT(KassenAntwort::ABGELEHNT, ohne.status);
    TEST_ASSERT_EQUAL_STRING("Bitte zuerst an der Kasse bezahlen", ohne.grund.c_str());
}

void test_C17_fehlerantwort_ohne_json_bekommt_standardtext() {
    KassenAntwort a = antwort::bezahlt(antwortVon(404, "<html>Not Found</html>", "text/html"), "LU1");
    TEST_ASSERT_EQUAL_INT(KassenAntwort::ABGELEHNT, a.status);
    TEST_ASSERT_EQUAL_STRING("Anfrage abgelehnt (HTTP 404)", a.grund.c_str());
}

// ---------------- Unerwartete Antworten (Stoerung) ----------------

void test_C05_http_500_ist_stoerung_schranke_bleibt_zu() {
    Schranke s;
    s.http.antworte(500, R"({"fehler":"Interner Fehler"})");
    s.logik.fahrzeugAnAusfahrt("LU12345");
    TEST_ASSERT_EQUAL_INT(0, s.aus.anzahlOeffnen);
    TEST_ASSERT_TRUE(s.anzeige.enthaelt("FEHLER: Stoerung der Kasse (HTTP 500). Bitte Personal rufen."));
    TEST_ASSERT_TRUE(s.anzeige.enthaelt("Ausfahrtsschranke bleibt GESCHLOSSEN"));
}

void test_C06_kein_gueltiges_json_ist_stoerung() {
    Schranke s;
    s.http.antworte(200, R"({"kennzeichen":"LU12345","bezahlt":tru)");
    s.logik.fahrzeugAnAusfahrt("LU12345");
    TEST_ASSERT_EQUAL_INT(0, s.aus.anzahlOeffnen);
    TEST_ASSERT_TRUE(s.anzeige.enthaelt("FEHLER: Ungueltige Antwort der Kasse. Bitte Personal rufen."));
    TEST_ASSERT_EQUAL_INT(KassenAntwort::STOERUNG, antwort::bezahlt(antwortVon(200, ""), "LU1").status);
    TEST_ASSERT_EQUAL_INT(KassenAntwort::STOERUNG, antwort::bezahlt(antwortVon(200, "[1,2]"), "LU1").status);
}

void test_C07_feld_fehlt_ist_stoerung() {
    const char *ohneBezahlt = R"({"kennzeichen":"LU1","betragRappen":110})";
    const char *ohneBetrag = R"({"kennzeichen":"LU1","bezahlt":true})";
    const char *ohneKennzeichen = R"({"bezahlt":true,"betragRappen":110})";
    TEST_ASSERT_EQUAL_INT(KassenAntwort::STOERUNG, antwort::bezahlt(antwortVon(200, ohneBezahlt), "LU1").status);
    TEST_ASSERT_EQUAL_INT(KassenAntwort::STOERUNG, antwort::bezahlt(antwortVon(200, ohneBetrag), "LU1").status);
    TEST_ASSERT_EQUAL_INT(KassenAntwort::STOERUNG, antwort::bezahlt(antwortVon(200, ohneKennzeichen), "LU1").status);
}

void test_C08_falscher_datentyp_ist_stoerung() {
    // "true" als String statt true: die Schranke darf NICHT oeffnen
    Schranke s;
    s.http.antworte(200, R"({"kennzeichen":"LU12345","bezahlt":"true","betragRappen":130})");
    s.logik.fahrzeugAnAusfahrt("LU12345");
    TEST_ASSERT_EQUAL_INT(0, s.aus.anzahlOeffnen);
    TEST_ASSERT_EQUAL_INT(1, (int)s.http.aufrufe.size());
    TEST_ASSERT_EQUAL_INT(KassenAntwort::STOERUNG,
                          antwort::bezahlt(antwortVon(200, R"({"kennzeichen":"LU1","bezahlt":1,"betragRappen":1})"), "LU1").status);
    TEST_ASSERT_EQUAL_INT(KassenAntwort::STOERUNG,
                          antwort::bezahlt(antwortVon(200, R"({"kennzeichen":"LU1","bezahlt":true,"betragRappen":"110"})"), "LU1").status);
}

void test_C09_antwort_fuer_anderes_kennzeichen_ist_stoerung() {
    Schranke s;
    s.http.antworte(200, R"({"kennzeichen":"ZH54321","bezahlt":true,"betragRappen":130})");
    s.logik.fahrzeugAnAusfahrt("LU12345");
    TEST_ASSERT_EQUAL_INT(0, s.aus.anzahlOeffnen);
    TEST_ASSERT_TRUE(s.anzeige.enthaelt("Ungueltige Antwort der Kasse"));
}

void test_C10_falscher_content_type_ist_stoerung() {
    KassenAntwort a = antwort::bezahlt(
        antwortVon(200, R"({"kennzeichen":"LU1","bezahlt":true,"betragRappen":1})", "text/html"), "LU1");
    TEST_ASSERT_EQUAL_INT(KassenAntwort::STOERUNG, a.status);
}

void test_C15_unerwartete_statuscodes_sind_stoerung() {
    for (int status : {201, 204, 301, 302, 401, 403, 418, 503}) {
        KassenAntwort a = antwort::bezahlt(antwortVon(status, R"({"kennzeichen":"LU1","bezahlt":true,"betragRappen":1})"), "LU1");
        TEST_ASSERT_EQUAL_INT_MESSAGE(KassenAntwort::STOERUNG, a.status, std::to_string(status).c_str());
    }
}

void test_C19_negativer_betrag_ist_stoerung() {
    KassenAntwort a = antwort::bezahlt(antwortVon(200, R"({"kennzeichen":"LU1","bezahlt":false,"betragRappen":-5})"), "LU1");
    TEST_ASSERT_EQUAL_INT(KassenAntwort::STOERUNG, a.status);
}

// ---------------- Keine Verbindung / Timeout / Wiederholung ----------------

void test_C11_timeout_bei_get_wird_einmal_wiederholt_dann_zu() {
    Schranke s;
    s.http.timeout();
    s.logik.fahrzeugAnAusfahrt("LU12345");
    TEST_ASSERT_EQUAL_INT(2, (int)s.http.aufrufe.size()); // 1 Versuch + 1 Wiederholung
    TEST_ASSERT_EQUAL_INT(0, s.aus.anzahlOeffnen);
    TEST_ASSERT_TRUE(s.anzeige.enthaelt("FEHLER: Keine Verbindung zur Kasse (Pico 1). Bitte Personal rufen."));
}

void test_C12_wiederholung_nach_timeout_erfolgreich() {
    Schranke s;
    s.http.timeout()
        .antworte(200, R"({"kennzeichen":"LU12345","bezahlt":true,"betragRappen":130})")
        .antworte(200, R"({"kennzeichen":"LU12345","betragRappen":130,"ausfahrt":"13:50:02"})");
    s.logik.fahrzeugAnAusfahrt("LU12345");
    TEST_ASSERT_EQUAL_INT(1, s.aus.anzahlOeffnen);
    TEST_ASSERT_EQUAL_INT(3, (int)s.http.aufrufe.size()); // GET, GET (Wiederholung), POST
}

void test_C13_timeout_bei_post_wird_nicht_wiederholt() {
    Schranke s;
    s.http.timeout();
    s.logik.fahrzeugAnEinfahrt("LU12345");
    TEST_ASSERT_EQUAL_INT(1, (int)s.http.aufrufe.size()); // POST ist nicht idempotent
    TEST_ASSERT_EQUAL_INT(0, s.ein.anzahlOeffnen);
    TEST_ASSERT_TRUE(s.anzeige.enthaelt("Einfahrtsschranke bleibt GESCHLOSSEN"));
}

void test_C13b_timeout_bei_post_ausfahrt_bleibt_zu() {
    Schranke s;
    s.http.antworte(200, R"({"kennzeichen":"LU12345","bezahlt":true,"betragRappen":130})").timeout();
    s.logik.fahrzeugAnAusfahrt("LU12345");
    TEST_ASSERT_EQUAL_INT(0, s.aus.anzahlOeffnen);
    TEST_ASSERT_EQUAL_INT(2, (int)s.http.aufrufe.size()); // GET + POST, POST ohne Wiederholung
}

// ---------------- Format der Anfragen / Status / Hilfe ----------------

void test_C18_kennzeichen_wird_in_der_url_kodiert() {
    TEST_ASSERT_EQUAL_STRING("LU12345", HttpKasse::urlEncode("LU12345").c_str());
    TEST_ASSERT_EQUAL_STRING("LU%20%26%3D1", HttpKasse::urlEncode("LU &=1").c_str());
    TEST_ASSERT_EQUAL_STRING("L%C3%9C1", HttpKasse::urlEncode("L\xC3\x9C" "1").c_str()); // Umlaut
    TEST_ASSERT_EQUAL_STRING("{\"kennzeichen\":\"A\\\"B\"}", HttpKasse::kennzeichenJson("A\"B").c_str());
}

void test_C20_status_und_hilfe() {
    TEST_ASSERT_TRUE(antwort::status(antwortVon(200, R"({"status":"bereit","version":"1.3","belegt":0,"kapazitaet":10})")));
    TEST_ASSERT_FALSE(antwort::status(antwortVon(200, R"({"status":"wartung"})")));
    TEST_ASSERT_FALSE(antwort::status(antwortVon(500, R"({"status":"bereit"})")));
    TEST_ASSERT_FALSE(antwort::status(antwortVon(0, "")));
    TEST_ASSERT_TRUE(antwort::hilfe(antwortVon(200, R"({"hilfe":true})")));
    TEST_ASSERT_FALSE(antwort::hilfe(antwortVon(200, R"({"hilfe":"true"})")));

    Schranke s;
    s.http.antworte(500, "");
    s.logik.befehl("Z");
    TEST_ASSERT_TRUE(s.anzeige.enthaelt("Verbindung Kasse:  KEINE VERBINDUNG"));
}

int main() {
    UNITY_BEGIN();
    RUN_TEST(test_C01_bezahlt_true_oeffnet_ausfahrt);
    RUN_TEST(test_C02_bezahlt_false_bleibt_zu_ohne_ausfahrt_buchung);
    RUN_TEST(test_C16_einfahrt_201_oeffnet_und_sendet_json);
    RUN_TEST(test_C03_404_unbekannt_bleibt_zu);
    RUN_TEST(test_C04_400_und_409_zeigen_text_der_kasse);
    RUN_TEST(test_C14_402_bei_ausfahrt_mit_und_ohne_betrag);
    RUN_TEST(test_C17_fehlerantwort_ohne_json_bekommt_standardtext);
    RUN_TEST(test_C05_http_500_ist_stoerung_schranke_bleibt_zu);
    RUN_TEST(test_C06_kein_gueltiges_json_ist_stoerung);
    RUN_TEST(test_C07_feld_fehlt_ist_stoerung);
    RUN_TEST(test_C08_falscher_datentyp_ist_stoerung);
    RUN_TEST(test_C09_antwort_fuer_anderes_kennzeichen_ist_stoerung);
    RUN_TEST(test_C10_falscher_content_type_ist_stoerung);
    RUN_TEST(test_C15_unerwartete_statuscodes_sind_stoerung);
    RUN_TEST(test_C19_negativer_betrag_ist_stoerung);
    RUN_TEST(test_C11_timeout_bei_get_wird_einmal_wiederholt_dann_zu);
    RUN_TEST(test_C12_wiederholung_nach_timeout_erfolgreich);
    RUN_TEST(test_C13_timeout_bei_post_wird_nicht_wiederholt);
    RUN_TEST(test_C13b_timeout_bei_post_ausfahrt_bleibt_zu);
    RUN_TEST(test_C18_kennzeichen_wird_in_der_url_kodiert);
    RUN_TEST(test_C20_status_und_hilfe);
    return UNITY_END();
}
