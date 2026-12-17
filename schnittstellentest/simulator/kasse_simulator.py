"""Kassen-Simulator: HTTP-Server auf dem Notebook, der sich wie Pico 1 verhaelt.

Jede HTTP-Anfrage wird unveraendert an die echte C++-KassenApi (kasse_sim.dll)
weitergegeben. Der Server ist wie der WebServer auf dem Pico einfaedig:
Anfragen werden nacheinander bearbeitet.

Start:   python kasse_simulator.py --port 8080 [--ausgabe]
Danach:  curl http://localhost:8080/api/status
"""
import argparse
import ctypes
import os
import sys
import urllib.parse
from http.server import BaseHTTPRequestHandler, HTTPServer

HIER = os.path.dirname(os.path.abspath(__file__))
DLL_NAME = "kasse_sim.dll" if os.name == "nt" else "kasse_sim.so"
MAX_ANTWORT = 16384


def lade_kasse():
    pfad = os.path.join(HIER, DLL_NAME)
    if not os.path.exists(pfad):
        sys.exit(f"{DLL_NAME} fehlt. Zuerst bauen: build.ps1 (Windows) oder build.sh")
    if os.name == "nt":
        # MinGW-Laufzeit (falls nicht statisch gelinkt) im PATH suchen
        for ordner in os.environ.get("PATH", "").split(os.pathsep):
            if os.path.isdir(ordner) and os.path.exists(os.path.join(ordner, "g++.exe")):
                os.add_dll_directory(ordner)
    kasse = ctypes.CDLL(pfad)
    kasse.kasse_anfrage.restype = ctypes.c_int
    kasse.kasse_anfrage.argtypes = [ctypes.c_char_p] * 5 + [ctypes.c_int, ctypes.c_char_p, ctypes.c_int,
                                                             ctypes.c_char_p, ctypes.c_int]
    return kasse


KASSE = lade_kasse()


class KassenHandler(BaseHTTPRequestHandler):
    # Wie der WebServer auf dem Pico: Verbindung nach jeder Antwort schliessen.
    # (Mit Keep-Alive wuerde eine offene Verbindung den einfaedigen Server blockieren.)
    protocol_version = "HTTP/1.0"
    server_version = "Kassen-Simulator/1.3"
    ausgabe = False

    def _bearbeite(self):
        teile = urllib.parse.urlsplit(self.path)
        laenge = int(self.headers.get("Content-Length") or 0)
        body = self.rfile.read(laenge) if laenge > 0 else b""
        antwort = ctypes.create_string_buffer(MAX_ANTWORT)
        allow = ctypes.create_string_buffer(64)
        status = KASSE.kasse_anfrage(
            self.command.encode(), teile.path.encode("utf-8"), teile.query.encode("utf-8"),
            (self.headers.get("Content-Type") or "").encode("latin-1"), body, len(body),
            antwort, MAX_ANTWORT, allow, 64)
        daten = antwort.value
        self.send_response(status)
        self.send_header("Content-Type", "application/json; charset=utf-8")
        self.send_header("Content-Length", str(len(daten)))
        if allow.value:
            self.send_header("Allow", allow.value.decode())
        self.end_headers()
        if self.command != "HEAD":
            self.wfile.write(daten)

    do_GET = do_POST = do_PUT = do_DELETE = do_PATCH = do_HEAD = do_OPTIONS = _bearbeite

    def log_message(self, fmt, *args):
        if self.ausgabe:
            super().log_message(fmt, *args)


def main():
    parser = argparse.ArgumentParser(description="Kassen-Simulator (Pico 1) fuer Schnittstellentests")
    parser.add_argument("--port", type=int, default=8080)
    parser.add_argument("--ausgabe", action="store_true", help="Anfragen und Kassenmeldungen anzeigen")
    args = parser.parse_args()
    KassenHandler.ausgabe = args.ausgabe
    KASSE.kasse_ausgabe(1 if args.ausgabe else 0)
    server = HTTPServer(("127.0.0.1", args.port), KassenHandler)
    print(f"Kassen-Simulator bereit: http://127.0.0.1:{server.server_port}", flush=True)
    try:
        server.serve_forever()
    except KeyboardInterrupt:
        pass


if __name__ == "__main__":
    main()
