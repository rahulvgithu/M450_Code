"""Gemeinsame Fixtures fuer die Black-Box-Tests der Kasse (Server-Seite).

Standard: Der Kassen-Simulator wird automatisch auf einem freien Port gestartet.
Gegen den echten Pico testen:  KASSE_URL=http://192.168.42.1 pytest
(Tests, die die Test-Endpunkte brauchen, werden dann uebersprungen.)
"""
import os
import socket
import subprocess
import sys
import time

import pytest
import requests

HIER = os.path.dirname(os.path.abspath(__file__))
SIMULATOR = os.path.join(HIER, "..", "simulator", "kasse_simulator.py")
TIMEOUT = 2  # Sekunden, wie HTTP_TIMEOUT_MS der Schranke


def freier_port():
    with socket.socket() as s:
        s.bind(("127.0.0.1", 0))
        return s.getsockname()[1]


@pytest.fixture(scope="session")
def basis_url():
    url = os.environ.get("KASSE_URL")
    if url:
        yield url.rstrip("/")
        return
    port = freier_port()
    prozess = subprocess.Popen([sys.executable, SIMULATOR, "--port", str(port)],
                               stdout=subprocess.PIPE, stderr=subprocess.STDOUT)
    url = f"http://127.0.0.1:{port}"
    for _ in range(50):
        try:
            requests.get(url + "/api/status", timeout=TIMEOUT)
            break
        except requests.ConnectionError:
            time.sleep(0.1)
    else:
        prozess.kill()
        pytest.exit("Kassen-Simulator startet nicht (kasse_sim.dll gebaut?)")
    yield url
    prozess.terminate()
    prozess.wait(timeout=5)


class Kasse:
    """Kleine Hilfsklasse, damit die Tests lesbar bleiben."""

    def __init__(self, url):
        self.url = url

    def get(self, pfad, **kwargs):
        return requests.get(self.url + pfad, timeout=TIMEOUT, **kwargs)

    def post(self, pfad, json=None, **kwargs):
        return requests.post(self.url + pfad, json=json, timeout=TIMEOUT, **kwargs)

    def bezahlt(self, kennzeichen):
        return self.get("/api/bezahlt", params={"kennzeichen": kennzeichen})

    def einfahrt(self, kennzeichen):
        return self.post("/api/einfahrt", {"kennzeichen": kennzeichen})

    def zahlung(self, kennzeichen, erfolgreich=None):
        body = {"kennzeichen": kennzeichen}
        if erfolgreich is not None:
            body["erfolgreich"] = erfolgreich
        return self.post("/api/zahlung", body)

    def ausfahrt(self, kennzeichen):
        return self.post("/api/ausfahrt", {"kennzeichen": kennzeichen})

    def warte(self, sekunden):
        """Zeit im Simulator vorspulen (nur Testbetrieb)."""
        antwort = self.post("/api/test/zeit", {"sekunden": sekunden})
        if antwort.status_code == 404:
            pytest.skip("Test-Endpunkte nicht verfuegbar (echter Pico)")


@pytest.fixture
def kasse(basis_url):
    """Vor jedem Test: Kasse in bekannten Zustand bringen (leer, Zeit 0)."""
    k = Kasse(basis_url)
    if k.post("/api/test/reset").status_code == 404:
        pytest.skip("Test-Endpunkte nicht verfuegbar (echter Pico): Reset durch Neustart")
    return k
