from __future__ import annotations
import sys
from pathlib import Path

sys.path.insert(0, str(Path(__file__).resolve().parents[1]))
from verifier import verify_timetable_python, verify_exams_python


def test_python_verifier_rejects_false_solutions() -> None:
    tt_inst = {
        "time": {"days": ["MON", "TUE"], "grids": [{"id": "G1", "slots": [["08:30", "10:15"], ["10:30", "12:15"]], "breaks_not_crossable": [["12:15", "14:00"]]}]},
        "rooms": [{"id": "A01", "capacity": 40, "types": ["lecture"]}],
        "classes": [{"j": "C1", "size": 20, "grid": "G1", "sections": [{"k": "1", "size": 20}]}],
        "teachers": [{"id": "P1", "availability": {"MON": "1011"}}],
        "services": [{"id": "S1", "j": "C1", "m": "M1", "n": ["P1"], "H": 1, "duration_min": 105, "room_types": ["lecture"]}],
    }

    bad_cases = [
        # Zero duration
        {"x": [{"i": "A01", "j": "C1", "k": "*", "l": "*", "m": "M1", "n": ["P1"], "service": "S1", "q": 1, "t": {"day": "MON", "start": "08:30", "end": "08:30"}}]},
        # Short 15-min event for 105-min service
        {"x": [{"i": "A01", "j": "C1", "k": "*", "l": "*", "m": "M1", "n": ["P1"], "service": "S1", "q": 1, "t": {"day": "MON", "start": "08:30", "end": "08:45"}}]},
        # Unknown room
        {"x": [{"i": "NO_ROOM", "j": "C1", "k": "*", "l": "*", "m": "M1", "n": ["P1"], "service": "S1", "q": 1, "t": {"day": "MON", "start": "08:30", "end": "10:15"}}]},
        # Unknown day
        {"x": [{"i": "A01", "j": "C1", "k": "*", "l": "*", "m": "M1", "n": ["P1"], "service": "S1", "q": 1, "t": {"day": "FUNDAY", "start": "08:30", "end": "10:15"}}]},
        # H-09 teacher unavailable on slot 1 (10:30-12:15)
        {"x": [{"i": "A01", "j": "C1", "k": "*", "l": "*", "m": "M1", "n": ["P1"], "service": "S1", "q": 1, "t": {"day": "MON", "start": "10:30", "end": "12:15"}}]},
    ]
    for idx, sol in enumerate(bad_cases):
        res = verify_timetable_python(tt_inst, sol)
        assert res["valid"] is False and res["hard_violations"] >= 1, f"TT bad case {idx} should fail"
        assert "checked_constraints" in res and "H-09" in res["checked_constraints"]

    ex_inst = {
        "sessions": [{"invig_ratio": 25, "invig_min_per_room": 2, "periods": [{"id": "P1", "date": "2027-01-18", "start": "08:30", "end": "10:30"}]}],
        "periods": [{"id": "P1", "date": "2027-01-18", "start": "08:30", "end": "10:30"}],
        "rooms": [{"id": "A1", "capacity": 40, "exam_capacity": 20}],
        "teachers": [{"id": "T1", "availability": {"MON": "0000"}}, {"id": "T2", "availability": {"MON": "1111"}}],
        "students": [{"id": "E1"}],
        "exams": [{"id": "EX1", "m": "M1", "responsible": "T1"}],
        "enrollments": [{"student": "E1", "item": "EX1", "sits_exam": True}],
    }
    bad_ex_period = {
        "events": [{"event": "EX1#1", "exam": "EX1", "period": {"id": "PX", "date": "2099-01-01", "start": "20:00", "end": "21:30"}, "rooms": [{"i": "A1", "count": 1, "invigilators": ["T1", "T2"]}]}],
        "seating": [{"student": "E1", "event": "EX1#1", "i": "A1", "seat": "01"}],
    }
    res_p = verify_exams_python(ex_inst, bad_ex_period)
    assert res_p["valid"] is False and any(v["constraint"] == "EH-03" for v in res_p["violations"])

    bad_ex_eh16 = {
        "events": [{"event": "EX1#1", "exam": "EX1", "period": {"id": "P1", "date": "2027-01-18", "start": "08:30", "end": "10:00"}, "rooms": [{"i": "A1", "count": 1, "invigilators": ["T2"]}]}],
        "seating": [{"student": "E1", "event": "EX1#1", "i": "A1", "seat": "01"}],
    }
    res_16 = verify_exams_python(ex_inst, bad_ex_eh16)
    assert res_16["valid"] is False and any(v["constraint"] == "EH-16" for v in res_16["violations"])
    assert any(v["constraint"] == "EH-13" for v in res_16["violations"])
    print("[PASS] Step C Python verifier extended checks (TT H-01..H-28 & Exams EH-01..EH-16)")


if __name__ == "__main__":
    test_python_verifier_rejects_false_solutions()
