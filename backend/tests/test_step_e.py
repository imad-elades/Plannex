"""Regression tests for Step E: Excel merge preservation, sample row markers, zero vs empty, day mapping, row numbers, and /import-plan validation."""
from __future__ import annotations

import copy
import io
import sys
from pathlib import Path
import openpyxl
from fastapi.testclient import TestClient

ROOT = Path(__file__).resolve().parent.parent.parent
sys.path.insert(0, str(ROOT / "backend"))
import main as app_main  # noqa: E402
from excel_io import generate_import_template_bytes, import_excel_bytes  # noqa: E402

client = TestClient(app_main.app, raise_server_exceptions=False)


def _xlsx_bytes(sheets: dict[str, list[list[object]]]) -> bytes:
    wb = openpyxl.Workbook()
    first = True
    for name, rows in sheets.items():
        ws = wb.active if first else wb.create_sheet(name)
        ws.title = name
        first = False
        for r in rows:
            ws.append(r)
    buf = io.BytesIO()
    wb.save(buf)
    return buf.getvalue()


def test_excel_merge_preserves_existing_fields():
    proj_data = {
        "rooms": [
            {
                "id": "A14", "name": "Salle A14", "building": "A", "types": ["lecture", "exam"],
                "capacity": 64, "exam_capacity": 32, "equipment": {"PROJ": 1}, "reserved_for": "TDI_S5",
                "accessible_pmr": True, "active": True, "cost": 15,
            }
        ],
        "buildings": [{"id": "A", "name": "Bloc A"}],
        "teachers": [
            {
                "id": "T1", "name": "Pr. Test", "status": "permanent",
                "max_day_min": 360, "max_week_min": 1080, "max_consecutive": 4, "max_days": 5,
                "can_invigilate": True, "invig_quota_session": 6, "invig_quota_day": 1,
                "preferred_modules": ["M1"],
                "availability": {"MON": "1100", "TUE": "1111", "WED": "1111", "THU": "1111", "FRI": "1111", "SAT": "0000"},
                "wishes": {"MON": "0022"},
            }
        ],
        "classes": [], "subjects": [], "services": [], "students": [], "exams": [], "enrollments": [],
    }
    raw = _xlsx_bytes({
        "Salles": [
            ["id*", "name", "building*", "types*", "capacity*", "exam_capacity", "accessible_pmr"],
            ["A14", "Salle A14", "A", "lecture,exam", 70, 35, "oui"],
        ],
        "Enseignants": [
            ["id*", "name*", "status", "max_day_min", "max_week_min", "max_days", "can_invigilate"],
            ["T1", "Pr. Test", "permanent", 240, 900, 4, "oui"],
        ],
    })
    updated, _ = import_excel_bytes(raw, copy.deepcopy(proj_data), replace=False)
    rm = updated["rooms"][0]
    assert rm["capacity"] == 70
    assert rm.get("equipment") == {"PROJ": 1}, f"Lost equipment on merge: {rm}"
    assert rm.get("reserved_for") == "TDI_S5", f"Lost reserved_for on merge: {rm}"
    assert rm.get("cost") == 15, f"Lost cost on merge: {rm}"

    tc = updated["teachers"][0]
    assert tc["max_day_min"] == 240
    assert tc["max_consecutive"] == 4, f"Lost max_consecutive=4 on merge: {tc}"
    assert tc["invig_quota_session"] == 6, f"Lost invig_quota_session=6 on merge: {tc}"
    assert tc["invig_quota_day"] == 1, f"Lost invig_quota_day=1 on merge: {tc}"
    assert tc.get("preferred_modules") == ["M1"], f"Lost preferred_modules on merge: {tc}"


def test_excel_zero_not_silently_replaced_by_default():
    raw = _xlsx_bytes({
        "Enseignants": [
            ["id*", "name*", "status", "max_day_min", "max_week_min", "max_days", "can_invigilate"],
            ["T0", "Vacataire Sans Dispo", "vacataire", 0, 0, 0, "non"],
        ],
        "Modules": [
            ["m*", "name*", "classes*", "coef"],
            ["M0", "Stage", "C1", 0],
        ],
    })
    updated, rep = import_excel_bytes(raw, {}, replace=False)
    assert not [m for m in rep if m["level"] == "error"], rep
    tc = updated["teachers"][0]
    assert tc["max_day_min"] == 0, f"0 silently turned into {tc['max_day_min']}"
    assert tc["max_week_min"] == 0, f"0 silently turned into {tc['max_week_min']}"
    assert tc["max_days"] == 0, f"0 silently turned into {tc['max_days']}"
    mod = updated["subjects"][0]
    assert mod["coef"] == 0.0, f"coef=0 silently turned into {mod['coef']}"


def test_excel_template_sample_rows_ignored_on_existing_project():
    client.post("/api/projects/demo/reset?kind=full")
    proj_before = client.get("/api/projects/demo_polytech_atlas").json()
    n_teach_before = len(proj_before["data"]["teachers"])
    assert n_teach_before == 48

    tpl = generate_import_template_bytes()
    r = client.post(
        "/api/projects/demo_polytech_atlas/import-excel?replace=false",
        files={"file": ("modele_import.xlsx", tpl, "application/vnd.openxmlformats-officedocument.spreadsheetml.sheet")},
    )
    assert r.status_code == 200, r.text
    proj_after = client.get("/api/projects/demo_polytech_atlas").json()
    n_teach_after = len(proj_after["data"]["teachers"])
    assert n_teach_after == 48, f"Template sample row polluted demo teachers: {n_teach_before} -> {n_teach_after}"


def test_excel_day_names_and_exact_row_number():
    raw = _xlsx_bytes({
        "Enseignants": [
            ["id*", "name*"],
            ["T1", "Prof 1"],
        ],
        "Disponibilités": [
            ["teacher_id*", "day*", "availability*", "wishes"],
            ["T1", "Lundi", "1100", "0022"],
            [None, None, None, None],  # Blank row 3!
            ["T1", "BLAH", "1111", ""],  # Invalid day on real Excel row 4!
        ],
    })
    updated, rep = import_excel_bytes(raw, {}, replace=False)
    assert updated["teachers"][0]["availability"].get("MON") == "1100", updated["teachers"][0]["availability"]
    errs = [m for m in rep if m["level"] == "error"]
    assert errs, f"Expected error for unknown day BLAH, got {rep}"
    assert "Disponibilités" in errs[0]["message"] and "ligne 4" in errs[0]["message"], errs


def test_import_plan_invalid_payload_no_500():
    for bad in [{}, {"bad": 1}, {"name": "Bad", "data": "not-a-dict"}, {"data": {"meta": "bad"}}]:
        r = client.post("/api/projects/import-plan", json=bad)
        assert r.status_code in (400, 422), f"Expected 400/422 for {bad}, got {r.status_code}: {r.text}"


if __name__ == "__main__":
    test_excel_merge_preserves_existing_fields()
    test_excel_zero_not_silently_replaced_by_default()
    test_excel_template_sample_rows_ignored_on_existing_project()
    test_excel_day_names_and_exact_row_number()
    test_import_plan_invalid_payload_no_500()
    print("[PASS] Step E Excel merge preservation, zeros, sample rows, day names & /import-plan validation")
