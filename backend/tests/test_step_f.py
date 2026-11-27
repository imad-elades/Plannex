"""Regression tests for Step F: full paginated seating PDF, ICS dates/TZID/DTSTAMP, XLSX 31-char sanitization, 5+ grid slots, no invented emails, and safe project deletion."""
from __future__ import annotations

import io
import re
import sys
import zlib
from pathlib import Path
import openpyxl

ROOT = Path(__file__).resolve().parent.parent.parent
sys.path.insert(0, str(ROOT / "backend"))
import exports  # noqa: E402
import demo_projects  # noqa: E402


def _extract_pdf_text_bytes(pdf_bytes: bytes) -> str:
    import base64
    chunks = []
    for m in re.finditer(rb"stream[\r\n]+(.*?)[\r\n]*endstream", pdf_bytes, re.S):
        raw = m.group(1).strip()
        decoded = None
        for fn in (
            lambda b: zlib.decompress(base64.a85decode(b.removesuffix(b"~>").removeprefix(b"<~"), adobe=False)),
            lambda b: zlib.decompress(b),
        ):
            try:
                decoded = fn(raw).decode("latin-1", errors="ignore")
                break
            except Exception:
                pass
        chunks.append(decoded if decoded is not None else raw.decode("latin-1", errors="ignore"))
    return "\n".join(chunks)


def test_exam_seating_pdf_not_truncated_at_400():
    students = [{"id": f"ETU_{i:04d}", "name": f"Nom {i:04d}"} for i in range(600)]
    seating = [{"event": "EV1", "i": "AMPHI1", "seat": i + 1, "student": f"ETU_{i:04d}"} for i in range(600)]
    pd = {
        "meta": {"institution": "Test Univ", "year": "2026-2027"},
        "teachers": [],
        "students": students,
        "exams": [{"id": "EX1", "m": "M1", "name": "Maths", "j": "C1"}],
        "classes": [{"j": "C1", "filiere": "INFO"}],
        "exam_sessions": [{"id": "S1", "name": "Session"}],
    }
    sol = {"events": [{"event": "EV1", "exam": "EX1", "period": {"date": "2027-01-18", "start": "08:30", "end": "10:30"}, "rooms": []}], "seating": seating}
    pdf_bytes = exports.export_exams_pdf(pd, sol, doc_type="seating")
    text = _extract_pdf_text_bytes(pdf_bytes)
    assert "ETU_0599" in text, "Seating PDF truncated rows beyond 400!"


def test_ics_uses_real_dates_dtstamp_tzid():
    pd = {
        "meta": {"institution": "Autre Ecole Poly", "year": "2027-2028", "timezone": "Africa/Casablanca"},
        "time": {"start_date": "2027-02-08", "days": ["MON", "TUE"], "grids": []},
        "teachers": [{"id": "T1", "name": "Prof A"}],
        "subjects": [{"m": "M1", "name": "Physique"}],
    }
    sol = {"x": [{"service": "SV1", "j": "C1", "k": "*", "l": "*", "m": "M1", "n": ["T1"], "kind": "CM", "i": "A01", "t": {"day": "MON", "start": "08:30", "end": "10:15"}}]}
    ics = exports.export_timetable_ics(pd, sol).decode("utf-8")
    assert "20261005" not in ics, f"Hardcoded 20261005 still in ICS: {ics}"
    assert "20270208T083000" in ics, f"Expected real date 20270208 in ICS: {ics}"
    assert "DTSTAMP:" in ics, "Missing DTSTAMP in ICS"
    assert "TZID=Africa/Casablanca" in ics, "Missing TZID in ICS"
    assert "@ensa-bm" not in ics, f"Hardcoded @ensa-bm UID domain leaked into generic school ICS: {ics}"


def test_xlsx_sheet_names_sanitized_and_five_slots():
    pd = {
        "meta": {"institution": "Polytech", "year": "2026-2027"},
        "time": {
            "days": ["MON", "TUE", "WED", "THU", "FRI", "SAT"],
            "grids": [{
                "id": "G5",
                "slots": [["08:00", "09:30"], ["09:45", "11:15"], ["11:30", "13:00"], ["14:00", "15:30"], ["17:00", "18:30"]],
            }],
        },
        "classes": [{"j": "C:S5/[A]?*", "filiere": "INFO", "semestre": "S5", "grid": "G5"}],
        "teachers": [{"id": "T1", "name": "Prof"}],
        "subjects": [{"m": "M1", "name": "IA Soir"}],
    }
    sol = {
        "x": [{"service": "S1", "j": "C:S5/[A]?*", "k": "*", "l": "*", "m": "M1", "n": ["T1"], "kind": "CM", "i": "R5", "t": {"day": "MON", "start": "17:00", "end": "18:30"}}]
    }
    raw = exports.export_timetable_xlsx(pd, sol)
    wb = openpyxl.load_workbook(io.BytesIO(raw))
    # Sheet names <= 31 and no forbidden chars
    for name in wb.sheetnames:
        assert len(name) <= 31 and not any(ch in name for ch in ":\\/?*[]"), f"Bad sheet name: {name}"
    assert len(wb.worksheets) >= 2
    ws = wb.worksheets[1]
    headers = [ws.cell(8, c).value for c in range(2, 7)]
    assert headers[4] == "17h00 ---> 18h30", f"5th slot missing/truncated! Headers: {headers}"
    assert "IA Soir" in (ws.cell(9, 6).value or ""), f"Course at 17:00 not in 5th slot column! Cell F9={ws.cell(9, 6).value}"


def test_no_invented_coordinators_or_usms_emails():
    pd = {
        "meta": {"institution": "Ecole Sans Coord", "year": "2026-2027"},
        "time": {"days": ["MON", "TUE", "WED", "THU", "FRI", "SAT"], "grids": [{"id": "G1", "slots": [["08:30", "10:15"]]}]},
        "classes": [{"j": "C1", "filiere": "F1", "semestre": "S1", "grid": "G1"}],
        "teachers": [{"id": "T1", "name": "Prof"}],
        "subjects": [{"m": "M1", "name": "Math"}],
    }
    sol = {"x": [{"service": "S1", "j": "C1", "k": "*", "l": "*", "m": "M1", "n": ["T1"], "kind": "CM", "i": "A1", "t": {"day": "MON", "start": "08:30", "end": "10:15"}}]}
    pdf_txt = _extract_pdf_text_bytes(exports.export_timetable_pdf(pd, sol))
    assert "scolarite@etablissement.ma" not in pdf_txt, "Invented fallback email leaked into PDF!"

    demo_str = repr(demo_projects.build_full_demo_project())
    assert "@usms.ma" not in demo_str, "Fabricated @usms.ma emails still present in demo_projects.py!"


def test_app_delete_handles_missing_active_id():
    app_tsx = (ROOT / "frontend" / "src" / "App.tsx").read_text(encoding="utf-8")
    assert '<DashboardView project={project} mode={mode} onNavigate={setTab} onRefresh={loadListAndProject}' in app_tsx
    assert 'list.some((p) => p.id === candidate)' in app_tsx


if __name__ == "__main__":
    test_exam_seating_pdf_not_truncated_at_400()
    test_ics_uses_real_dates_dtstamp_tzid()
    test_xlsx_sheet_names_sanitized_and_five_slots()
    test_no_invented_coordinators_or_usms_emails()
    test_app_delete_handles_missing_active_id()
    print("[PASS] Step F exports, ICS, 5 slots, no invented emails & safe delete state")
