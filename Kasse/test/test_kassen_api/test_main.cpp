// ============================================================
// Schnittstellentests Server-Seite (Kasse), nativ - A07-01
// Ausfuehren: pio test -e native   (im Ordner Kasse)
//
// Prueft die KassenApi direkt (ohne Netzwerk) mit echter KasseLogik.
// Die gleichen Faelle werden zusaetzlich als Black-Box-Test ueber HTTP
// gegen den Kassen-Simulator geprueft (schnittstellentest/, pytest).
// Testfall-IDs S-xx: siehe Spezifikation, Kapitel 3.
// ============================================================
#include <unity.h>
#include <ArduinoJson.h>
#include <KassenApi.h>
#include <AnzeigeDoubles.h>
#include <ParkSpeicherFake.h>
#include <UhrFake.h>

struct Kasse : public ITestSteuerung {
    UhrFake uhr{0};
    ParkSpeicherFake speicher{10};
    AnzeigeDummy anzeige;
    KasseLogik logik{uhr, speicher, anzeige};
    KassenApi api{logik, this};

    void zuruecksetzen() override { logik.zuruecksetzen(); }
    void vorspulen(unsigned long ms) override { uhr.vorspulen(ms); }

    HttpAntwort get(const std::string &pfad, const std::string &query = "") {
        HttpAnfrage a;
        a.methode = "GET";
        a.pfad = pfad;
        a.parameter = KassenApi::parseQuery(query);
        return api.verarbeite(a);
    }
    HttpAntwort post(const std::string &pfad, const std::string &body,
                     const std::string &contentType = "application/json") {
        HttpAnfrage a;
        a.methode = "POST";
        a.pfad = pfad;
        a.contentType = contentType;
        a.body = body;
        return api.verarbeite(a);
    }
};

static JsonDocument json(const HttpAntwort &a) {
    JsonDocument doc;
    TEST_ASSERT_FALSE_MESSAGE(deserializeJson(doc, a.body), a.body.c_str());
    return doc;
}

static void pruefeFehler(const HttpAntwort &a, int status, const char *code) {
    TEST_ASSERT_EQUAL_INT_MESSAGE(status, a.status, a.body.c_str());
    JsonDocument doc = json(a);
    TEST_ASSERT_TRUE(doc["fehler"].is<const char *>());
    TEST_ASSERT_EQUAL_STRING(code, doc["code"].as<const char *>());
}

void setUp() {}
void tearDown() {}

void test_S01_status() {
    Kasse k;
    HttpAntwort a = k.get("/api/status");
    TEST_ASSERT_EQUAL_INT(200, a.status);
    JsonDocument d = json(a);
    TEST_ASSERT_EQUAL_STRING("bereit", d["status"].as<const char *>());
    TEST_ASSERT_EQUAL_INT(10, d["kapazitaet"].as<int>());
}

void test_S02_bis_S05_kernprozess() {
    Kasse k;
    HttpAntwort ein = k.post("/api/einfahrt", R"({"kennzeichen":"LU12345"})");
    TEST_ASSERT_EQUAL_INT(201, ein.status);
    k.uhr.vorspulen(130000);

    JsonDocument offen = json(k.get("/api/bezahlt", "kennzeichen=LU12345"));
    TEST_ASSERT_TRUE(offen["bezahlt"].is<bool>());
    TEST_ASSERT_FALSE(offen["bezahlt"].as<bool>());
    TEST_ASSERT_EQUAL_INT(130, offen["betragRappen"].as<int>());

    HttpAntwort zahlung = k.post("/api/zahlung", R"({"kennzeichen":"LU12345"})");
    TEST_ASSERT_EQUAL_STRING("{\"kennzeichen\":\"LU12345\",\"bezahlt\":true,\"betragRappen\":130}", zahlung.body.c_str());
    TEST_ASSERT_TRUE(json(k.get("/api/bezahlt", "kennzeichen=LU12345"))["bezahlt"].as<bool>());

    TEST_ASSERT_EQUAL_INT(200, k.post("/api/ausfahrt", R"({"kennzeichen":"LU12345"})").status);
    pruefeFehler(k.get("/api/bezahlt", "kennzeichen=LU12345"), 404, "KENNZEICHEN_UNBEKANNT");
}

void test_S11_S12_parameter_fehlt_oder_leer() {
    Kasse k;
    pruefeFehler(k.get("/api/bezahlt"), 400, "PARAMETER_FEHLT");
    pruefeFehler(k.get("/api/bezahlt", "kennzeichen="), 400, "PARAMETER_LEER");
    pruefeFehler(k.get("/api/bezahlt", "kennzeichen=%20%20"), 400, "PARAMETER_LEER");
}

void test_S13_bis_S17_ungueltige_anfragen() {
    Kasse k;
    pruefeFehler(k.post("/api/einfahrt", R"({"kz":"LU12345"})"), 400, "FELD_FEHLT");
    pruefeFehler(k.post("/api/einfahrt", R"({"kennzeichen":"LU12345")"), 400, "UNGUELTIGES_JSON");
    pruefeFehler(k.post("/api/einfahrt", R"(["LU12345"])"), 400, "UNGUELTIGES_JSON");
    pruefeFehler(k.post("/api/einfahrt", R"({"kennzeichen":12345})"), 400, "FALSCHER_TYP");
    pruefeFehler(k.post("/api/einfahrt", R"({"kennzeichen":"LU12345"})", "text/plain"), 415, "FALSCHER_CONTENT_TYPE");
    pruefeFehler(k.post("/api/einfahrt", R"({"kennzeichen":""})"), 400, "FELD_LEER");
}

void test_S18_S19_methode_und_url() {
    Kasse k;
    HttpAntwort a = k.post("/api/bezahlt", "{}");
    pruefeFehler(a, 405, "METHODE_NICHT_ERLAUBT");
    TEST_ASSERT_EQUAL_STRING("GET", a.allow.c_str());
    TEST_ASSERT_EQUAL_STRING("POST", k.get("/api/einfahrt").allow.c_str());
    pruefeFehler(k.get("/api/gibtsnicht"), 404, "URL_UNBEKANNT");
    pruefeFehler(k.get("/api/bezahlt/", "kennzeichen=LU12345"), 404, "URL_UNBEKANNT");
}

void test_S20_bis_S24_fachliche_fehler() {
    Kasse k;
    k.post("/api/einfahrt", R"({"kennzeichen":"LU12345"})");
    HttpAntwort unbezahlt = k.post("/api/ausfahrt", R"({"kennzeichen":"LU12345"})");
    pruefeFehler(unbezahlt, 402, "NICHT_BEZAHLT");
    TEST_ASSERT_EQUAL_INT(100, json(unbezahlt)["betragRappen"].as<int>());
    pruefeFehler(k.post("/api/einfahrt", R"({"kennzeichen":"lu12345"})"), 409, "BEREITS_IM_PARKHAUS");
    pruefeFehler(k.post("/api/zahlung", R"({"kennzeichen":"LU12345","erfolgreich":false})"), 402,
                 "ZAHLUNG_FEHLGESCHLAGEN");
    pruefeFehler(k.post("/api/zahlung", R"({"kennzeichen":"LU12345","erfolgreich":"ja"})"), 400, "FALSCHER_TYP");
    TEST_ASSERT_EQUAL_INT(200, k.post("/api/zahlung", R"({"kennzeichen":"LU12345"})").status);
    pruefeFehler(k.post("/api/zahlung", R"({"kennzeichen":"LU12345"})"), 409, "BEREITS_BEZAHLT");
    for (int i = 1; i <= 9; i++) k.post("/api/einfahrt", "{\"kennzeichen\":\"BE" + std::to_string(i) + "\"}");
    pruefeFehler(k.post("/api/einfahrt", R"({"kennzeichen":"BE10"})"), 409, "PARKHAUS_VOLL");
}

void test_S30_bis_S35_grenzwerte_kennzeichen() {
    Kasse k;
    pruefeFehler(k.post("/api/einfahrt", R"({"kennzeichen":"XX00000"})"), 422, "KENNZEICHEN_UNGUELTIG");
    pruefeFehler(k.get("/api/bezahlt", "kennzeichen=XX00000"), 422, "KENNZEICHEN_UNGUELTIG");
    pruefeFehler(k.post("/api/einfahrt", "{\"kennzeichen\":\"L\xC3\x9C" "12345\"}"), 422, "KENNZEICHEN_UNGUELTIG");
    pruefeFehler(k.post("/api/einfahrt", "{\"kennzeichen\":\"" + std::string(1100, 'A') + "\"}"), 413, "ZU_GROSS");
    TEST_ASSERT_EQUAL_INT(201, k.post("/api/einfahrt", R"({"kennzeichen":"BE1"})").status);
    TEST_ASSERT_EQUAL_INT(201, k.post("/api/einfahrt", R"({"kennzeichen":"GE999999"})").status);
    pruefeFehler(k.post("/api/einfahrt", R"({"kennzeichen":"GE9999999"})"), 422, "KENNZEICHEN_UNGUELTIG");
    TEST_ASSERT_EQUAL_INT(201, k.post("/api/einfahrt", R"({"kennzeichen":" lu 12345 "})").status);
    TEST_ASSERT_EQUAL_INT(200, k.get("/api/bezahlt", "kennzeichen=lu%2012345").status);
}

void test_S52_test_endpunkte_nur_im_testbetrieb() {
    Kasse k;
    k.post("/api/einfahrt", R"({"kennzeichen":"LU12345"})");
    TEST_ASSERT_EQUAL_INT(200, k.post("/api/test/reset", "").status);
    TEST_ASSERT_EQUAL_INT(0, k.logik.belegt());
    TEST_ASSERT_EQUAL_INT(200, k.post("/api/test/zeit", R"({"sekunden":61})").status);
    TEST_ASSERT_EQUAL_UINT32(61000, k.uhr.jetztMs());

    UhrFake uhr;
    ParkSpeicherFake speicher;
    AnzeigeDummy anzeige;
    KasseLogik logik(uhr, speicher, anzeige);
    KassenApi pico(logik); // ohne Teststeuerung wie auf dem Pico
    HttpAnfrage reset;
    reset.methode = "POST";
    reset.pfad = "/api/test/reset";
    TEST_ASSERT_EQUAL_INT(404, pico.verarbeite(reset).status);
}

int main() {
    UNITY_BEGIN();
    RUN_TEST(test_S01_status);
    RUN_TEST(test_S02_bis_S05_kernprozess);
    RUN_TEST(test_S11_S12_parameter_fehlt_oder_leer);
    RUN_TEST(test_S13_bis_S17_ungueltige_anfragen);
    RUN_TEST(test_S18_S19_methode_und_url);
    RUN_TEST(test_S20_bis_S24_fachliche_fehler);
    RUN_TEST(test_S30_bis_S35_grenzwerte_kennzeichen);
    RUN_TEST(test_S52_test_endpunkte_nur_im_testbetrieb);
    return UNITY_END();
}
