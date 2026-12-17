"""Live-Demo der Schnittstelle Schranke -> Kasse (A07-01).

Schickt Schritt fuer Schritt HTTP-Anfragen an die Kasse und zeigt Anfrage
und Antwort gut lesbar an. Nach jedem Schritt: Enter druecken.

Start:  1. python simulator/kasse_simulator.py --port 8080 --ausgabe   (eigenes Terminal)
        2. python demo.py                (weiter mit Enter)
        python demo.py --ohne-pause      (alles am Stueck, zum Ueben)
        python demo.py --url http://192.168.42.1   (gegen den echten Pico)
"""
import argparse
import json
import os
import sys

import requests

if os.name == "nt":
    os.system("")  # ANSI-Farben im Windows-Terminal einschalten
try:
    sys.stdout.reconfigure(encoding="utf-8")
except AttributeError:
    pass

FETT, GRUEN, GELB, ROT, BLAU, GRAU, ENDE = "\033[1m", "\033[92m", "\033[93m", "\033[91m", "\033[96m", "\033[90m", "\033[0m"

parser = argparse.ArgumentParser()
parser.add_argument("--url", default="http://127.0.0.1:8080")
parser.add_argument("--ohne-pause", action="store_true")
ARGS = parser.parse_args()
URL = ARGS.url.rstrip("/")


def pause():
    if not ARGS.ohne_pause:
        input(f"{GRAU}   [Enter] weiter{ENDE}")


def titel(nr, text, erklaerung):
    print(f"\n{FETT}{BLAU}=== {nr}. {text} ==={ENDE}")
    print(f"{GRAU}   {erklaerung}{ENDE}")


def zeige(methode, pfad, body=None, roh=None, content_type="application/json"):
    anzeige = f"{FETT}{methode} {pfad}{ENDE}"
    if roh is not None:
        anzeige += f"   Body: {roh!r}   Content-Type: {content_type}"
    elif body is not None:
        anzeige += f"   {json.dumps(body, ensure_ascii=False)}"
    print("   -> " + anzeige)
    try:
        if roh is not None:
            r = requests.request(methode, URL + pfad, data=roh.encode(), headers={"Content-Type": content_type}, timeout=3)
        else:
            r = requests.request(methode, URL + pfad, json=body, timeout=3)
    except requests.ConnectionError:
        print(f"   {ROT}Keine Verbindung zu {URL}. Laeuft der Simulator?{ENDE}")
        sys.exit(1)
    farbe = GRUEN if r.status_code < 300 else GELB if r.status_code < 500 else ROT
    extra = f"   Allow: {r.headers['Allow']}" if "Allow" in r.headers else ""
    print(f"   <- {farbe}{FETT}{r.status_code} {r.reason}{ENDE}   {GRAU}{r.headers.get('Content-Type', '')}{extra}{ENDE}")
    print(f"      {farbe}{r.text}{ENDE}")
    return r


def main():
    print(f"{FETT}Demo Schnittstelle Schranke -> Kasse   ({URL}){ENDE}")
    if requests.post(URL + "/api/test/reset", timeout=3).status_code == 200:
        print(f"{GRAU}   Kasse zurueckgesetzt (leer, Zeit 0){ENDE}")
    pause()

    titel(1, "Ist die Kasse bereit?", "GET /api/status -> 200 mit JSON")
    zeige("GET", "/api/status")
    pause()

    titel(2, "Einfahrt", "Schranke meldet LU12345. Kleinschreibung und Leerzeichen werden normalisiert.")
    zeige("POST", "/api/einfahrt", {"kennzeichen": "lu 12345"})
    pause()

    titel(3, "2 Minuten 10 Sekunden parken", "Test-Endpunkt (nur Simulator) spult die Zeit vor")
    zeige("POST", "/api/test/zeit", {"sekunden": 130})
    zeige("GET", "/api/bezahlt?kennzeichen=LU12345")
    print(f"   {GRAU}bezahlt ist ein echter Boolean (false), betragRappen eine Zahl (130 = CHF 1.30){ENDE}")
    pause()

    titel(4, "Ausfahrt ohne Zahlung", "Kasse lehnt ab: 402 mit offenem Betrag -> Schranke bleibt zu")
    zeige("POST", "/api/ausfahrt", {"kennzeichen": "LU12345"})
    pause()

    titel(5, "Fehlerfaelle (Negativtests)", "Jeder Fehler hat einen Statuscode und ein JSON mit fehler + code")
    zeige("GET", "/api/bezahlt")                                   # 400 Parameter fehlt
    zeige("GET", "/api/bezahlt?kennzeichen=ZH54321")               # 404 unbekannt
    zeige("POST", "/api/einfahrt", {"kennzeichen": "XX00000"})     # 422 ungueltig
    zeige("POST", "/api/bezahlt", {})                              # 405 falsche Methode
    zeige("POST", "/api/einfahrt", roh='{"kennzeichen":"LU1"')     # 400 kaputtes JSON
    zeige("POST", "/api/einfahrt", roh='{"kennzeichen":"LU1"}', content_type="text/plain")  # 415
    pause()

    titel(6, "Bezahlen und ausfahren", "Zahlung am Kassenautomaten, danach darf die Schranke oeffnen")
    zeige("POST", "/api/zahlung", {"kennzeichen": "LU12345"})
    zeige("GET", "/api/bezahlt?kennzeichen=LU12345")
    zeige("POST", "/api/ausfahrt", {"kennzeichen": "LU12345"})
    zeige("GET", "/api/bezahlt?kennzeichen=LU12345")
    print(f"   {GRAU}Nach der Ausfahrt ist der Parkvorgang abgeschlossen -> 404{ENDE}")
    print(f"\n{FETT}{GRUEN}Demo fertig.{ENDE}")


if __name__ == "__main__":
    main()
