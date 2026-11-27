from __future__ import annotations
from typing import Any, Dict, List, Optional
from constraints_catalog import validate_constraint_update


def build_instance_json(
    project_data: Dict[str, Any],
    constraints: List[Dict[str, Any]],
    problem: str = "timetable",
    params: Optional[Dict[str, Any]] = None,
    partial_filiere: Optional[str] = None,
    reference_solution: Optional[Dict[str, Any]] = None,
) -> Dict[str, Any]:
    """Construct §14.1 instance.json for planc engine."""
    validate_constraint_update(constraints)

    # Filter constraints by domain + clean EH-02 to strictly {"type":"EH-02","mode":"hard"}
    c_out: List[Dict[str, Any]] = []
    for c in constraints:
        cid = c.get("type", "")
        if cid == "EH-02":
            c_out.append({"type": "EH-02", "mode": "hard"})
            continue
        is_exam_c = cid.startswith("EH-") or cid.startswith("ES-")
        if (problem == "exams" and is_exam_c) or (problem == "timetable" and not is_exam_c):
            entry: Dict[str, Any] = {"type": cid, "mode": c.get("mode", "hard")}
            if c.get("weight") is not None:
                entry["weight"] = c["weight"]
            if c.get("params"):
                entry["params"] = c["params"]
            if c.get("scope") is not None:
                entry["scope"] = c["scope"]
            c_out.append(entry)

    locks = list(project_data.get("locks", []))
    # Exclude classes currently in internship / Stage PFE (e.g. S6 PFE -> rooms freed!)
    internship_classes = {c["j"] for c in project_data.get("classes", []) if c.get("in_internship")}
    internship_service_ids = {s["id"] for s in project_data.get("services", []) if s.get("j") in internship_classes}
    active_classes = [c for c in project_data.get("classes", []) if c["j"] not in internship_classes]
    active_services = [s for s in project_data.get("services", []) if s.get("j") not in internship_classes]
    # Keep locks referencing non-existent services so the C11 engine catches orphan references instead of silently dropping them
    locks = [lk for lk in locks if lk.get("service") not in internship_service_ids]
    active_cohorts = [
        co for co in project_data.get("cohorts", [])
        if all(f.get("j") not in internship_classes for f in co.get("follows", []))
    ]

    # Partial generation (FR-044): lock sessions outside partial_filiere using reference_solution
    active_service_ids = {s["id"] for s in active_services}
    if problem == "timetable" and partial_filiere and reference_solution:
        classes_by_j = {c["j"]: c for c in active_classes}
        for x in reference_solution.get("x", []):
            if x.get("service") not in active_service_ids:
                continue
            cl = classes_by_j.get(x.get("j"), {})
            if cl.get("filiere") != partial_filiere:
                locks.append({
                    "service": x["service"],
                    "occurrence": x.get("q", 1),
                    "day": x["t"]["day"],
                    "start": x["t"]["start"],
                    "room": x["i"],
                })

    inst: Dict[str, Any] = {
        "schema_version": "1.0",
        "problem": problem,
        "meta": project_data.get("meta", {}),
        "time": project_data.get("time", {"tick_minutes": 5, "days": ["MON", "TUE", "WED", "THU", "FRI", "SAT"], "grids": [], "forbidden": []}),
        "buildings": project_data.get("buildings", []),
        "travel_minutes": project_data.get("travel_minutes", []),
        "equipment": project_data.get("equipment", []),
        "rooms": project_data.get("rooms", []),
        "room_combinations": project_data.get("room_combinations", []),
        "classes": active_classes,
        "cohorts": active_cohorts,
        "teachers": project_data.get("teachers", []),
        "subjects": project_data.get("subjects", []),
        "services": active_services,
        "locks": locks,
        "links": project_data.get("links", []),
        "policies": project_data.get("policies", {}),
        "constraints": c_out,
        "params": params or {"time_limit_s": 10, "seed": 42, "threads": 1, "relaxed": False},
    }

    if problem == "exams":
        sessions = project_data.get("exam_sessions", [])
        s0 = sessions[0] if sessions else {}
        internship_exam_ids = {ex["id"] for ex in project_data.get("exams", []) if ex.get("j") in internship_classes}
        internship_stu_ids = {st["id"] for st in project_data.get("students", []) if st.get("class_id") in internship_classes}
        active_exams = [ex for ex in project_data.get("exams", []) if ex.get("j") not in internship_classes]
        active_students = [st for st in project_data.get("students", []) if st.get("class_id") not in internship_classes]
        # Only filter enrollments excluded via Stage PFE; keep orphan references so engine reports PLANC_E_REF
        active_enrollments = [
            en for en in project_data.get("enrollments", [])
            if en.get("item") not in internship_exam_ids and en.get("student") not in internship_stu_ids
        ]
        exp_counts: Dict[str, int] = {}
        for en in active_enrollments:
            if en.get("sits_exam", True):
                exp_counts[en["item"]] = exp_counts.get(en["item"], 0) + 1
        inst["sessions"] = sessions
        inst["periods"] = s0.get("periods", project_data.get("periods", []))
        inst["students"] = active_students
        inst["exams"] = active_exams
        inst["enrollments"] = active_enrollments
        inst["expected_enrollments"] = exp_counts
        inst["exam_links"] = project_data.get("exam_links", [])

    return inst
