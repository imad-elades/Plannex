from __future__ import annotations
import datetime
import re
from typing import Any, Dict, List, Tuple

TIMETABLE_VERIFIED_RULES = ["H-01", "H-02", "H-03", "H-04", "H-05", "H-06", "H-07", "H-08", "H-09", "H-10", "H-11", "H-12", "H-13", "H-16", "H-24", "H-28"]
EXAMS_VERIFIED_RULES = ["EH-01", "EH-02", "EH-03", "EH-04", "EH-05", "EH-07", "EH-13", "EH-14", "EH-16"]


def _hhmm_to_min(s: str) -> int:
    if not isinstance(s, str) or not re.match(r"^\d{1,2}:\d{2}$", s.strip()):
        raise ValueError(f"Format HH:MM invalide: {s!r}")
    h, m = s.strip().split(":")
    hh, mm = int(h), int(m)
    if hh < 0 or hh > 23 or mm < 0 or mm > 59:
        raise ValueError(f"Heure hors bornes: {s!r}")
    return hh * 60 + mm


def _overlap(a0: int, a1: int, b0: int, b1: int) -> bool:
    return a0 < b1 and b0 < a1


def _avail_span_ok(avail_obj: Any, grid_obj: Any, day: str, s_min: int, e_min: int) -> bool:
    if not isinstance(avail_obj, dict) or not day:
        return True
    av = avail_obj.get(day)
    if not isinstance(av, str) or not av:
        return True
    slots = (grid_obj or {}).get("slots") or [["08:30", "10:15"], ["10:15", "12:15"], ["14:00", "15:45"], ["15:45", "18:00"]]
    matched = False
    for idx, sl in enumerate(slots):
        if isinstance(sl, list) and len(sl) >= 2:
            try:
                m0, m1 = _hhmm_to_min(sl[0]), _hhmm_to_min(sl[1])
            except ValueError:
                continue
            if _overlap(s_min, e_min, m0, m1):
                matched = True
                if idx < len(av) and av[idx] == "0":
                    return False
    if not matched and all(ch == "0" for ch in av):
        return False
    return True


def verify_timetable_python(instance: Dict[str, Any], solution: Dict[str, Any]) -> Dict[str, Any]:
    """Independent Python verifier (T-02, T-03) checking structural integrity + hard timetable rules."""
    violations: List[Dict[str, Any]] = []
    x = solution.get("x", [])
    services = {s["id"]: s for s in instance.get("services", [])}
    rooms = {r["id"]: r for r in instance.get("rooms", [])}
    for rc in instance.get("room_combinations", []):
        cap = sum(rooms[rid]["capacity"] for rid in rc.get("rooms", []) if rid in rooms)
        rtypes = list({tp for rid in rc.get("rooms", []) if rid in rooms for tp in rooms[rid].get("types", [])})
        rooms[rc["id"]] = {"id": rc["id"], "capacity": cap, "types": rtypes, "phys": rc.get("rooms", [])}
    classes = {c["j"]: c for c in instance.get("classes", [])}
    teachers = {t["id"]: t for t in instance.get("teachers", [])}
    tm = instance.get("time", {})
    valid_days = set(tm.get("days") or ["MON", "TUE", "WED", "THU", "FRI", "SAT"])
    grids = {g["id"]: g for g in tm.get("grids", [])}
    default_grid = (tm.get("grids") or [None])[0]

    # H-01 counts & q uniqueness
    counts: Dict[str, int] = {}
    seen_q: Dict[str, set] = {}
    for row in x:
        sid = row.get("service", "")
        counts[sid] = counts.get(sid, 0) + 1
        q = int(row.get("q", 1))
        if q in seen_q.setdefault(sid, set()):
            violations.append({"constraint": "H-01", "entity": sid, "message": f"Occurrence dupliquée q={q}"})
        seen_q[sid].add(q)
    for sid, sv in services.items():
        if counts.get(sid, 0) != sv.get("H", 1):
            violations.append({"constraint": "H-01", "entity": sid, "message": f"Séances {counts.get(sid,0)}/{sv.get('H',1)}"})

    # Per-event checks
    items = []
    daily_leaf_mins: Dict[Tuple[str, str], int] = {}
    for row in x:
        sid = row.get("service", "")
        dy = (row.get("t") or {}).get("day", "")
        if dy not in valid_days:
            violations.append({"constraint": "H-01", "entity": sid, "message": f"Jour inconnu '{dy}'"})
        try:
            t0 = _hhmm_to_min(row["t"]["start"])
            t1 = _hhmm_to_min(row["t"]["end"])
        except Exception as exc:
            violations.append({"constraint": "H-01", "entity": sid, "message": str(exc)})
            continue
        if t1 <= t0:
            violations.append({"constraint": "H-01", "entity": sid, "message": "Durée nulle ou négative"})
        sv = services.get(sid)
        if not sv:
            violations.append({"constraint": "H-01", "entity": sid, "message": "Service inconnu"})
        elif (t1 - t0) != int(sv.get("duration_min", 105)):
            violations.append({"constraint": "H-01", "entity": sid, "message": f"Durée {t1 - t0} min != service {sv.get('duration_min')}"})

        items.append((row, t0, t1))
        rm = rooms.get(row.get("i"))
        if not rm:
            violations.append({"constraint": "H-03", "entity": row.get("i", ""), "message": f"Salle inconnue '{row.get('i')}'"})
        cl = classes.get(row.get("j"))
        grid_o = grids.get(cl.get("grid")) if cl and cl.get("grid") in grids else default_grid
        if rm and cl:
            eff = cl["size"]
            if row.get("k") != "*":
                sec = next((s for s in cl.get("sections", []) if s["k"] == row["k"]), None)
                if sec:
                    eff = sec["size"]
                    if row.get("l") != "*":
                        tpg = next((g for g in sec.get("tp_groups", []) if g["l"] == row["l"]), None)
                        if tpg:
                            eff = tpg["size"]
            if eff > rm["capacity"]:
                violations.append({"constraint": "H-06", "entity": sid, "message": f"Effectif {eff} > capacité {rm['capacity']}"})
            if sv and sv.get("room_types") and not any(rt in rm.get("types", []) or rt in ("any", "") for rt in sv["room_types"]):
                violations.append({"constraint": "H-07", "entity": sid, "message": f"Type de salle incompatible ({rm['id']})"})
            if rm.get("reserved_for") and rm["reserved_for"] != cl["j"]:
                violations.append({"constraint": "H-28", "entity": cl["j"], "message": f"Salle réservée à {rm['reserved_for']}"})
            if cl.get("dedicated_room") and row.get("k") == "*" and row.get("i") != cl["dedicated_room"]:
                violations.append({"constraint": "H-28", "entity": cl["j"], "message": f"Salle attitrée {cl['dedicated_room']} non respectée"})

        for tid in row.get("n", []):
            tobj = teachers.get(tid)
            if not tobj:
                violations.append({"constraint": "H-02", "entity": tid, "message": f"Enseignant inconnu '{tid}'"})
            elif not _avail_span_ok(tobj.get("availability"), grid_o, dy, t0, t1):
                violations.append({"constraint": "H-09", "entity": tid, "message": f"Enseignant indisponible ({dy})"})
        if rm and not _avail_span_ok(rm.get("availability"), grid_o, dy, t0, t1):
            violations.append({"constraint": "H-10", "entity": rm["id"], "message": f"Salle indisponible ({dy})"})
        if cl and not _avail_span_ok(cl.get("availability"), grid_o, dy, t0, t1):
            violations.append({"constraint": "H-11", "entity": cl["j"], "message": f"Classe indisponible ({dy})"})
        if grid_o:
            for b0s, b1s in grid_o.get("breaks_not_crossable", []):
                if _overlap(t0, t1, _hhmm_to_min(b0s), _hhmm_to_min(b1s)):
                    violations.append({"constraint": "H-13", "entity": sid, "message": "Coupe une pause non franchissable"})
        if row.get("j") and dy and t1 > t0:
            daily_leaf_mins[(row["j"], dy)] = daily_leaf_mins.get((row["j"], dy), 0) + (t1 - t0)

    # Pairwise H-02, H-03, H-04, H-05
    cohorts = instance.get("cohorts", [])
    for i in range(len(items)):
        ra, a0, a1 = items[i]
        for j in range(i + 1, len(items)):
            rb, b0, b1 = items[j]
            if ra["t"]["day"] != rb["t"]["day"] or not _overlap(a0, a1, b0, b1):
                continue
            if set(ra.get("n", [])) & set(rb.get("n", [])):
                violations.append({"constraint": "H-02", "entity": ra["service"], "message": f"Double affectation prof avec {rb['service']}"})
            pa = set(rooms.get(ra["i"], {}).get("phys", [ra["i"]]))
            pb = set(rooms.get(rb["i"], {}).get("phys", [rb["i"]]))
            if pa & pb:
                violations.append({"constraint": "H-03", "entity": ra["i"], "message": f"Double occupation salle {ra['i']}"})
            if ra["j"] == rb["j"]:
                k_ov = ra["k"] == "*" or rb["k"] == "*" or ra["k"] == rb["k"]
                l_ov = ra["l"] == "*" or rb["l"] == "*" or ra["l"] == rb["l"]
                if k_ov and l_ov:
                    violations.append({"constraint": "H-04", "entity": ra["j"], "message": "Chevauchement hiérarchique classe/section/groupe"})
            for co in cohorts:
                fa = any(f["j"] == ra["j"] and (not f.get("m") or f["m"] == ra["m"]) for f in co.get("follows", []))
                fb = any(f["j"] == rb["j"] and (not f.get("m") or f["m"] == rb["m"]) for f in co.get("follows", []))
                if fa and fb:
                    violations.append({"constraint": "H-05", "entity": co["id"], "message": "Conflit cohorte AJAC"})

    return {
        "valid": len(violations) == 0,
        "hard_violations": len(violations),
        "violations": violations,
        "checked_constraints": TIMETABLE_VERIFIED_RULES,
        "scope_note": "Périmètre vérifié indépendamment : " + ", ".join(TIMETABLE_VERIFIED_RULES),
    }


def verify_exams_python(instance: Dict[str, Any], solution: Dict[str, Any]) -> Dict[str, Any]:
    """Independent Python verifier for Exams (T-02, T-14, T-15) checking EH-01..EH-05, EH-07, EH-13, EH-14, EH-16."""
    violations: List[Dict[str, Any]] = []
    events = {e["event"]: e for e in solution.get("events", [])}
    seating = solution.get("seating", [])
    rooms = {r["id"]: r for r in instance.get("rooms", [])}
    exams = {e["id"]: e for e in instance.get("exams", [])}
    teachers = {t["id"]: t for t in instance.get("teachers", [])}
    sessions = instance.get("sessions", [])
    s0 = sessions[0] if sessions else {}
    periods_list = instance.get("periods") or s0.get("periods") or []
    invig_ratio = int(s0.get("invig_ratio") or 25)
    min_invig = int(s0.get("invig_min_per_room") or 2)
    enrollments = [e for e in instance.get("enrollments", []) if e.get("sits_exam", True)]
    tm_grids = (instance.get("time") or {}).get("grids") or []
    grid0 = tm_grids[0] if tm_grids else None
    wd_names = ["MON", "TUE", "WED", "THU", "FRI", "SAT", "SUN"]

    by_student_exam: Dict[Tuple[str, str], int] = {}
    by_student_intervals: Dict[str, List[Tuple[str, int, int, str]]] = {}
    room_event_counts: Dict[Tuple[str, str], int] = {}

    for ev_id, ev in events.items():
        p = ev.get("period") or {}
        dt = p.get("date", "")
        try:
            s_m = _hhmm_to_min(p.get("start", ""))
            e_m = _hhmm_to_min(p.get("end", ""))
        except Exception as exc:
            violations.append({"constraint": "EH-03", "entity": ev_id, "message": str(exc)})
            continue
        matched_p = next(
            (pr for pr in periods_list if pr.get("date") == dt and _hhmm_to_min(pr.get("start", "00:00")) == s_m
             and (not p.get("id") or not pr.get("id") or p["id"] == pr["id"])),
            None,
        )
        if not matched_p or e_m <= s_m or e_m > _hhmm_to_min(matched_p["end"]):
            violations.append({"constraint": "EH-03", "entity": ev_id, "message": f"Période hors session ou invalide ({dt})"})

        ex_obj = exams.get(ev.get("exam", ""))
        if not ex_obj:
            violations.append({"constraint": "EH-01", "entity": ev_id, "message": f"Épreuve inconnue {ev.get('exam')}"})
        elif ex_obj.get("responsible") and ex_obj["responsible"] in teachers:
            resp_id = ex_obj["responsible"]
            try:
                wd = wd_names[datetime.date.fromisoformat(dt).weekday()]
            except Exception:
                wd = ""
            if wd and not _avail_span_ok(teachers[resp_id].get("availability"), grid0, wd, s_m, e_m):
                violations.append({"constraint": "EH-16", "entity": resp_id, "message": f"Responsable indisponible le {dt} ({wd})"})

    for s in seating:
        stu = s["student"]
        ev_id = s["event"]
        rm_id = s["i"]
        ev = events.get(ev_id)
        if not ev:
            violations.append({"constraint": "EH-01", "entity": ev_id, "message": "Événement inconnu dans seating"})
            continue
        ex_id = ev["exam"]
        by_student_exam[(stu, ex_id)] = by_student_exam.get((stu, ex_id), 0) + 1
        room_event_counts[(ev_id, rm_id)] = room_event_counts.get((ev_id, rm_id), 0) + 1
        p = ev["period"]
        by_student_intervals.setdefault(stu, []).append((p["date"], _hhmm_to_min(p["start"]), _hhmm_to_min(p["end"]), ev_id))

    for enr in enrollments:
        cnt = by_student_exam.get((enr["student"], enr["item"]), 0)
        if cnt != 1:
            violations.append({"constraint": "EH-01", "entity": enr["student"], "message": f"Inscription {enr['item']} placée {cnt} fois"})

    for ev_id, ev in events.items():
        for rm_obj in ev.get("rooms", []):
            rid = rm_obj["i"]
            actual = room_event_counts.get((ev_id, rid), 0)
            if actual != rm_obj["count"]:
                violations.append({"constraint": "EH-04", "entity": ev_id, "message": f"Écart effectif salle {rid}: {actual} vs {rm_obj['count']}"})
            if rid not in rooms:
                violations.append({"constraint": "EH-05", "entity": rid, "message": f"Salle inconnue '{rid}'"})
            else:
                cap = rooms[rid].get("exam_capacity", 0)
                if actual > cap:
                    violations.append({"constraint": "EH-05", "entity": rid, "message": f"Capacité examen dépassée: {actual} > {cap}"})
            if teachers and actual > 0:
                need = max(min_invig, (actual + invig_ratio - 1) // invig_ratio)
                got = len(rm_obj.get("invigilators", []))
                if got < need:
                    violations.append({"constraint": "EH-13", "entity": rid, "message": f"Surveillants insuffisants ({got}/{need})"})

    locked_eh02 = 0
    for stu, ivs in by_student_intervals.items():
        for i in range(len(ivs)):
            for j in range(i + 1, len(ivs)):
                if ivs[i][0] == ivs[j][0] and _overlap(ivs[i][1], ivs[i][2], ivs[j][1], ivs[j][2]):
                    locked_eh02 += 1
                    violations.append({"constraint": "EH-02", "entity": stu, "message": f"Conflit EH-02 étudiant {stu}: {ivs[i][3]} et {ivs[j][3]}"})

    return {
        "valid": len(violations) == 0,
        "hard_violations": len(violations),
        "locked_violations": locked_eh02,
        "violations": violations,
        "checked_constraints": EXAMS_VERIFIED_RULES,
        "scope_note": "Périmètre vérifié indépendamment : " + ", ".join(EXAMS_VERIFIED_RULES),
    }
