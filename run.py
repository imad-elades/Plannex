from __future__ import annotations
import socket
import sys
import threading
import time
import urllib.request
import webbrowser
from pathlib import Path

ROOT = Path(__file__).resolve().parent
BACKEND = ROOT / "backend"


def _is_planc_alive(port: int) -> bool:
    try:
        with urllib.request.urlopen(f"http://127.0.0.1:{port}/api/projects", timeout=1.0) as resp:
            return resp.status == 200
    except Exception:
        return False


def _port_in_use(port: int) -> bool:
    with socket.socket(socket.AF_INET, socket.SOCK_STREAM) as s:
        s.settimeout(0.4)
        return s.connect_ex(("127.0.0.1", port)) == 0


def _pick_port(preferred: int = 8765) -> int:
    for p in range(preferred, preferred + 20):
        if not _port_in_use(p):
            return p
    return preferred


def _open_when_ready(url: str, port: int) -> None:
    for _ in range(40):
        if _port_in_use(port):
            webbrowser.open(url)
            return
        time.sleep(0.25)
    webbrowser.open(url)


def main() -> None:
    sys.path.insert(0, str(BACKEND))
    import uvicorn

    preferred_port = 8765
    if _port_in_use(preferred_port) and _is_planc_alive(preferred_port):
        url = f"http://127.0.0.1:{preferred_port}"
        print(f"Plannex est déjà démarré sur {url} — ouverture du navigateur...")
        webbrowser.open(url)
        return

    port = _pick_port(preferred_port)
    url = f"http://127.0.0.1:{port}"
    print(f"Démarrage de Plannex (FastAPI + Moteur C11 + React UI) sur {url}")
    threading.Thread(target=_open_when_ready, args=(url, port), daemon=True).start()
    uvicorn.run("main:app", host="127.0.0.1", port=port, app_dir=str(BACKEND))


if __name__ == "__main__":
    main()
