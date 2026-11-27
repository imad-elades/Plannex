"""Regression tests for Step D: exam & TT move-options / apply-move coherence, linked adjustment events, and dynamic exam period columns."""
from __future__ import annotations

import json
import sys
import time
from pathlib import Path
from fastapi.testclient import TestClient

ROOT = Path(__file__).resolve().parent.parent.parent
sys.path.insert(0, str(ROOT / "backend"))
import main as app_main  # noqa: E402

client = TestClient(app_main.app)


def _solve_project(pid: str, sc_id: str, problem: str, seed: int) -> dict:
    r = client.post(f"/api/projects/{pid}/solve", json={
        "scenario_id": sc_id,
        "problem": problem,
        "time_limit_s": 1.0,
        "seed": seed,
    })
    assert r.status_code == 200, r.text
    job_id = r.json()["job_id"]
    deadline = time.time() + 15.0
    while time.time() < deadline:
        job = app_main.ACTIVE_JOBS.get(job_id, {})
        if job.get("done") and job.get("result") is not None:
            res = job["result"]
            assert res.get("solution_id"), f"No solution generated: {res}"
            proj = client.get(f"/api/projects/{pid}").json()
            sols = proj["scenarios"][0]["solutions"]
            return next(s for s in sols if s["id"] == res["solution_id"])
        time.sleep(0.05)
    raise AssertionError("Solve job timed out")


def test_step_d_exam_linked_adjustment_and_eh16_move():
    data = {
        "meta": {"institution": "Test D", "year": "2026-2027", "period": "S1"},
        "time": {
            "tick_minutes": 15,
            "days": ["MON", "TUE", "WED"],
            "grids": [{"id": "G_EX", "slots": [["08:30", "10:30"], ["11:00", "13:00"]]}],
        },
        "buildings": [{"id": "B1", "name": "B1"}],
        "rooms": [
            {"id": "R1", "name": "R1", "building": "B1", "capacity": 40, "exam_capacity": 20, "types": ["exam", "lecture"], "pmr": True, "active": True},
        ],
        "teachers": [
            {"id": "T1", "name": "Resp", "can_invigilate": True, "availability": {"MON": "0000", "TUE": "1111", "WED": "1111"}},
            {"id": "T2", "name": "Surv", "can_invigilate": True, "availability": {"MON": "1111", "TUE": "1111", "WED": "1111"}},
        ],
        "classes": [{"j": "C1", "grid": "G_EX", "size": 10}],
        "subjects": [{"m": "M1", "name": "Maths"}],
        "services": [],
        "students": [
            {"id": "STU1", "class": "C1", "tiers_temps": False, "adjustment_factor": 1.0},
            {"id": "STU2", "class": "C1", "tiers_temps": True, "adjustment_factor": 1.333333},
        ],
        "exam_sessions": [{
            "id": "S_D",
            "periods": [
                {"id": "P_TUE", "date": "2026-06-09", "start": "08:30", "end": "10:30"},
                {"id": "P_WED", "date": "2026-06-10", "start": "08:30", "end": "10:30"},
                {"id": "P_MON", "date": "2026-06-08", "start": "08:30", "end": "10:30"},
            ],
        }],
        "exams": [{"id": "EX1", "m": "M1", "name": "Maths Exam", "j": "C1", "duration_min": 90, "room_types": ["exam"], "responsible_teacher": "T1"}],
        "enrollments": [
            {"student": "STU1", "exam": "EX1", "item": "EX1", "sits_exam": True},
            {"student": "STU2", "exam": "EX1", "item": "EX1", "sits_exam": True},
        ],
    }
    r_p = client.post("/api/projects", json={"name": "Step D Exam Move"})
    assert r_p.status_code == 200, r_p.text
    pid, sc_id = r_p.json()["id"], r_p.json()["scenario_id"]
    try:
        r_u = client.put(f"/api/projects/{pid}/data", json={"data": data})
        assert r_u.status_code == 200, r_u.text

        sol = _solve_project(pid, sc_id, "exams", seed=11)
        assert sol["valid"] is True and sol["verified_ok"] is True, sol
        events = sol["solution"]["events"]
        assert len(events) == 2, f"Expected 2 linked exam events, got {len(events)}"
        cur_pid = events[0]["period"]["id"]

        r_m = client.post(f"/api/solutions/{sol['id']}/move-options", json={"item_index": 0})
        assert r_m.status_code == 200, r_m.text
        opts = {o["period"]: o for o in r_m.json()["options"]}
        # EH-16: Monday must be marked red because responsible teacher T1 has MON="0000"
        assert opts["P_MON"]["status"] == "red", f"Expected P_MON red (EH-16), got {opts['P_MON']}"
        # Alternative valid period (the other of P_TUE / P_WED) must be green or orange (NOT red!)
        alt_pid = "P_WED" if cur_pid == "P_TUE" else "P_TUE"
        assert opts[alt_pid]["status"] in ("green", "orange"), f"Expected {alt_pid} valid for linked move, got {opts[alt_pid]}"

        # Applying the valid option MUST succeed and move both main & linked adjustment event together
        r_a = client.post(f"/api/solutions/{sol['id']}/apply-move", json={"item_index": 0, "period": alt_pid})
        assert r_a.status_code == 200, f"Valid green move-option rejected by apply-move: {r_a.text}"
        moved_events = r_a.json()["solution"]["events"]
        assert moved_events[0]["period"]["id"] == alt_pid
        assert moved_events[1]["period"]["id"] == alt_pid, "Linked adjustment event was left behind!"
    finally:
        client.delete(f"/api/projects/{pid}")


def test_step_d_tt_h28_move_coherence():
    data = {
        "meta": {"institution": "Test D TT", "year": "2026-2027", "period": "S1"},
        "time": {
            "tick_minutes": 15,
            "days": ["MON"],
            "grids": [{"id": "G_CI", "slots": [["08:30", "12:15"]]}],
        },
        "buildings": [{"id": "A", "name": "A"}],
        "rooms": [
            {"id": "A01", "name": "A01", "building": "A", "capacity": 40, "types": ["lecture"], "active": True},
            {"id": "A02", "name": "A02", "building": "A", "capacity": 40, "types": ["lecture"], "active": True},
        ],
        "teachers": [{"id": "T1", "name": "Prof", "availability": {"MON": "1111"}}],
        "classes": [{"j": "CI1", "grid": "G_CI", "size": 20, "dedicated_room": "A01", "dedicated_room_mode": "hard"}],
        "subjects": [{"m": "S1", "name": "Algo"}],
        "services": [{"id": "SV1", "m": "S1", "j": "CI1", "k": "*", "type": "COURS", "n": ["T1"], "H": 1, "duration_min": 225, "room_types": ["lecture"]}],
        "students": [],
        "exams": [],
        "enrollments": [],
    }
    r_p = client.post("/api/projects", json={"name": "Step D TT H-28"})
    assert r_p.status_code == 200, r_p.text
    pid, sc_id = r_p.json()["id"], r_p.json()["scenario_id"]
    try:
        r_u = client.put(f"/api/projects/{pid}/data", json={"data": data})
        assert r_u.status_code == 200, r_u.text

        sol = _solve_project(pid, sc_id, "timetable", seed=7)
        assert sol["valid"] is True

        r_m = client.post(f"/api/solutions/{sol['id']}/move-options", json={"item_index": 0})
        assert r_m.status_code == 200, r_m.text
        opts = {(o["day"], o["start"], o["room"]): o for o in r_m.json()["options"]}
        # H-28: A02 is NOT the dedicated room for CI1 -> must be marked red (cannot pretend green!)
        assert opts[("MON", "08:30", "A02")]["status"] == "red", f"Expected A02 red due to H-28, got {opts[('MON', '08:30', 'A02')]}"
        assert opts[("MON", "08:30", "A01")]["status"] in ("green", "orange")
    finally:
        client.delete(f"/api/projects/{pid}")


def test_step_d_exam_calendar_columns_not_hardcoded():
    tsx = (ROOT / "frontend" / "src" / "components" / "ExamsResultsView.tsx").read_text(encoding="utf-8")
    # Must NOT have hardcoded fixed 3-column list hiding 17:00 or custom periods
    assert '["08:30", "11:00", "14:30"]' not in tsx, "ExamsResultsView still hardcodes 3 fixed time columns!"


if __name__ == "__main__":
    test_step_d_exam_linked_adjustment_and_eh16_move()
    test_step_d_tt_h28_move_coherence()
    test_step_d_exam_calendar_columns_not_hardcoded()
    print("[PASS] Step D exam linked moves, TT H-28 move coherence & dynamic calendar columns")
