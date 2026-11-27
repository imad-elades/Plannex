"""Regression tests for Step G: deterministic --max-iter, seed/params in exports, CORS & parameter bounds, 70+ exam dates solve."""
from __future__ import annotations

import datetime as dt_mod
import json
import re
import subprocess
import sys
import tempfile
import time
import zlib
from pathlib import Path
from fastapi.testclient import TestClient

ROOT = Path(__file__).resolve().parent.parent.parent
sys.path.insert(0, str(ROOT / "backend"))
import main as app_main  # noqa: E402
from engine_client import find_planc_binary  # noqa: E402

client = TestClient(app_main.app, raise_server_exceptions=False)


def _extract_pdf_text(pdf_bytes: bytes) -> str:
    import base64
    chunks = []
    for m in re.finditer(rb"stream[\r\n]+(.*?)[\r\n]*endstream", pdf_bytes, re.S):
        raw = m.group(1).strip()
        dec = None
        for fn in (
            lambda b: zlib.decompress(base64.a85decode(b.removesuffix(b"~>").removeprefix(b"<~"), adobe=False)),
            lambda b: zlib.decompress(b),
        ):
            try:
                dec = fn(raw).decode("latin-1", errors="ignore")
                break
            except Exception:
                pass
        chunks.append(dec if dec is not None else raw.decode("latin-1", errors="ignore"))
    return "\n".join(chunks)


def test_cli_max_iter_deterministic_and_reported():
    planc = find_planc_binary()
    inst = {
        "schema_version": "1.0", "problem": "timetable",
        "constraints": [{"id": "H-01", "mode": "hard"}, {"id": "H-04", "mode": "hard"}],
        "time": {"tick_minutes": 15, "days": ["MON", "TUE"], "grids": [{"id": "G1", "slots": [["08:30", "10:15"], ["10:30", "12:15"]]}]},
        "buildings": [{"id": "A"}],
        "rooms": [{"id": "R1", "building": "A", "capacity": 40, "types": ["lecture"], "active": True}],
        "classes": [{"j": "C1", "grid": "G1", "size": 20}],
        "teachers": [{"id": "T1", "name": "Prof", "availability": {"MON": "1111", "TUE": "1111"}}],
        "subjects": [{"m": "M1", "name": "Math"}],
        "services": [{"id": "SV1", "m": "M1", "j": "C1", "k": "*", "type": "CM", "n": ["T1"], "H": 2, "duration_min": 105, "room_types": ["lecture"]}],
    }
    with tempfile.TemporaryDirectory() as td:
        in_p = Path(td) / "inst.json"
        out1 = Path(td) / "s1.json"
        out2 = Path(td) / "s2.json"
        in_p.write_text(json.dumps(inst), encoding="utf-8")
        p1 = subprocess.run([str(planc), "solve", "--in", str(in_p), "--out", str(out1), "--seed", "77", "--max-iter", "123", "--time", "30"], capture_output=True, text=True)
        p2 = subprocess.run([str(planc), "solve", "--in", str(in_p), "--out", str(out2), "--seed", "77", "--max-iter", "123", "--time", "30"], capture_output=True, text=True)
        assert p1.returncode == 0 and p2.returncode == 0, f"planc failed: {p1.stderr} / {p2.stderr}"
        s1 = json.loads(out1.read_text(encoding="utf-8"))
        s2 = json.loads(out2.read_text(encoding="utf-8"))
        assert s1["engine"].get("max_iterations") == 123, s1["engine"]
        assert s1["engine"].get("iterations") == 123, s1["engine"]
        assert s1["status"].get("stop_reason") == "max_iterations", s1["status"]
        assert s1["score"]["soft"] == s2["score"]["soft"] and s1["x"] == s2["x"]


def test_cors_restricted_and_solve_bounds_validated():
    # CORS must NOT return wildcard '*' for untrusted external origin
    r_cors = client.options("/api/projects", headers={
        "Origin": "https://evil.example",
        "Access-Control-Request-Method": "GET",
    })
    acao = r_cors.headers.get("access-control-allow-origin", "")
    assert acao == "" and "*" not in acao, f"Insecure CORS header for external origin: {acao!r}"

    # time_limit_s out of bounds -> 400
    for bad_tl in [0, -5, 99999, "bad"]:
        r_bad = client.post("/api/projects/demo_polytech_atlas/solve", json={"problem": "timetable", "time_limit_s": bad_tl})
        assert r_bad.status_code in (400, 422), f"Expected 400/422 for time_limit_s={bad_tl}, got {r_bad.status_code}"

    # max_iterations negative -> 400
    r_mi = client.post("/api/projects/demo_polytech_atlas/solve", json={"problem": "timetable", "time_limit_s": 1.0, "max_iterations": -10})
    assert r_mi.status_code in (400, 422), f"Expected 400/422 for negative max_iterations, got {r_mi.status_code}"


def test_seed_and_params_displayed_in_pdf_and_70_exam_dates():
    # Build project with 70 distinct exam dates & solve with seed=91, max_iterations=50
    periods = []
    d0 = dt_mod.date(2027, 1, 4)
    for k in range(70):
        dt = (d0 + dt_mod.timedelta(days=k)).isoformat()
        periods.append({"id": f"P_{k:02d}", "date": dt, "start": "08:30", "end": "10:30"})
    data = {
        "meta": {"institution": "Test G Univ", "year": "2026-2027", "period": "S1"},
        "time": {"tick_minutes": 15, "days": ["MON", "TUE", "WED", "THU", "FRI", "SAT"], "grids": [{"id": "G1", "slots": [["08:30", "10:30"]]}]},
        "buildings": [{"id": "A", "name": "Bloc A"}],
        "rooms": [{"id": "R1", "name": "R1", "building": "A", "capacity": 40, "exam_capacity": 20, "types": ["exam", "lecture"], "pmr": True, "active": True}],
        "teachers": [
            {"id": "T1", "name": "P1", "can_invigilate": True, "availability": {d: "1111" for d in ["MON", "TUE", "WED", "THU", "FRI", "SAT"]}},
            {"id": "T2", "name": "P2", "can_invigilate": True, "availability": {d: "1111" for d in ["MON", "TUE", "WED", "THU", "FRI", "SAT"]}},
        ],
        "classes": [{"j": "C1", "grid": "G1", "size": 10}],
        "subjects": [{"m": "M1", "name": "Math"}],
        "services": [],
        "students": [{"id": "S1", "class_id": "C1"}],
        "exam_sessions": [{"id": "S70", "name": "Session 70 jours", "periods": periods}],
        "exams": [{"id": "EX1", "m": "M1", "name": "Analyse", "j": "C1", "duration_min": 90, "room_types": ["exam"]}],
        "enrollments": [{"student": "S1", "exam": "EX1", "item": "EX1", "sits_exam": True}],
    }
    rp = client.post("/api/projects", json={"name": "Step G 70 dates"}).json()
    pid, sc_id = rp["id"], rp["scenario_id"]
    try:
        assert client.put(f"/api/projects/{pid}/data", json={"data": data}).status_code == 200
        rs = client.post(f"/api/projects/{pid}/solve", json={
            "scenario_id": sc_id, "problem": "exams", "time_limit_s": 1.0, "seed": 91, "max_iterations": 50,
        })
        assert rs.status_code == 200, rs.text
        job_id = rs.json()["job_id"]
        deadline = time.time() + 15.0
        sol_id = None
        while time.time() < deadline:
            job = app_main.ACTIVE_JOBS.get(job_id, {})
            if job.get("done") and job.get("result"):
                sol_id = job["result"].get("solution_id")
                assert job["result"]["solution"]["engine"]["seed"] == 91
                break
            time.sleep(0.05)
        assert sol_id, "70-date exam solve failed!"
        pdf_r = client.get(f"/api/solutions/{sol_id}/export/pdf?doc_type=calendar")
        assert pdf_r.status_code == 200
        txt = _extract_pdf_text(pdf_r.content)
        assert "91" in txt and "seed" in txt.lower(), "Seed/params metadata not shown in exported PDF!"
    finally:
        client.delete(f"/api/projects/{pid}")


if __name__ == "__main__":
    test_cli_max_iter_deterministic_and_reported()
    test_cors_restricted_and_solve_bounds_validated()
    test_seed_and_params_displayed_in_pdf_and_70_exam_dates()
    print("[PASS] Step G deterministic max_iterations, seed metadata, CORS/bounds security & 70+ exam dates")
