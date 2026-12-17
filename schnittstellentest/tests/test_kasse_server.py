"""Schnittstellentests Server-Seite (Kasse) - A07-01

Black-Box-Tests ueber HTTP. Die Kasse wird nur von aussen angesprochen.
Testfall-IDs S-xx: siehe Spezifikation, Kapitel 3.
Ausfuehren (im Ordner schnittstellentest):  python -m pytest -v
"""
import json
import threading

import pytest
import requests

JSON_TYP = "application/json; charset=utf-8"


def fehler(antwort, status, code):
    """Prueft eine Fehlerantwort nach Spezifikation 2.3."""
    assert antwort.status_code == status, antwort.text
    assert antwort.headers["Content-Type"] == JSON_TYP
    daten = antwort.json()
    assert isinstance(daten["fehler"], str) and daten["fehler"]
    assert daten["code"] == code
    return daten


# =====================================================================
# Positivtests
# =====================================================================

def test_S01_status(kasse):
    a = kasse.get("/api/status")
    assert a.status_code == 200
    assert a.json() == {"status": "bereit", "version": "1.3", "belegt": 0, "kapazitaet": 10}


def test_S02_einfahrt(kasse):
    a = kasse.einfahrt("LU12345")
    assert a.status_code == 201
    daten = a.json()
    assert daten["kennzeichen"] == "LU12345"
    assert isinstance(daten["einfahrt"], str)
    assert daten["belegt"] == 1 and daten["kapazitaet"] == 10


def test_S03_eingefahren_aber_nicht_bezahlt(kasse):
    kasse.einfahrt("LU12345")
    kasse.warte(30)
    a = kasse.bezahlt("LU12345")
    assert a.status_code == 200
    assert a.json() == {"kennzeichen": "LU12345", "bezahlt": False, "betragRappen": 110}


def test_S04_kennzeichen_bezahlt(kasse):
    kasse.einfahrt("LU12345")
    kasse.warte(130)
    z = kasse.zahlung("LU12345")
    assert z.status_code == 200
    assert z.json() == {"kennzeichen": "LU12345", "bezahlt": True, "betragRappen": 130}
    kasse.warte(600)  # Betrag bleibt nach der Zahlung fix
    assert kasse.bezahlt("LU12345").json() == {"kennzeichen": "LU12345", "bezahlt": True, "betragRappen": 130}


def test_S05_ausfahrt_nach_zahlung(kasse):
    kasse.einfahrt("LU12345")
    kasse.warte(130)
    kasse.zahlung("LU12345")
    a = kasse.ausfahrt("LU12345")
    assert a.status_code == 200
    assert a.json()["kennzeichen"] == "LU12345"
    assert a.json()["betragRappen"] == 130
    fehler(kasse.bezahlt("LU12345"), 404, "KENNZEICHEN_UNBEKANNT")  # Vorgang abgeschlossen
    assert kasse.get("/api/status").json()["belegt"] == 0


def test_S06_hilferuf(kasse):
    a = kasse.post("/api/hilfe")
    assert a.status_code == 200
    assert a.json() == {"hilfe": True}


# =====================================================================
# Negativtests
# =====================================================================

def test_S10_unbekanntes_kennzeichen(kasse):
    fehler(kasse.bezahlt("ZH54321"), 404, "KENNZEICHEN_UNBEKANNT")
    fehler(kasse.ausfahrt("ZH54321"), 404, "KENNZEICHEN_UNBEKANNT")
    fehler(kasse.zahlung("ZH54321"), 404, "KENNZEICHEN_UNBEKANNT")


def test_S11_parameter_fehlt(kasse):
    fehler(kasse.get("/api/bezahlt"), 400, "PARAMETER_FEHLT")
    fehler(kasse.get("/api/bezahlt?kz=LU12345"), 400, "PARAMETER_FEHLT")


@pytest.mark.parametrize("query", ["kennzeichen=", "kennzeichen=%20%20", "kennzeichen"])
def test_S12_parameter_leer(kasse, query):
    fehler(kasse.get("/api/bezahlt?" + query), 400, "PARAMETER_LEER")


def test_S13_feld_fehlt_oder_leer(kasse):
    fehler(kasse.post("/api/einfahrt", {}), 400, "FELD_FEHLT")
    fehler(kasse.post("/api/einfahrt", {"kz": "LU12345"}), 400, "FELD_FEHLT")
    fehler(kasse.post("/api/einfahrt", {"kennzeichen": ""}), 400, "FELD_LEER")
    fehler(kasse.post("/api/einfahrt", {"kennzeichen": "   "}), 400, "FELD_LEER")


@pytest.mark.parametrize("body", ['{"kennzeichen":"LU12345"', "kennzeichen=LU12345", "", "null", '"LU12345"'])
def test_S14_ungueltiges_json(kasse, body):
    a = kasse.post("/api/einfahrt", data=body.encode(), headers={"Content-Type": "application/json"})
    fehler(a, 400, "UNGUELTIGES_JSON")


def test_S15_json_array_statt_objekt(kasse):
    fehler(kasse.post("/api/einfahrt", ["LU12345"]), 400, "UNGUELTIGES_JSON")


@pytest.mark.parametrize("wert", [12345, True, None, ["LU12345"], {"nr": "LU12345"}])
def test_S16_falscher_datentyp(kasse, wert):
    a = kasse.post("/api/einfahrt", {"kennzeichen": wert})
    # null zaehlt als "Feld fehlt", alles andere als falscher Typ
    fehler(a, 400, "FELD_FEHLT" if wert is None else "FALSCHER_TYP")


@pytest.mark.parametrize("typ", ["text/plain", "application/x-www-form-urlencoded", ""])
def test_S17_falscher_content_type(kasse, typ):
    a = kasse.post("/api/einfahrt", data=b'{"kennzeichen":"LU12345"}', headers={"Content-Type": typ})
    fehler(a, 415, "FALSCHER_CONTENT_TYPE")
    fehler(kasse.bezahlt("LU12345"), 404, "KENNZEICHEN_UNBEKANNT")  # nichts gebucht


@pytest.mark.parametrize("methode,pfad,erlaubt", [
    ("POST", "/api/bezahlt", "GET"), ("PUT", "/api/bezahlt", "GET"), ("DELETE", "/api/bezahlt", "GET"),
    ("GET", "/api/einfahrt", "POST"), ("GET", "/api/ausfahrt", "POST"), ("PATCH", "/api/zahlung", "POST"),
    ("POST", "/api/status", "GET"), ("GET", "/api/hilfe", "POST"),
])
def test_S18_falsche_http_methode(kasse, methode, pfad, erlaubt):
    a = requests.request(methode, kasse.url + pfad, timeout=2)
    fehler(a, 405, "METHODE_NICHT_ERLAUBT")
    assert a.headers["Allow"] == erlaubt


@pytest.mark.parametrize("pfad", ["/", "/api", "/api/gibtsnicht", "/api/bezahlt/", "/API/STATUS", "/api/Bezahlt"])
def test_S19_unbekannte_url(kasse, pfad):
    fehler(kasse.get(pfad), 404, "URL_UNBEKANNT")


def test_S20_ausfahrt_nicht_bezahlt(kasse):
    kasse.einfahrt("LU12345")
    kasse.warte(75)
    daten = fehler(kasse.ausfahrt("LU12345"), 402, "NICHT_BEZAHLT")
    assert daten["betragRappen"] == 120
    assert kasse.bezahlt("LU12345").status_code == 200  # Fahrzeug noch im Parkhaus


def test_S21_doppelte_einfahrt(kasse):
    kasse.einfahrt("LU12345")
    fehler(kasse.einfahrt("LU12345"), 409, "BEREITS_IM_PARKHAUS")
    assert kasse.get("/api/status").json()["belegt"] == 1


def test_S22_doppelte_zahlung(kasse):
    kasse.einfahrt("LU12345")
    kasse.zahlung("LU12345")
    fehler(kasse.zahlung("LU12345"), 409, "BEREITS_BEZAHLT")


def test_S23_zahlung_fehlgeschlagen(kasse):
    kasse.einfahrt("LU12345")
    kasse.warte(61)
    daten = fehler(kasse.zahlung("LU12345", erfolgreich=False), 402, "ZAHLUNG_FEHLGESCHLAGEN")
    assert daten["betragRappen"] == 120
    assert kasse.bezahlt("LU12345").json()["bezahlt"] is False
    fehler(kasse.post("/api/zahlung", {"kennzeichen": "LU12345", "erfolgreich": "true"}), 400, "FALSCHER_TYP")


def test_S24_parkhaus_voll(kasse):
    for i in range(1, 11):
        assert kasse.einfahrt(f"LU{1000 + i}").status_code == 201
    fehler(kasse.einfahrt("LU2000"), 409, "PARKHAUS_VOLL")


# =====================================================================
# Grenzwerte
# =====================================================================

@pytest.mark.parametrize("kennzeichen", ["XX00000", "LU01234", "LU12A45", "LU", "12345", "GE9999999"])
def test_S30_ungueltiges_format(kasse, kennzeichen):
    fehler(kasse.einfahrt(kennzeichen), 422, "KENNZEICHEN_UNGUELTIG")
    fehler(kasse.bezahlt(kennzeichen), 422, "KENNZEICHEN_UNGUELTIG")


def test_S31_sehr_lange_eingaben(kasse):
    fehler(kasse.einfahrt("LU" + "1" * 500), 422, "KENNZEICHEN_UNGUELTIG")
    fehler(kasse.bezahlt("LU" + "1" * 5000), 422, "KENNZEICHEN_UNGUELTIG")
    fehler(kasse.einfahrt("A" * 2000), 413, "ZU_GROSS")  # Body > 1024 Bytes


@pytest.mark.parametrize("kennzeichen", ["LÜ12345", "LU12345;", "LU<1>", "LU 1'1", "LU 12345", "LU12345\n"])
def test_S32_sonderzeichen_und_umlaute(kasse, kennzeichen):
    a = kasse.einfahrt(kennzeichen)
    if kennzeichen.strip() == "LU12345":  # abschliessender Zeilenumbruch wird wie Leerzeichen entfernt
        assert a.status_code == 201
    else:
        fehler(a, 422, "KENNZEICHEN_UNGUELTIG")


def test_S33_gross_kleinschreibung(kasse):
    assert kasse.einfahrt("lu12345").status_code == 201
    assert kasse.bezahlt("LU12345").json()["kennzeichen"] == "LU12345"
    assert kasse.bezahlt("Lu12345").status_code == 200
    fehler(kasse.einfahrt("LU12345"), 409, "BEREITS_IM_PARKHAUS")


def test_S34_leerzeichen_und_bindestriche(kasse):
    assert kasse.einfahrt("  LU 123-45 ").status_code == 201
    a = kasse.get("/api/bezahlt?kennzeichen=lu%2012345")
    assert a.status_code == 200 and a.json()["kennzeichen"] == "LU12345"
    assert kasse.get("/api/bezahlt?kennzeichen=LU+12345").status_code == 200


@pytest.mark.parametrize("kennzeichen,status", [("BE1", 201), ("GE999999", 201), ("ZH9", 201), ("GE9999999", 422)])
def test_S35_grenzwerte_laenge(kasse, kennzeichen, status):
    assert kasse.einfahrt(kennzeichen).status_code == status


@pytest.mark.parametrize("sekunden,betrag", [(0, 100), (1, 110), (60, 110), (61, 120), (120, 120), (121, 130)])
def test_S36_tarifgrenzen_ueber_die_schnittstelle(kasse, sekunden, betrag):
    kasse.einfahrt("LU12345")
    kasse.warte(sekunden)
    assert kasse.bezahlt("LU12345").json()["betragRappen"] == betrag


# =====================================================================
# Format
# =====================================================================

def test_S40_content_type_immer_json(kasse):
    antworten = [kasse.get("/api/status"), kasse.einfahrt("LU12345"), kasse.bezahlt("LU12345"),
                 kasse.bezahlt("ZH1"), kasse.get("/gibtsnicht"), kasse.post("/api/bezahlt"),
                 kasse.post("/api/einfahrt", data=b"x", headers={"Content-Type": "application/json"})]
    for a in antworten:
        assert a.headers["Content-Type"] == JSON_TYP, a.url
        json.loads(a.text)  # immer gueltiges JSON


def test_S41_felder_und_datentypen(kasse):
    kasse.einfahrt("LU12345")
    daten = kasse.bezahlt("LU12345").json()
    assert set(daten) == {"kennzeichen", "bezahlt", "betragRappen"}
    assert type(daten["kennzeichen"]) is str
    assert type(daten["bezahlt"]) is bool  # true, nicht "true"
    assert type(daten["betragRappen"]) is int and daten["betragRappen"] >= 0
    status = kasse.get("/api/status").json()
    assert set(status) == {"status", "version", "belegt", "kapazitaet"}
    assert type(status["belegt"]) is int and type(status["kapazitaet"]) is int


def test_S42_fehler_haben_immer_fehler_und_code(kasse):
    for a in [kasse.bezahlt("ZH1"), kasse.get("/api/bezahlt"), kasse.get("/x"), kasse.post("/api/status"),
              kasse.einfahrt("XX00000")]:
        assert set(a.json()) == {"fehler", "code"}, a.text


# =====================================================================
# Robustheit
# =====================================================================

def test_S50_viele_anfragen_kurz_nacheinander(kasse):
    kasse.einfahrt("LU12345")
    session = requests.Session()
    for _ in range(200):
        a = session.get(kasse.url + "/api/bezahlt", params={"kennzeichen": "LU12345"}, timeout=2)
        assert a.status_code == 200 and a.json()["bezahlt"] is False
    assert kasse.get("/api/status").json()["belegt"] == 1


def test_S51_anfragen_waehrend_einer_bezahlung(kasse):
    kasse.einfahrt("LU12345")
    kasse.warte(130)
    ergebnisse, fehlerliste = [], []

    def frage():
        for _ in range(20):
            try:
                a = kasse.bezahlt("LU12345")
                ergebnisse.append((a.status_code, a.json()))
            except Exception as e:  # pragma: no cover
                fehlerliste.append(e)

    threads = [threading.Thread(target=frage) for _ in range(5)]
    for t in threads:
        t.start()
    zahlung = kasse.zahlung("LU12345")
    for t in threads:
        t.join()

    assert not fehlerliste
    assert zahlung.status_code == 200
    assert len(ergebnisse) == 100
    for status, daten in ergebnisse:  # jede Antwort ist entweder "vorher" oder "nachher", nie halb
        assert status == 200
        assert (daten["bezahlt"], daten["betragRappen"]) in [(False, 130), (True, 130)]
    assert kasse.bezahlt("LU12345").json()["bezahlt"] is True


def test_S51b_doppelte_parallele_einfahrt(kasse):
    status = []
    threads = [threading.Thread(target=lambda: status.append(kasse.einfahrt("LU12345").status_code))
               for _ in range(5)]
    for t in threads:
        t.start()
    for t in threads:
        t.join()
    assert sorted(status) == [201, 409, 409, 409, 409]


def test_S52_reset_stellt_bekannten_zustand_her(kasse):
    kasse.einfahrt("LU12345")
    kasse.warte(500)
    assert kasse.post("/api/test/reset").json() == {"zurueckgesetzt": True}
    assert kasse.get("/api/status").json()["belegt"] == 0
    kasse.einfahrt("LU12345")
    assert kasse.bezahlt("LU12345").json()["betragRappen"] == 100  # Zeit wieder bei 0
