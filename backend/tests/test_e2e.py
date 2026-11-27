from __future__ import annotations
import json
import sys
from pathlib import Path

sys.path.insert(0, str(Path(__file__).resolve().parent.parent))

from fastapi.testclient import TestClient
from main import app
from demo_projects import build_full_demo_project, build_empty_demo_project
from instance_builder import build_instance_json
from engine_client import run_solve, run_validate, run_evaluate
from verifier import verify_timetable_python, verify_exams_python
from excel_io import generate_import_template_bytes


def test_determinism_t09():
    demo = build_full_demo_project()
    inst = build_instance_json(demo, demo["default_constraints"], "timetable")
    _, sol1, _ = run_solve(inst, time_limit_s=0.0, seed=123)
    _, sol2, _ = run_solve(inst, time_limit_s=0.0, seed=123)
    assert sol1 and sol2
    assert sol1["score"] == sol2["score"], "T-09 Determinism failed on score"
    assert sol1["x"] == sol2["x"], "T-09 Determinism failed on assignments"
    print("[PASS] T-09 Deterministic seed reproducibility")


def test_synthetic_demo_acceptance_t12():
    demo = build_full_demo_project()
    inst_tt = build_instance_json(demo, demo["default_constraints"], "timetable")
    rc, sol_tt, _ = run_solve(inst_tt, time_limit_s=4.0, seed=42)
    assert rc == 0 and sol_tt and sol_tt["status"]["valid"] is True
    assert sol_tt["score"]["hard"] == 0
    assert sol_tt["status"]["verified"]["ok"] is True
    py_tt = verify_timetable_python(inst_tt, sol_tt)
    assert py_tt["valid"] is True and py_tt["hard_violations"] == 0

    _, off_rep = run_evaluate(inst_tt, demo["official_edt_reference"])
    assert sol_tt["score"]["soft"] < off_rep["soft_cost"], "OBJ-3: generated score must beat baseline reference EDT"
    print(f"[PASS] T-12 Synthetic Demo EDT Acceptance (0 hard, soft {sol_tt['score']['soft']:.1f} < baseline {off_rep['soft_cost']:.1f})")

    inst_ex = build_instance_json(demo, demo["default_constraints"], "exams")
    rc_x, sol_ex, _ = run_solve(inst_ex, time_limit_s=4.0, seed=42)
    assert rc_x == 0 and sol_ex and sol_ex["status"]["valid"] is True
    assert sol_ex["status"]["verified"]["locked_violations"] == 0
    py_ex = verify_exams_python(inst_ex, sol_ex)
    assert py_ex["valid"] is True and py_ex["locked_violations"] == 0
    print(f"[PASS] T-12 Synthetic Demo Exams Acceptance (0 hard, 0 EH-02, {len(sol_ex['seating'])} seating rows verified)")


def test_empty_demo_starter():
    emp = build_empty_demo_project()
    inst = build_instance_json(emp, emp["default_constraints"], "timetable")
    rc, rep = run_validate(inst)
    assert rc in (0, 1) and any(m.get("code") == "EMPTY_PROJECT" for m in rep.get("messages", [])), rep
    print("[PASS] Empty starter demo validates cleanly with EMPTY_PROJECT warning")


def test_fastapi_endpoints_and_eh02_lock_t10_t14():
    client = TestClient(app)
    r = client.get("/api/health")
    assert r.status_code == 200 and r.json()["ok"] is True

    r = client.post("/api/projects/demo/reset?kind=all")
    assert r.status_code == 200

    p_full = client.get("/api/projects/demo_polytech_atlas").json()
    p_empty = client.get("/api/projects/demo_empty_starter").json()
    assert p_full["is_demo"] is True and p_empty["is_demo"] is True
    assert len(p_empty["data"]["rooms"]) == 0 and len(p_full["data"]["teachers"]) == 48
    sc_id = p_full["scenarios"][0]["id"]

    bad_c = list(p_full["scenarios"][0]["constraints"])
    for c in bad_c:
        if c["type"] == "EH-02":
            c["mode"] = "soft"
    r_bad = client.put(f"/api/scenarios/{sc_id}/constraints", json={"constraints": bad_c})
    assert r_bad.status_code == 400
    assert "LOCKED_CONSTRAINT_MODIFIED" in r_bad.text
    print("[PASS] T-14(viii) FastAPI rejects modifying locked EH-02")

    r_off = client.post("/api/projects/demo_polytech_atlas/evaluate-official")
    assert r_off.status_code == 200
    assert r_off.json()["evaluate"]["hard_violations"] >= 0

    r_tpl = client.get("/api/excel/template")
    assert r_tpl.status_code == 200 and len(r_tpl.content) > 1000
    r_cg = client.get("/api/projects/demo_polytech_atlas/exam-conflicts")
    assert r_cg.status_code == 200 and len(r_cg.json()["nodes"]) == 94

    r_idx = client.get("/")
    assert r_idx.status_code == 200 and "Plannex" in r_idx.text
    print("[PASS] T-10 FastAPI CRUD, exports, conflict graph & Plannex SPA serving")


def test_generic_other_school_excel_import():
    client = TestClient(app)
    r_p = client.post("/api/projects", json={"name": "École Polytechnique Test", "institution": "Autre École", "year": "2026-2027"})
    assert r_p.status_code == 200
    pid = r_p.json()["id"]
    try:
        tpl = generate_import_template_bytes()
        r_imp = client.post(f"/api/projects/{pid}/import-excel?replace=true", files={"file": ("modele_import.xlsx", tpl, "application/vnd.openxmlformats-officedocument.spreadsheetml.sheet")})
        assert r_imp.status_code == 200
        rep = r_imp.json()["report"]
        assert len(rep) >= 10, f"Expected all sheets imported, got {rep}"

        proj = client.get(f"/api/projects/{pid}").json()
        inst_tt = build_instance_json(proj["data"], proj["scenarios"][0]["constraints"], "timetable")
        rc, sol_tt, _ = run_solve(inst_tt, time_limit_s=1.0, seed=42)
        assert rc == 0 and sol_tt and sol_tt["status"]["valid"] is True

        inst_ex = build_instance_json(proj["data"], proj["scenarios"][0]["constraints"], "exams")
        rcx, sol_ex, _ = run_solve(inst_ex, time_limit_s=1.0, seed=42)
        assert rcx == 0 and sol_ex and sol_ex["status"]["valid"] is True
        print("[PASS] Generic other-school 12-sheet Excel import + EDT & Exams solve verified")
    finally:
        client.delete(f"/api/projects/{pid}")


def test_semester_pair_s6_pfe_and_matrix_exports():
    client = TestClient(app)
    client.post("/api/projects/demo/reset?kind=full")

    r_sw = client.post("/api/projects/demo_polytech_atlas/switch-semester", json={"parity": "pair"})
    assert r_sw.status_code == 200
    s6_pfe = r_sw.json()["s6_pfe_classes"]
    assert set(s6_pfe) == {"ENER_S6", "AGRO_S6", "IACS_S6", "INFO_S6"}, f"Expected 4 S6 PFE classes, got {s6_pfe}"

    proj = client.get("/api/projects/demo_polytech_atlas").json()
    inst_tt = build_instance_json(proj["data"], proj["scenarios"][0]["constraints"], "timetable")
    assert all(not c["j"].endswith("_S6") or c["filiere"] == "PREP" for c in inst_tt["classes"])
    assert all(not s["j"].endswith("_S6") for s in inst_tt["services"])

    rc, sol_tt, _ = run_solve(inst_tt, time_limit_s=2.0, seed=42)
    assert rc == 0 and sol_tt and sol_tt["status"]["valid"] is True

    inst_ex = build_instance_json(proj["data"], proj["scenarios"][0]["constraints"], "exams")
    rcx, sol_ex, _ = run_solve(inst_ex, time_limit_s=2.0, seed=42)
    assert rcx == 0 and sol_ex and sol_ex["status"]["valid"] is True

    import base64
    from io import BytesIO
    from PIL import Image as PILImg, ImageDraw
    img = PILImg.new("RGBA", (120, 120), (255, 255, 255, 0))
    draw = ImageDraw.Draw(img)
    draw.ellipse([6, 6, 114, 114], fill=(59, 91, 219, 255), outline=(12, 166, 120, 255), width=6)
    draw.rectangle([38, 38, 82, 82], fill=(255, 255, 255, 255))
    buf = BytesIO()
    img.save(buf, format="PNG")
    logo_url = "data:image/png;base64," + base64.b64encode(buf.getvalue()).decode("ascii")

    proj_with_logo = dict(proj["data"])
    proj_with_logo["meta"] = {
        **proj["data"]["meta"],
        "sigle": "IPA-DEMO",
        "logo": logo_url,
        "footer_note": "Document officiel — Établissement synthétique Plannex",
    }
    r_upd = client.put("/api/projects/demo_polytech_atlas/data", json={"data": proj_with_logo})
    assert r_upd.status_code == 200

    sc_id = proj["scenarios"][0]["id"]
    def _solve_http(problem: str) -> str:
        r_sv = client.post("/api/projects/demo_polytech_atlas/solve", json={"scenario_id": sc_id, "problem": problem, "time_limit_s": 2.0, "seed": 42})
        assert r_sv.status_code == 200, r_sv.text
        job_id = r_sv.json()["job_id"]
        r_st = client.get(f"/api/solve/stream/{job_id}")
        assert r_st.status_code == 200
        for block in r_st.text.split("\n\n"):
            if "event: done" in block:
                for line in block.splitlines():
                    if line.startswith("data: "):
                        return json.loads(line[6:])["solution_id"]
        raise AssertionError(f"Solve SSE did not emit done: {r_st.text[:300]}")

    tt_sid = _solve_http("timetable")
    r_pdf_tt = client.get(f"/api/solutions/{tt_sid}/export/pdf")
    assert r_pdf_tt.status_code == 200 and r_pdf_tt.content.startswith(b"%PDF")

    ex_sid = _solve_http("exams")
    r_pdf_ex = client.get(f"/api/solutions/{ex_sid}/export/pdf")
    assert r_pdf_ex.status_code == 200 and r_pdf_ex.content.startswith(b"%PDF")

    from exports import export_timetable_pdf, export_timetable_xlsx, export_exams_pdf, export_exams_xlsx
    pdf_tt = export_timetable_pdf(proj_with_logo, sol_tt, filter_class="INFO_S4")
    xlsx_tt = export_timetable_xlsx(proj_with_logo, sol_tt)
    pdf_ex = export_exams_pdf(proj_with_logo, sol_ex, "calendar")
    xlsx_ex = export_exams_xlsx(proj_with_logo, sol_ex)
    assert pdf_tt.startswith(b"%PDF") and len(pdf_tt) > 1500
    assert len(xlsx_tt) > 4000
    assert pdf_ex.startswith(b"%PDF") and len(pdf_ex) > 1500
    assert len(xlsx_ex) > 4000

    r_bk = client.post("/api/projects/demo_polytech_atlas/switch-semester", json={"parity": "impair"})
    assert r_bk.status_code == 200 and r_bk.json()["s6_pfe_classes"] == []
    print("[PASS] Semestre Pair (S6 PFE rooms freed) + matrix PDF/Excel exports verified")


if __name__ == "__main__":
    test_determinism_t09()
    test_synthetic_demo_acceptance_t12()
    test_empty_demo_starter()
    test_fastapi_endpoints_and_eh02_lock_t10_t14()
    test_generic_other_school_excel_import()
    test_semester_pair_s6_pfe_and_matrix_exports()
    print("ALL BACKEND & E2E TESTS PASSED!")
