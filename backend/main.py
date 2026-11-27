from __future__ import annotations
import asyncio
import copy
import json
import os
import queue
import threading
import uuid
from pathlib import Path
from typing import Any, Dict, List, Optional

from fastapi import Body, Depends, FastAPI, File, HTTPException, Query, UploadFile
from fastapi.middleware.cors import CORSMiddleware
from fastapi.responses import JSONResponse, Response, StreamingResponse
from fastapi.staticfiles import StaticFiles
from sqlalchemy.orm import Session

from constraints_catalog import ALL_CONSTRAINTS, PROFILES, default_constraint_instances, validate_constraint_update
from database import AuditLogRow, DB_MODE, IS_SERVERLESS, ProjectRow, ScenarioRow, SolutionRow, get_db, init_db
from demo_projects import build_empty_demo_project, build_full_demo_project, convert_semester_snapshot
from engine_client import engine_available, run_evaluate, run_solve, run_validate, run_verify
from excel_io import generate_import_template_bytes, import_excel_bytes
from exports import (
    export_batch_zip,
    export_exams_pdf,
    export_exams_xlsx,
    export_timetable_csv,
    export_timetable_ics,
    export_timetable_pdf,
    export_timetable_xlsx,
)
from instance_builder import build_instance_json
from verifier import verify_exams_python, verify_timetable_python

init_db()

_env_cors = [o.strip() for o in os.environ.get("PLANC_CORS_ORIGINS", "").split(",") if o.strip()]
_default_cors = ["http://127.0.0.1:8765", "http://localhost:8765", "http://127.0.0.1:5173", "http://localhost:5173"]
for _v_host in (os.environ.get("VERCEL_URL", "").strip(), os.environ.get("VERCEL_PROJECT_PRODUCTION_URL", "").strip()):
    if _v_host:
        _default_cors.append(_v_host if _v_host.startswith("http") else f"https://{_v_host}")
app = FastAPI(title="Plannex — Planification Académique", version="1.2.0")
app.add_middleware(
    CORSMiddleware,
    allow_origins=_env_cors if _env_cors else _default_cors,
    allow_origin_regex=None if _env_cors else r"^https?://(127\.0\.0\.1|localhost)(:\d+)?$|^https://[a-z0-9-]+\.vercel\.app$",
    allow_methods=["*"],
    allow_headers=["*"],
)

# Active solve jobs for SSE progress streaming
ACTIVE_JOBS: Dict[str, Dict[str, Any]] = {}


def _log_audit(db: Session, project_id: str, action: str, entity: str, details: str = "") -> None:
    db.add(AuditLogRow(project_id=project_id, action=action, entity=entity, details=details))


def _ensure_initial_demo(db: Session) -> None:
    if db.query(ProjectRow).count() == 0:
        _create_empty_demo(db)
        _create_full_demo(db)


def _create_empty_demo(db: Session) -> ProjectRow:
    existing = db.query(ProjectRow).filter(ProjectRow.id == "demo_empty_starter").first()
    if existing:
        db.delete(existing)
        db.commit()

    data = build_empty_demo_project()
    proj = ProjectRow(
        id="demo_empty_starter",
        name="Démo Vide — Gabarit Vierge",
        institution=data["meta"]["institution"],
        year=data["meta"]["year"],
        period_name=data["meta"]["period"],
        is_demo=True,
        data_json=json.dumps(data, ensure_ascii=False),
    )
    db.add(proj)
    sc = ScenarioRow(
        id="sc_empty_default",
        project_id="demo_empty_starter",
        name="Scénario Vierge",
        problem_mode="timetable",
        constraints_json=json.dumps(data["default_constraints"], ensure_ascii=False),
        params_json=json.dumps({"time_limit_s": 8, "seed": 42, "metaheuristic": "sa", "relaxed": False}),
    )
    db.add(sc)
    _log_audit(db, "demo_empty_starter", "load_demo", "project", "Démo vide chargée")
    db.commit()
    db.refresh(proj)
    return proj


def _create_full_demo(db: Session) -> ProjectRow:
    existing = db.query(ProjectRow).filter(ProjectRow.id == "demo_polytech_atlas").first()
    if existing:
        db.delete(existing)
        db.commit()

    data = build_full_demo_project()
    proj = ProjectRow(
        id="demo_polytech_atlas",
        name="Institut Polytechnique Atlas (Démo Complète) — 2026-2027",
        institution=data["meta"]["institution"],
        year=data["meta"]["year"],
        period_name=data["meta"]["period"],
        is_demo=True,
        data_json=json.dumps(data, ensure_ascii=False),
    )
    db.add(proj)
    sc = ScenarioRow(
        id="sc_atlas_default",
        project_id="demo_polytech_atlas",
        name="Scénario Principal (Équilibré)",
        problem_mode="timetable",
        constraints_json=json.dumps(data["default_constraints"], ensure_ascii=False),
        params_json=json.dumps({"time_limit_s": 8, "seed": 42, "metaheuristic": "sa", "relaxed": False}),
    )
    db.add(sc)
    _log_audit(db, "demo_polytech_atlas", "load_demo", "project", "Démo synthétique complète chargée")
    db.commit()
    db.refresh(proj)
    return proj


@app.get("/api/health")
def health() -> Dict[str, Any]:
    return {
        "ok": True,
        "engine": "plannex-c11",
        "version": "1.2.0",
        "serverless": IS_SERVERLESS,
        "engine_available": engine_available(),
        "db_mode": DB_MODE,
    }


@app.get("/api/constraints/catalog")
def get_constraints_catalog() -> Dict[str, Any]:
    return {"constraints": ALL_CONSTRAINTS, "profiles": PROFILES}


@app.get("/api/projects")
def list_projects(db: Session = Depends(get_db)) -> List[Dict[str, Any]]:
    _ensure_initial_demo(db)
    rows = db.query(ProjectRow).order_by(ProjectRow.updated_at.desc()).all()
    out = []
    for p in rows:
        data = json.loads(p.data_json)
        out.append({
            "id": p.id,
            "name": p.name,
            "institution": p.institution,
            "year": p.year,
            "period_name": p.period_name,
            "is_demo": p.is_demo,
            "counts": {
                "rooms": len(data.get("rooms", [])),
                "classes": len(data.get("classes", [])),
                "teachers": len(data.get("teachers", [])),
                "subjects": len(data.get("subjects", [])),
                "services": len(data.get("services", [])),
                "exams": len(data.get("exams", [])),
                "students": len(data.get("students", [])),
            },
            "updated_at": p.updated_at.isoformat() if p.updated_at else "",
        })
    return out


@app.post("/api/projects")
def create_project(payload: Dict[str, Any] = Body(...), db: Session = Depends(get_db)) -> Dict[str, Any]:
    pid = payload.get("id") or f"proj_{uuid.uuid4().hex[:8]}"
    if db.query(ProjectRow).filter(ProjectRow.id == pid).first():
        raise HTTPException(status_code=409, detail=f"Un projet avec l'identifiant '{pid}' existe déjà.")
    base_data = payload.get("data") or {
        "schema_version": "1.0",
        "meta": {
            "institution": payload.get("institution", "Nouvel Établissement"),
            "year": payload.get("year", "2026-2027"),
            "period": payload.get("period_name", "Semestre 1"),
        },
        "time": {
            "tick_minutes": 5,
            "days": ["MON", "TUE", "WED", "THU", "FRI", "SAT"],
            "grids": [{"id": "G_DEFAULT", "name": "Grille standard", "slots": [["08:30", "10:15"], ["10:30", "12:15"], ["14:00", "15:45"], ["16:00", "17:45"]], "breaks_not_crossable": [["12:15", "14:00"]]}],
            "forbidden": [],
        },
        "buildings": [{"id": "A", "name": "Bâtiment A"}],
        "travel_minutes": [],
        "equipment": [],
        "rooms": [], "room_combinations": [],
        "classes": [], "cohorts": [], "teachers": [], "subjects": [], "services": [],
        "locks": [], "links": [], "exam_sessions": [], "students": [], "exams": [], "enrollments": [], "exam_links": [],
    }
    proj = ProjectRow(
        id=pid,
        name=payload.get("name", "Nouveau Projet"),
        institution=base_data["meta"].get("institution", ""),
        year=base_data["meta"].get("year", "2026-2027"),
        period_name=base_data["meta"].get("period", ""),
        is_demo=False,
        data_json=json.dumps(base_data, ensure_ascii=False),
    )
    db.add(proj)
    sc = ScenarioRow(
        id=f"sc_{uuid.uuid4().hex[:8]}",
        project_id=pid,
        name="Scénario 1",
        problem_mode="timetable",
        constraints_json=json.dumps(default_constraint_instances(), ensure_ascii=False),
        params_json=json.dumps({"time_limit_s": 10, "seed": 42, "metaheuristic": "sa", "relaxed": False}),
    )
    db.add(sc)
    db.commit()
    return {"id": pid, "scenario_id": sc.id}


@app.post("/api/projects/demo/reset")
def reset_demo(kind: str = Query("all"), db: Session = Depends(get_db)) -> Dict[str, Any]:
    if kind == "empty":
        proj = _create_empty_demo(db)
        return {"id": proj.id, "ok": True}
    if kind == "full":
        proj = _create_full_demo(db)
        return {"id": proj.id, "ok": True}
    emp = _create_empty_demo(db)
    full = _create_full_demo(db)
    return {"id": full.id, "empty_id": emp.id, "ok": True}


@app.delete("/api/projects/{project_id}")
def delete_project(project_id: str, db: Session = Depends(get_db)) -> Dict[str, Any]:
    proj = db.query(ProjectRow).filter(ProjectRow.id == project_id).first()
    if not proj:
        raise HTTPException(status_code=404, detail="Projet introuvable")
    if proj.is_demo:
        raise HTTPException(status_code=400, detail="Le projet de démonstration ne peut pas être supprimé (utilisez Réinitialiser).")
    db.delete(proj)
    db.commit()
    return {"ok": True}


@app.get("/api/projects/{project_id}")
def get_project(project_id: str, db: Session = Depends(get_db)) -> Dict[str, Any]:
    proj = db.query(ProjectRow).filter(ProjectRow.id == project_id).first()
    if not proj:
        raise HTTPException(status_code=404, detail="Projet introuvable")
    data = json.loads(proj.data_json)
    scenarios = []
    for sc in proj.scenarios:
        sols = [
            {
                "id": s.id, "problem": s.problem, "outcome": s.outcome, "valid": s.valid,
                "optimal": s.optimal, "stop_reason": s.stop_reason,
                "hard_violations": s.hard_violations, "locked_violations": s.locked_violations,
                "soft_cost": s.soft_cost, "seed": s.seed, "elapsed_s": s.elapsed_s,
                "origin": s.origin, "status_label": s.status_label, "verified_ok": s.verified_ok,
                "created_at": s.created_at.isoformat() if s.created_at else "",
                "solution": json.loads(s.solution_json),
                "report": json.loads(s.report_json),
            }
            for s in sorted(sc.solutions, key=lambda x: x.created_at, reverse=True)
        ]
        scenarios.append({
            "id": sc.id,
            "name": sc.name,
            "problem_mode": sc.problem_mode,
            "constraints": json.loads(sc.constraints_json),
            "params": json.loads(sc.params_json),
            "solutions": sols,
        })
    return {
        "id": proj.id,
        "name": proj.name,
        "institution": proj.institution,
        "year": proj.year,
        "period_name": proj.period_name,
        "is_demo": proj.is_demo,
        "data": data,
        "scenarios": scenarios,
    }


@app.post("/api/projects/{project_id}/switch-semester")
def switch_semester(project_id: str, payload: Dict[str, Any] = Body(...), db: Session = Depends(get_db)) -> Dict[str, Any]:
    """Switch between Semestre Impair (S1/S3/S5) and Semestre Pair (S2/S4/S6 with S6 on Stage PFE)."""
    proj = db.query(ProjectRow).filter(ProjectRow.id == project_id).first()
    if not proj:
        raise HTTPException(status_code=404, detail="Projet introuvable")
    target = payload.get("parity", "pair")
    if target not in ("pair", "impair"):
        raise HTTPException(status_code=400, detail="Parité invalide (pair ou impair)")

    data = json.loads(proj.data_json)
    cur_parity = data.get("meta", {}).get("semester_parity", "impair")
    if cur_parity == target:
        return {"ok": True, "parity": target, "s6_pfe_classes": [c["j"] for c in data.get("classes", []) if c.get("in_internship")]}

    keys = ["classes", "subjects", "services", "cohorts", "students", "exams", "enrollments", "exam_sessions", "locks"]
    cache = data.setdefault("semesters_cache", {})
    cache[cur_parity] = {k: copy.deepcopy(data.get(k, [])) for k in keys}

    if target in cache:
        nxt = cache[target]
    else:
        nxt = convert_semester_snapshot(data, target)
        cache[target] = copy.deepcopy(nxt)

    for k in keys:
        data[k] = nxt.get(k, [])

    data.setdefault("meta", {})["semester_parity"] = target
    data["meta"]["period"] = "Semestre pair (S2, S4, S6 — S6 en stage PFE)" if target == "pair" else "Semestre impair (S1, S3, S5)"
    data["meta"]["week_label"] = "Semaine type (Semestre Pair · S6 PFE)" if target == "pair" else "Semaine type (Semestre Impair)"
    proj.period_name = data["meta"]["period"]
    proj.data_json = json.dumps(data, ensure_ascii=False)
    _log_audit(db, project_id, "switch_semester", target)
    db.commit()
    return {
        "ok": True,
        "parity": target,
        "s6_pfe_classes": [c["j"] for c in data.get("classes", []) if c.get("in_internship")],
    }


@app.put("/api/projects/{project_id}/data")
def update_project_data(project_id: str, payload: Dict[str, Any] = Body(...), db: Session = Depends(get_db)) -> Dict[str, Any]:
    proj = db.query(ProjectRow).filter(ProjectRow.id == project_id).first()
    if not proj:
        raise HTTPException(status_code=404, detail="Projet introuvable")
    if "name" in payload and payload["name"] is not None:
        proj.name = payload["name"]
    if "data" in payload:
        if not isinstance(payload["data"], dict):
            raise HTTPException(status_code=400, detail="Le champ 'data' doit être un objet JSON.")
        data = payload["data"]
        proj.data_json = json.dumps(data, ensure_ascii=False)
        meta = data.get("meta", {})
        if meta.get("institution"):
            proj.institution = meta["institution"]
        if meta.get("year"):
            proj.year = meta["year"]
        if meta.get("period"):
            proj.period_name = meta["period"]
    elif "name" not in payload:
        raise HTTPException(status_code=400, detail="Payload attendu : {'data': {...}} ou {'name': '...'}.")
    _log_audit(db, project_id, "update_data", "project")
    db.commit()
    return {"ok": True}


@app.put("/api/scenarios/{scenario_id}/constraints")
def update_scenario_constraints(scenario_id: str, payload: Dict[str, Any] = Body(...), db: Session = Depends(get_db)) -> Dict[str, Any]:
    sc = db.query(ScenarioRow).filter(ScenarioRow.id == scenario_id).first()
    if not sc:
        raise HTTPException(status_code=404, detail="Scénario introuvable")
    constraints = payload.get("constraints", [])
    try:
        validate_constraint_update(constraints)
    except ValueError as e:
        raise HTTPException(status_code=400, detail=str(e))
    sc.constraints_json = json.dumps(constraints, ensure_ascii=False)
    if "params" in payload:
        sc.params_json = json.dumps(payload["params"], ensure_ascii=False)
    db.commit()
    return {"ok": True}


@app.post("/api/scenarios/{scenario_id}/apply-profile/{profile_key}")
def apply_profile(scenario_id: str, profile_key: str, db: Session = Depends(get_db)) -> Dict[str, Any]:
    sc = db.query(ScenarioRow).filter(ScenarioRow.id == scenario_id).first()
    if not sc:
        raise HTTPException(status_code=404, detail="Scénario introuvable")
    prof = PROFILES.get(profile_key)
    if not prof:
        raise HTTPException(status_code=404, detail="Profil inconnu")
    items = default_constraint_instances()
    for c in items:
        if c["type"] in prof["overrides"] and not c.get("locked"):
            ov = prof["overrides"][c["type"]]
            c["mode"] = ov["mode"]
            c["weight"] = ov["weight"]
    sc.constraints_json = json.dumps(items, ensure_ascii=False)
    db.commit()
    return {"constraints": items, "profile": prof["name"]}


@app.post("/api/projects/{project_id}/validate")
def validate_project(project_id: str, problem: str = Query("timetable"), scenario_id: Optional[str] = Query(None), db: Session = Depends(get_db)) -> Dict[str, Any]:
    proj = db.query(ProjectRow).filter(ProjectRow.id == project_id).first()
    if not proj:
        raise HTTPException(status_code=404, detail="Projet introuvable")
    data = json.loads(proj.data_json)
    sc = db.query(ScenarioRow).filter(ScenarioRow.id == scenario_id).first() if scenario_id else proj.scenarios[0]
    constraints = json.loads(sc.constraints_json) if sc else default_constraint_instances()
    try:
        inst = build_instance_json(data, constraints, problem=problem)
        rc, rep = run_validate(inst)
        return {"exit_code": rc, "report": rep}
    except ValueError as e:
        raise HTTPException(status_code=400, detail=str(e))
    except FileNotFoundError as e:
        raise HTTPException(status_code=503, detail=str(e))


def _prepare_solve_context(project_id: str, payload: Dict[str, Any], db: Session) -> Dict[str, Any]:
    proj = db.query(ProjectRow).filter(ProjectRow.id == project_id).first()
    if not proj:
        raise HTTPException(status_code=404, detail="Projet introuvable")
    scenario_id = payload.get("scenario_id") or proj.scenarios[0].id
    sc = db.query(ScenarioRow).filter(ScenarioRow.id == scenario_id, ScenarioRow.project_id == project_id).first()
    if not sc:
        raise HTTPException(status_code=400, detail="Scénario introuvable ou n'appartenant pas à ce projet")

    problem = payload.get("problem", "timetable")
    if problem not in ("timetable", "exams"):
        raise HTTPException(status_code=400, detail="Mode de problème invalide ('timetable' ou 'exams').")
    try:
        time_limit = float(payload.get("time_limit_s", 8.0))
    except (TypeError, ValueError):
        raise HTTPException(status_code=400, detail="time_limit_s doit être un nombre valide.")
    if not (0.1 <= time_limit <= 600.0):
        raise HTTPException(status_code=400, detail="time_limit_s doit être compris entre 0.1 et 600 secondes.")
    try:
        seed = int(payload.get("seed", 42))
    except (TypeError, ValueError):
        raise HTTPException(status_code=400, detail="seed doit être un entier valide.")
    if seed < 0:
        raise HTTPException(status_code=400, detail="seed doit être >= 0.")
    raw_mi = payload.get("max_iterations")
    max_iterations: Optional[int] = None
    if raw_mi not in (None, "", 0):
        try:
            max_iterations = int(raw_mi)
        except (TypeError, ValueError):
            raise HTTPException(status_code=400, detail="max_iterations doit être un entier valide.")
        if max_iterations < 0 or max_iterations > 10_000_000:
            raise HTTPException(status_code=400, detail="max_iterations doit être compris entre 0 et 10 000 000.")
    relaxed = bool(payload.get("relaxed", False))
    meta = payload.get("metaheuristic", "sa")
    if meta not in ("sa", "lahc"):
        raise HTTPException(status_code=400, detail="Métaheuristique invalide ('sa' ou 'lahc').")
    partial_filiere = payload.get("partial_filiere")
    warm_solution_id = payload.get("warm_solution_id")

    data = json.loads(proj.data_json)
    constraints = json.loads(sc.constraints_json)

    warm_sol = None
    if warm_solution_id:
        ws_row = db.query(SolutionRow).filter(SolutionRow.id == warm_solution_id).first()
        if not ws_row or ws_row.scenario.project_id != project_id:
            raise HTTPException(status_code=400, detail="Solution de warm-start invalide ou d'un autre projet")
        warm_sol = json.loads(ws_row.solution_json)

    inst = build_instance_json(
        data, constraints, problem=problem,
        params={
            "time_limit_s": time_limit, "seed": seed, "threads": 1,
            "relaxed": relaxed, "metaheuristic": meta,
            **({"max_iterations": max_iterations} if max_iterations else {}),
        },
        partial_filiere=partial_filiere,
        reference_solution=warm_sol,
    )
    return {
        "scenario_id": scenario_id,
        "problem": problem,
        "time_limit": time_limit,
        "seed": seed,
        "max_iterations": max_iterations,
        "relaxed": relaxed,
        "meta": meta,
        "warm_sol": warm_sol,
        "inst": inst,
    }


def _execute_solve_and_store(
    ctx: Dict[str, Any],
    wdb: Session,
    on_progress: Optional[Any] = None,
) -> Dict[str, Any]:
    rc, sol, rep = run_solve(
        ctx["inst"],
        time_limit_s=ctx["time_limit"],
        seed=ctx["seed"],
        relaxed=ctx["relaxed"],
        metaheuristic=ctx["meta"],
        warm_solution=ctx["warm_sol"],
        on_progress=on_progress,
        max_iterations=ctx["max_iterations"],
    )
    sol_id = None
    py_verify = None
    if sol:
        py_verify = verify_exams_python(ctx["inst"], sol) if ctx["problem"] == "exams" else verify_timetable_python(ctx["inst"], sol)
        st_info = sol.get("status", {})
        sc_info = sol.get("score", {})
        sol_id = f"sol_{uuid.uuid4().hex[:8]}"
        row = SolutionRow(
            id=sol_id,
            scenario_id=ctx["scenario_id"],
            problem=ctx["problem"],
            outcome=st_info.get("outcome", "SOLVED_FEASIBLE"),
            valid=bool(st_info.get("valid", False)),
            optimal=bool(st_info.get("optimal", False)),
            stop_reason=st_info.get("stop_reason", ""),
            hard_violations=int(sc_info.get("hard", 0)),
            locked_violations=int(st_info.get("verified", {}).get("locked_violations", 0)),
            soft_cost=float(sc_info.get("soft", 0.0)),
            seed=ctx["seed"],
            elapsed_s=float(sol.get("engine", {}).get("elapsed_s", 0.0)),
            origin="generated",
            verified_ok=bool(st_info.get("verified", {}).get("ok", False)) and bool(py_verify.get("valid", False)),
            solution_json=json.dumps(sol, ensure_ascii=False),
            report_json=json.dumps(rep or {}, ensure_ascii=False),
        )
        wdb.add(row)
        wdb.commit()

    return {
        "exit_code": rc,
        "solution_id": sol_id,
        "solution": sol,
        "verify_report": rep,
        "python_verify": py_verify,
    }


@app.post("/api/projects/{project_id}/solve-sync")
def solve_sync(project_id: str, payload: Dict[str, Any] = Body(...), db: Session = Depends(get_db)) -> Dict[str, Any]:
    """Single-request synchronous solve for serverless deployments (Vercel) without shared SSE state."""
    ctx = _prepare_solve_context(project_id, payload, db)
    progress: List[Dict[str, Any]] = []
    try:
        res = _execute_solve_and_store(ctx, db, on_progress=progress.append)
    except FileNotFoundError as e:
        raise HTTPException(status_code=503, detail=str(e))
    res["progress"] = progress
    return res


@app.post("/api/projects/{project_id}/solve")
def start_solve(project_id: str, payload: Dict[str, Any] = Body(...), db: Session = Depends(get_db)) -> Dict[str, Any]:
    ctx = _prepare_solve_context(project_id, payload, db)

    # Prune old completed jobs to bound ACTIVE_JOBS memory
    if len(ACTIVE_JOBS) > 80:
        for k in [jk for jk, jv in list(ACTIVE_JOBS.items()) if jv.get("done")][:-40]:
            ACTIVE_JOBS.pop(k, None)

    job_id = uuid.uuid4().hex[:12]
    q: queue.Queue = queue.Queue()
    ACTIVE_JOBS[job_id] = {"queue": q, "done": False, "result": None}

    def worker() -> None:
        from database import SessionLocal
        wdb = SessionLocal()
        try:
            def on_prog(ev: Dict[str, Any]) -> None:
                q.put({"event": "progress", "data": ev})

            result_payload = _execute_solve_and_store(ctx, wdb, on_progress=on_prog)
            ACTIVE_JOBS[job_id]["result"] = result_payload
            q.put({"event": "done", "data": result_payload})
        except Exception as exc:
            q.put({"event": "error", "data": {"message": str(exc)}})
        finally:
            ACTIVE_JOBS[job_id]["done"] = True
            wdb.close()

    threading.Thread(target=worker, daemon=True).start()
    return {"job_id": job_id}


@app.get("/api/solve/stream/{job_id}")
async def stream_solve(job_id: str) -> StreamingResponse:
    job = ACTIVE_JOBS.get(job_id)
    if not job:
        raise HTTPException(status_code=404, detail="Job introuvable")

    async def gen():
        q: queue.Queue = job["queue"]
        while True:
            try:
                item = q.get_nowait()
                yield f"event: {item['event']}\ndata: {json.dumps(item['data'], ensure_ascii=False)}\n\n"
                if item["event"] in ("done", "error"):
                    break
            except queue.Empty:
                if job["done"]:
                    break
                yield ": keepalive\n\n"
                await asyncio.sleep(0.25)

    return StreamingResponse(gen(), media_type="text/event-stream")


@app.post("/api/projects/{project_id}/evaluate-official")
def evaluate_official(project_id: str, db: Session = Depends(get_db)) -> Dict[str, Any]:
    """Evaluate the baseline EDT reference against active constraints."""
    proj = db.query(ProjectRow).filter(ProjectRow.id == project_id).first()
    if not proj:
        raise HTTPException(status_code=404, detail="Projet introuvable")
    data = json.loads(proj.data_json)
    ref = data.get("official_edt_reference")
    if not ref:
        raise HTTPException(status_code=404, detail="Aucun EDT officiel de référence dans ce projet")
    sc = proj.scenarios[0]
    constraints = json.loads(sc.constraints_json)
    inst = build_instance_json(data, constraints, problem="timetable")
    try:
        rc_e, eval_rep = run_evaluate(inst, ref)
        rc_v, ver_rep = run_verify(inst, ref)
    except FileNotFoundError as e:
        raise HTTPException(status_code=503, detail=str(e))
    # Save as imported reference solution if not already saved
    existing = db.query(SolutionRow).filter(SolutionRow.scenario_id == sc.id, SolutionRow.origin == "imported").first()
    sol_obj = copy.deepcopy(ref)
    sol_obj["score"] = {"hard": eval_rep.get("hard_violations", 0), "soft": eval_rep.get("soft_cost", 0.0), "by_constraint": eval_rep.get("by_constraint", {})}
    sol_obj["status"] = {"outcome": eval_rep.get("outcome", "IMPORTED"), "valid": eval_rep.get("valid", False), "optimal": False}
    if not existing:
        existing = SolutionRow(
            id=f"sol_official_{project_id[:6]}",
            scenario_id=sc.id,
            problem="timetable",
            outcome=eval_rep.get("outcome", "IMPORTED"),
            valid=bool(eval_rep.get("valid", False)),
            hard_violations=int(eval_rep.get("hard_violations", 0)),
            soft_cost=float(eval_rep.get("soft_cost", 0.0)),
            origin="imported",
            verified_ok=(rc_v == 0),
            solution_json=json.dumps(sol_obj, ensure_ascii=False),
            report_json=json.dumps(eval_rep, ensure_ascii=False),
        )
        db.add(existing)
    else:
        existing.hard_violations = int(eval_rep.get("hard_violations", 0))
        existing.soft_cost = float(eval_rep.get("soft_cost", 0.0))
        existing.valid = bool(eval_rep.get("valid", False))
        existing.solution_json = json.dumps(sol_obj, ensure_ascii=False)
        existing.report_json = json.dumps(eval_rep, ensure_ascii=False)
    db.commit()
    return {"solution_id": existing.id, "evaluate": eval_rep, "verify": ver_rep}


def _hhmm_min(hhmm: str) -> int:
    h, m = map(int, hhmm.strip()[:5].split(":"))
    return h * 60 + m


def _periods_overlap(d1: str, s1: str, e1: str, d2: str, s2: str, e2: str) -> bool:
    if d1 != d2:
        return False
    return _hhmm_min(s1) < _hhmm_min(e2) and _hhmm_min(s2) < _hhmm_min(e1)


@app.post("/api/solutions/{solution_id}/move-options")
def solution_move_options(solution_id: str, payload: Dict[str, Any] = Body(...), db: Session = Depends(get_db)) -> Dict[str, Any]:
    sol_row = db.query(SolutionRow).filter(SolutionRow.id == solution_id).first()
    if not sol_row:
        raise HTTPException(status_code=404, detail="Solution introuvable")
    sc = sol_row.scenario
    proj = sc.project
    data = json.loads(proj.data_json)
    constraints = json.loads(sc.constraints_json)
    inst = build_instance_json(data, constraints, problem=sol_row.problem)
    sol = json.loads(sol_row.solution_json)

    item_idx = int(payload.get("item_index", 0))
    from engine_client import run_move_options
    try:
        rpc_res = run_move_options(inst, sol, item_idx)
    except FileNotFoundError as e:
        raise HTTPException(status_code=503, detail=str(e))
    if "error" in rpc_res and rpc_res["error"]:
        msg = rpc_res["error"].get("message", str(rpc_res["error"])) if isinstance(rpc_res["error"], dict) else str(rpc_res["error"])
        raise HTTPException(status_code=400, detail=msg)
    result = rpc_res.get("result") or {}
    return {"options": result.get("options", [])}


@app.post("/api/solutions/{solution_id}/apply-move")
def solution_apply_move(solution_id: str, payload: Dict[str, Any] = Body(...), db: Session = Depends(get_db)) -> Dict[str, Any]:
    sol_row = db.query(SolutionRow).filter(SolutionRow.id == solution_id).first()
    if not sol_row:
        raise HTTPException(status_code=404, detail="Solution introuvable")
    sc = sol_row.scenario
    proj = sc.project
    data = json.loads(proj.data_json)
    constraints = json.loads(sc.constraints_json)
    inst = build_instance_json(data, constraints, problem=sol_row.problem)
    sol = json.loads(sol_row.solution_json)
    item_idx = int(payload.get("item_index", 0))

    from engine_client import run_apply_move
    mv = {"item_index": item_idx}
    if sol_row.problem == "timetable":
        mv.update({"day": payload["day"], "start": payload["start"], "room": payload["room"]})
    else:
        mv.update({"period": payload["period"]})

    try:
        rpc_res = run_apply_move(inst, sol, mv)
        if "error" in rpc_res and rpc_res["error"] or not rpc_res.get("result"):
            err = rpc_res.get("error")
            msg = err.get("message", str(err)) if isinstance(err, dict) else str(err or "Déplacement refusé")
            raise HTTPException(status_code=400, detail=f"Déplacement refusé : {msg}")

        new_sol = rpc_res["result"]
        _, eval_rep = run_evaluate(inst, new_sol)
        rc_v, ver_rep = run_verify(inst, new_sol)
    except FileNotFoundError as e:
        raise HTTPException(status_code=503, detail=str(e))
    hard_v = int(max(eval_rep.get("hard_violations", 0), ver_rep.get("hard_violations", 0)))
    locked_v = int(ver_rep.get("locked_violations", 0))
    if rc_v != 0 or hard_v > 0 or locked_v > 0:
        raise HTTPException(
            status_code=400,
            detail=f"Déplacement refusé ({hard_v} hard, {locked_v} verrouillée(s)) : vérification indépendante échouée.",
        )

    new_sol["score"] = {"hard": 0, "soft": eval_rep.get("soft_cost", 0.0), "by_constraint": eval_rep.get("by_constraint", {})}
    new_sol["status"]["valid"] = True
    new_sol["status"]["outcome"] = "SOLVED_FEASIBLE"
    new_sol["status"]["verified"] = {
        "by": "planc verify",
        "ok": True,
        "locked_violations": 0,
        "scope": ver_rep.get("verification_scope", ""),
    }

    sol_row.solution_json = json.dumps(new_sol, ensure_ascii=False)
    sol_row.report_json = json.dumps(ver_rep or {}, ensure_ascii=False)
    sol_row.valid = True
    sol_row.verified_ok = True
    sol_row.hard_violations = 0
    sol_row.locked_violations = 0
    sol_row.soft_cost = float(new_sol.get("score", {}).get("soft", 0.0))
    sol_row.origin = "manual"
    db.commit()
    return {"solution": new_sol}


@app.get("/api/projects/{project_id}/exam-conflicts")
def exam_conflict_graph(project_id: str, db: Session = Depends(get_db)) -> Dict[str, Any]:
    """Return nodes & edges of student-level exam conflict graph for interactive visualization (§12.4)."""
    proj = db.query(ProjectRow).filter(ProjectRow.id == project_id).first()
    if not proj:
        raise HTTPException(status_code=404, detail="Projet introuvable")
    data = json.loads(proj.data_json)
    exams = data.get("exams", [])
    enrollments = [e for e in data.get("enrollments", []) if e.get("sits_exam", True)]
    by_exam: Dict[str, set] = {}
    for e in enrollments:
        by_exam.setdefault(e["item"], set()).add(e["student"])

    nodes = [{"id": ex["id"], "label": ex.get("name", ex["m"]), "j": ex.get("j", ""), "count": len(by_exam.get(ex["id"], set()))} for ex in exams]
    edges = []
    ex_ids = [ex["id"] for ex in exams]
    for i in range(len(ex_ids)):
        s1 = by_exam.get(ex_ids[i], set())
        for j in range(i + 1, len(ex_ids)):
            s2 = by_exam.get(ex_ids[j], set())
            common = s1 & s2
            if common:
                ex1 = exams[i]
                ex2 = exams[j]
                is_ajac = ex1.get("j") != ex2.get("j")
                edges.append({"source": ex_ids[i], "target": ex_ids[j], "weight": len(common), "is_ajac": is_ajac})
    return {"nodes": nodes, "edges": edges}


@app.get("/api/projects/{project_id}/export-plan")
def export_plan_file(project_id: str, db: Session = Depends(get_db)) -> Response:
    proj = db.query(ProjectRow).filter(ProjectRow.id == project_id).first()
    if not proj:
        raise HTTPException(status_code=404, detail="Projet introuvable")
    payload = {"schema_version": "1.0", "name": proj.name, "data": json.loads(proj.data_json)}
    return Response(
        content=json.dumps(payload, ensure_ascii=False, indent=2).encode("utf-8"),
        media_type="application/json",
        headers={"Content-Disposition": f'attachment; filename="{project_id}.plan"'},
    )


@app.post("/api/projects/import-plan")
def import_plan_file(payload: Any = Body(...), db: Session = Depends(get_db)) -> Dict[str, Any]:
    if not isinstance(payload, dict):
        raise HTTPException(status_code=400, detail="Fichier .plan invalide : objet JSON attendu.")
    plan_data = payload.get("data")
    if plan_data is None and "meta" in payload and "time" in payload:
        plan_data = payload
    if not isinstance(plan_data, dict):
        raise HTTPException(status_code=400, detail="Fichier .plan invalide : champ 'data' objet requis.")
    if not isinstance(plan_data.get("meta"), dict) or not isinstance(plan_data.get("time"), dict):
        raise HTTPException(status_code=400, detail="Fichier .plan invalide : 'data.meta' et 'data.time' requis.")
    for arr_key in ("rooms", "classes", "teachers", "subjects", "services", "students", "exams", "enrollments"):
        if arr_key in plan_data and not isinstance(plan_data[arr_key], list):
            raise HTTPException(status_code=400, detail=f"Fichier .plan invalide : 'data.{arr_key}' doit être une liste.")
    name = payload.get("name")
    if not isinstance(name, str) or not name.strip():
        name = "Projet Importé"
    return create_project({"name": name.strip(), "data": plan_data}, db)


@app.get("/api/excel/template")
def download_excel_template() -> Response:
    content = generate_import_template_bytes()
    return Response(
        content=content,
        media_type="application/vnd.openxmlformats-officedocument.spreadsheetml.sheet",
        headers={"Content-Disposition": 'attachment; filename="modele_import.xlsx"'},
    )


@app.post("/api/projects/{project_id}/import-excel")
async def import_excel_route(project_id: str, file: UploadFile = File(...), replace: bool = Query(False), db: Session = Depends(get_db)) -> Dict[str, Any]:
    proj = db.query(ProjectRow).filter(ProjectRow.id == project_id).first()
    if not proj:
        raise HTTPException(status_code=404, detail="Projet introuvable")
    raw = await file.read()
    data = json.loads(proj.data_json)
    try:
        updated, report = import_excel_bytes(raw, copy.deepcopy(data), replace=replace)
    except Exception as exc:
        raise HTTPException(status_code=400, detail={"message": f"Fichier Excel invalide : {exc}", "report": []})
    errors = [m for m in report if m.get("level") == "error"]
    if errors:
        raise HTTPException(status_code=400, detail={"message": f"{len(errors)} erreur(s) dans le classeur Excel.", "report": report})
    proj.data_json = json.dumps(updated, ensure_ascii=False)
    db.commit()
    return {"ok": True, "report": report}


@app.get("/api/solutions/{solution_id}/export/{fmt}")
def export_solution(
    solution_id: str,
    fmt: str,
    filter_class: Optional[str] = Query(None),
    filter_teacher: Optional[str] = Query(None),
    filter_section: Optional[str] = Query(None),
    filter_tp: Optional[str] = Query(None),
    doc_type: str = Query("calendar"),
    pseudo: bool = Query(False),
    db: Session = Depends(get_db),
) -> Response:
    sol_row = db.query(SolutionRow).filter(SolutionRow.id == solution_id).first()
    if not sol_row:
        raise HTTPException(status_code=404, detail="Solution introuvable")
    data = json.loads(sol_row.scenario.project.data_json)
    sol = json.loads(sol_row.solution_json)

    if fmt == "json":
        return Response(json.dumps(sol, ensure_ascii=False, indent=2).encode("utf-8"), media_type="application/json",
                        headers={"Content-Disposition": f'attachment; filename="{solution_id}.json"'})
    if fmt == "csv":
        return Response(export_timetable_csv(data, sol, pseudo), media_type="text/csv; charset=utf-8",
                        headers={"Content-Disposition": 'attachment; filename="emploi_du_temps.csv"'})
    if fmt == "xlsx":
        if sol_row.problem == "exams":
            return Response(export_exams_xlsx(data, sol, pseudo),
                            media_type="application/vnd.openxmlformats-officedocument.spreadsheetml.sheet",
                            headers={"Content-Disposition": 'attachment; filename="examens_tableau.xlsx"'})
        return Response(export_timetable_xlsx(data, sol, pseudo, filter_class=filter_class, filter_section=filter_section, filter_tp=filter_tp),
                        media_type="application/vnd.openxmlformats-officedocument.spreadsheetml.sheet",
                        headers={"Content-Disposition": 'attachment; filename="emploi_du_temps.xlsx"'})
    if fmt == "ics":
        return Response(export_timetable_ics(data, sol, filter_teacher, filter_class, filter_section=filter_section, filter_tp=filter_tp, pseudo=pseudo), media_type="text/calendar; charset=utf-8",
                        headers={"Content-Disposition": 'attachment; filename="emploi_du_temps.ics"'})
    if fmt == "pdf":
        if sol_row.problem == "exams":
            pdf = export_exams_pdf(data, sol, doc_type=doc_type, pseudo=pseudo)
            return Response(pdf, media_type="application/pdf", headers={"Content-Disposition": f'attachment; filename="examens_{doc_type}.pdf"'})
        pdf = export_timetable_pdf(data, sol, filter_class=filter_class, filter_teacher=filter_teacher, filter_section=filter_section, filter_tp=filter_tp, pseudo=pseudo)
        return Response(pdf, media_type="application/pdf", headers={"Content-Disposition": 'attachment; filename="emploi_du_temps.pdf"'})
    if fmt == "zip":
        tt_sol = sol if sol_row.problem == "timetable" else None
        ex_sol = sol if sol_row.problem == "exams" else None
        return Response(export_batch_zip(data, tt_sol, ex_sol, pseudo), media_type="application/zip",
                        headers={"Content-Disposition": 'attachment; filename="exports_lot.zip"'})

    raise HTTPException(status_code=400, detail="Format d'export inconnu")


# Mount built frontend if present
FRONTEND_DIST = Path(__file__).resolve().parent.parent / "frontend" / "dist"
if FRONTEND_DIST.exists():
    app.mount("/", StaticFiles(directory=str(FRONTEND_DIST), html=True), name="frontend")
