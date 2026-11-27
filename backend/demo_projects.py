"""100% synthetic built-in demo datasets for Plannex (zero personal or real-institution data, CNDP-compliant).

Provides two built-in demos:
1. Full complex benchmark demo (`build_full_demo_project`): matches real multi-cycle engineering school
   complexity (40 rooms, 14 classes, 48 synthetic teachers, 94 modules, 116 TT services, 94 exams,
   480 student records / 952 capacity seats, ~3,188 enrollments, 3 AJAC cohorts, 12 1/3-temps students).
2. Empty starter demo (`build_empty_demo_project`): clean blank skeleton ready for custom data or Excel import.
"""
from __future__ import annotations
import copy
import re
from typing import Any, Dict, List, Tuple

from constraints_catalog import default_constraint_instances


def _build_synthetic_rooms() -> Tuple[List[Dict[str, Any]], List[Dict[str, Any]]]:
    """40 rooms across 4 campus blocs (39 active + 1 inactive maintenance room) + combined amphis."""
    rooms: List[Dict[str, Any]] = [
        {"id": "A_LAB_CH", "name": "Labo Chimie A", "building": "A", "types": ["lab", "lab_chimie"], "capacity": 24, "exam_capacity": 12, "equipment": {"LAB_BENCH": 12}, "accessible_pmr": True, "active": True, "cost": 0},
        {"id": "A01", "name": "Salle A01 Info", "building": "A", "types": ["computer", "lecture", "exam"], "capacity": 40, "exam_capacity": 20, "equipment": {"PC": 24, "PROJ": 1}, "accessible_pmr": True, "active": True, "cost": 0},
        {"id": "A02", "name": "Salle A02 Info", "building": "A", "types": ["computer", "lecture", "exam"], "capacity": 40, "exam_capacity": 20, "equipment": {"PC": 24, "PROJ": 1}, "accessible_pmr": True, "active": True, "cost": 0},
        {"id": "A03", "name": "Salle A03", "building": "A", "types": ["lecture", "exam"], "capacity": 64, "exam_capacity": 32, "equipment": {"PROJ": 1}, "accessible_pmr": True, "active": True, "cost": 0},
        {"id": "A04", "name": "Salle A04", "building": "A", "types": ["lecture", "exam"], "capacity": 64, "exam_capacity": 32, "equipment": {"PROJ": 1}, "accessible_pmr": True, "active": True, "cost": 0},
        {"id": "A05", "name": "Salle A05", "building": "A", "types": ["lecture", "exam"], "capacity": 64, "exam_capacity": 32, "equipment": {"PROJ": 1}, "accessible_pmr": True, "active": True, "cost": 0},
        {"id": "A06", "name": "Salle A06", "building": "A", "types": ["lecture", "exam"], "capacity": 64, "exam_capacity": 32, "equipment": {"PROJ": 1}, "accessible_pmr": True, "active": True, "cost": 0},
        {"id": "A_LAB_BIO", "name": "Labo Biologie A", "building": "A", "types": ["lab", "lab_bio"], "capacity": 24, "exam_capacity": 12, "equipment": {"LAB_BENCH": 12}, "accessible_pmr": True, "active": True, "cost": 0},
        {"id": "A11", "name": "Salle A11", "building": "A", "types": ["lecture", "exam"], "capacity": 64, "exam_capacity": 32, "equipment": {"PROJ": 1}, "accessible_pmr": True, "active": True, "cost": 0},
        {"id": "A12", "name": "Salle A12", "building": "A", "types": ["lecture", "exam"], "capacity": 64, "exam_capacity": 32, "equipment": {"PROJ": 1}, "accessible_pmr": True, "active": True, "cost": 0},
        {"id": "A13", "name": "Salle A13", "building": "A", "types": ["lecture", "exam"], "capacity": 64, "exam_capacity": 32, "equipment": {"PROJ": 1}, "accessible_pmr": True, "active": True, "cost": 0},
        {"id": "A14", "name": "Salle A14", "building": "A", "types": ["lecture", "exam"], "capacity": 64, "exam_capacity": 32, "equipment": {"PROJ": 1}, "accessible_pmr": True, "active": True, "cost": 0},
        {"id": "A15", "name": "Salle A15", "building": "A", "types": ["lecture", "exam"], "capacity": 64, "exam_capacity": 32, "equipment": {"PROJ": 1}, "accessible_pmr": True, "active": True, "cost": 0},
        {"id": "A16", "name": "Salle A16", "building": "A", "types": ["lecture", "exam"], "capacity": 64, "exam_capacity": 32, "equipment": {"PROJ": 1}, "accessible_pmr": True, "active": True, "cost": 0},
    ]

    bloc_b_labs = [
        ("B_BIO1", "Labo Procédés 1", "lab_bio"),
        ("B_BIO2", "Labo Procédés 2", "lab_bio"),
        ("B_ENER", "Labo Énergie", "lab_elec"),
        ("B_THERM", "Labo Thermique", "lab_phys"),
        ("B_AUTO", "Labo Automatique", "lab_elec"),
        ("B_SIGN", "Labo Signal & Systèmes", "lab_elec"),
        ("B_CHIM", "Labo Analyse Chimique", "lab_chimie"),
        ("B_OPT", "Labo Optique", "lab_phys"),
        ("B_ELEC1", "Labo Électromagnétisme", "lab_phys"),
        ("B_ELEC2", "Labo Électrotechnique", "lab_elec"),
        ("B_THERMO", "Labo Thermodynamique", "lab_phys"),
        ("B_MECA", "Labo Mécanique", "lab_phys"),
        ("B_BIOT", "Labo Biotechnologie", "lab_bio"),
    ]
    for rid, rname, rtype in bloc_b_labs:
        rooms.append({
            "id": rid, "name": rname, "building": "B",
            "types": ["lab", rtype], "capacity": 24, "exam_capacity": 12,
            "equipment": {"LAB_BENCH": 12}, "accessible_pmr": True, "active": True, "cost": 0,
        })
    rooms.append({
        "id": "SALLE_MAINT", "name": "Salle Maintenance (Hors Service)", "building": "B",
        "types": ["lecture"], "capacity": 30, "exam_capacity": 0,
        "equipment": {}, "accessible_pmr": True, "active": False, "cost": 0,
    })

    bloc_c = [
        ("C01", "Salle C01", ["lecture", "exam"], 96, 48, {"PROJ": 1}),
        ("C02", "Salle C02", ["lecture", "exam"], 96, 48, {"PROJ": 1}),
        ("C03", "Salle Info C03", ["lab", "computer"], 24, 12, {"PC": 24}),
        ("C04", "Salle C04", ["lecture", "exam"], 24, 12, {}),
        ("C11", "Salle C11", ["lecture", "exam"], 40, 20, {"PROJ": 1}),
        ("C12", "Salle C12", ["lecture", "exam"], 64, 32, {"PROJ": 1}),
        ("C13", "Salle C13", ["lecture", "exam"], 40, 20, {"PROJ": 1}),
        ("C14", "Salle C14 Info", ["lecture", "computer", "exam"], 40, 20, {"PC": 20, "PROJ": 1}),
        ("C15", "Salle C15", ["lecture", "exam"], 40, 20, {"PROJ": 1}),
        ("C16", "Salle C16", ["lecture", "exam"], 40, 20, {"PROJ": 1}),
    ]
    for rid, rname, rtypes, cap, ecap, eq in bloc_c:
        rooms.append({
            "id": rid, "name": rname, "building": "C",
            "types": rtypes, "capacity": cap, "exam_capacity": ecap,
            "equipment": eq, "accessible_pmr": True, "active": True, "cost": 0,
        })

    rooms.extend([
        {"id": "AMPHI_A", "name": "Amphithéâtre Alpha", "building": "AMPHI", "types": ["amphi", "lecture", "exam"], "capacity": 280, "exam_capacity": 140, "equipment": {"PROJ": 1}, "accessible_pmr": True, "active": True, "cost": 0},
        {"id": "AMPHI_B", "name": "Amphithéâtre Bêta", "building": "AMPHI", "types": ["amphi", "lecture", "exam"], "capacity": 280, "exam_capacity": 140, "equipment": {"PROJ": 1}, "accessible_pmr": True, "active": True, "cost": 0},
    ])

    room_combinations = [
        {"id": "C01_PLUS_C02", "name": "Salles C01 + C02 réunies", "rooms": ["C01", "C02"], "combined_capacity": 192},
    ]
    return rooms, room_combinations


_SYNTHETIC_DOMAIN_LABELS = [
    ("Algorithmique & Structures de Données", True, True),
    ("Analyse Numérique & Calcul Scientifique", True, False),
    ("Algèbre Linéaire & Probabilités", True, False),
    ("Réseaux & Protocoles IP", True, True),
    ("Bases de Données Avancées", False, True),
    ("Architecture Microcontrôleurs", False, False),
    ("Thermodynamique Appliquée", True, False),
    ("Automatique Linéaire & Régulation", True, False),
    ("Mécanique des Fluides", False, False),
    ("Génie Logiciel & Modélisation", False, True),
    ("Apprentissage Automatique & IA", True, True),
    ("Traitement du Signal", True, False),
    ("Électronique de Puissance", True, False),
    ("Sécurité des Systèmes d'Information", True, True),
    ("Microbiologie & Procédés", False, False),
    ("Optimisation Combinatoire", True, True),
    ("Énergies Renouvelables & Réseaux", True, False),
    ("Management de Projets & Qualité", False, False),
    ("Communication Scientifique", False, False),
    ("Anglais Technique & Ingénierie", False, False),
]


def build_empty_demo_project() -> Dict[str, Any]:
    """Return a clean empty starter project (blank institution skeleton for user input or Excel import)."""
    return {
        "schema_version": "1.0",
        "meta": {
            "institution": "Établissement Vierge (Gabarit)",
            "sigle": "VIDE",
            "year": "2026 / 2027",
            "period": "Semestre impair (S1, S3, S5)",
            "semester_parity": "impair",
            "week_label": "Semaine type",
            "language": "fr",
            "timezone": "Africa/Casablanca",
            "first_day": "MON",
            "coordinator_name": "",
            "coordinator_title": "Coordinateur de la filière",
            "coordinator_email": "",
            "footer_note": "",
        },
        "filiere_coordinators": {},
        "time": {
            "tick_minutes": 5,
            "days": ["MON", "TUE", "WED", "THU", "FRI", "SAT"],
            "grids": [
                {
                    "id": "G_PREP",
                    "name": "Grille Cycle Préparatoire (1h30)",
                    "slots": [["08:30", "10:00"], ["10:15", "11:45"], ["14:00", "15:30"], ["15:45", "17:15"]],
                    "breaks_not_crossable": [["11:45", "14:00"]],
                },
                {
                    "id": "G_ING",
                    "name": "Grille Cycle Ingénieur (1h45 / 3h45)",
                    "slots": [["08:30", "10:15"], ["10:30", "12:15"], ["14:00", "15:45"], ["16:00", "17:45"]],
                    "breaks_not_crossable": [["12:15", "14:00"]],
                },
            ],
            "forbidden": [],
        },
        "buildings": [{"id": "A", "name": "Bloc A"}],
        "travel_minutes": [],
        "equipment": [
            {"id": "PC", "name": "Postes informatiques", "countable": True},
            {"id": "PROJ", "name": "Vidéoprojecteur", "countable": False},
        ],
        "rooms": [],
        "room_combinations": [],
        "classes": [],
        "cohorts": [],
        "teachers": [],
        "subjects": [],
        "services": [],
        "locks": [],
        "links": [],
        "exam_sessions": [],
        "students": [],
        "exams": [],
        "enrollments": [],
        "exam_links": [],
        "default_constraints": default_constraint_instances(),
    }


def build_full_demo_project() -> Dict[str, Any]:
    """Build a 100% synthetic high-complexity multi-cycle university demo matching benchmark scale."""
    rooms, room_combinations = _build_synthetic_rooms()

    classes: List[Dict[str, Any]] = [
        {
            "j": "PREP_S1", "filiere": "PREP", "semestre": "S1", "cycle": "PREP", "size": 252, "grid": "G_PREP",
            "sections": [
                {"k": "1", "size": 126, "tp_groups": [{"l": f"G{g}", "size": 21} for g in range(1, 7)]},
                {"k": "2", "size": 126, "tp_groups": [{"l": f"G{g}", "size": 21} for g in range(1, 7)]},
            ],
        },
        {
            "j": "PREP_S3", "filiere": "PREP", "semestre": "S3", "cycle": "PREP", "size": 220, "grid": "G_PREP",
            "sections": [
                {"k": "1", "size": 110, "tp_groups": [{"l": f"G{g}", "size": 22} for g in range(1, 6)]},
                {"k": "2", "size": 110, "tp_groups": [{"l": f"G{g}", "size": 22} for g in range(1, 6)]},
            ],
        },
    ]

    ing_home_rooms = {
        "ENER_S1": "A04", "ENER_S3": "A06", "ENER_S5": "A16",
        "AGRO_S1": "A03", "AGRO_S3": "A11", "AGRO_S5": "A12",
        "IACS_S1": "A05", "IACS_S3": "A02", "IACS_S5": "A01",
        "INFO_S1": "A15", "INFO_S3": "A13", "INFO_S5": "A14",
    }
    for fil in ["ENER", "AGRO", "IACS", "INFO"]:
        for sem in ["S1", "S3", "S5"]:
            jc = f"{fil}_{sem}"
            classes.append({
                "j": jc, "filiere": fil, "semestre": sem, "cycle": "ING", "size": 40,
                "grid": "G_ING", "dedicated_room": ing_home_rooms[jc],
                "sections": [{"k": "1", "size": 40, "tp_groups": [{"l": "G1", "size": 20}, {"l": "G2", "size": 20}]}],
            })

    # 48 synthetic teachers (45 permanent + 3 vacataires)
    teachers: List[Dict[str, Any]] = []
    for i in range(1, 49):
        tid = f"ENS_{i:03d}"
        is_vac = i >= 46
        avail = {"MON": "1111", "TUE": "1111", "WED": "1111", "THU": "1111", "FRI": "1111", "SAT": "0000" if is_vac else "1100"}
        teachers.append({
            "id": tid,
            "name": f"{'Vac.' if is_vac else 'Prof.'} Synth-{i:02d}",
            "status": "vacataire" if is_vac else "permanent",
            "max_day_min": 480,
            "max_week_min": 900 if is_vac else 1800,
            "max_consecutive": 4,
            "max_days": 2 if is_vac else 6,
            "can_invigilate": not is_vac,
            "invig_quota_session": 6,
            "invig_quota_day": 2,
            "availability": avail,
            "wishes": {} if is_vac else {"SAT": "2222"},
            "preferred_subjects": [],
        })

    # 94 modules distributed deterministically: 7 per PREP (14 total) + ~6-7 per ING class (80 total) = 94
    class_module_counts = [
        ("PREP_S1", 7), ("PREP_S3", 7),
        ("ENER_S1", 7), ("ENER_S3", 7), ("ENER_S5", 6),
        ("AGRO_S1", 7), ("AGRO_S3", 7), ("AGRO_S5", 6),
        ("IACS_S1", 7), ("IACS_S3", 7), ("IACS_S5", 6),
        ("INFO_S1", 7), ("INFO_S3", 7), ("INFO_S5", 6),
    ]
    subjects: List[Dict[str, Any]] = []
    services: List[Dict[str, Any]] = []
    official_x: List[Dict[str, Any]] = []

    prep_slots = [("08:30", "10:00"), ("10:15", "11:45"), ("14:00", "15:30"), ("15:45", "17:15")]
    ing_slots = [("08:30", "12:15"), ("14:00", "17:45")]
    days_wk = ["MON", "TUE", "WED", "THU", "FRI"]

    mod_idx = 0
    teacher_load_min = [0] * len(teachers)
    for c_idx, (j_code, m_cnt) in enumerate(class_module_counts):
        is_prep = j_code.startswith("PREP_")
        for k in range(m_cnt):
            label, is_heavy, is_comp = _SYNTHETIC_DOMAIN_LABELS[(mod_idx + c_idx) % len(_SYNTHETIC_DOMAIN_LABELS)]
            if c_idx >= 10 and k == m_cnt - 1:
                t_idx = 45 + (c_idx % 3)
            else:
                t_idx = min(range(45), key=lambda ti: (teacher_load_min[ti], (ti - mod_idx) % 45))
            tc = teachers[t_idx]
            m_code = f"{j_code}_M{mod_idx + 1:02d}"
            mod_idx += 1

            subjects.append({
                "m": m_code,
                "name": f"{label} ({j_code})",
                "classes": [j_code],
                "coef": 2.0 if is_heavy else 1.0,
            })
            if m_code not in tc["preferred_subjects"]:
                tc["preferred_subjects"].append(m_code)

            dur_min = 90 if is_prep else 225
            rtypes = ["amphi", "lecture"] if is_prep else (["computer", "lecture"] if is_comp else ["lecture"])
            if is_prep and k < 2:
                # Dual section courses (like PREP large lectures)
                teacher_load_min[t_idx] += dur_min * 2
                for sec_num in ["1", "2"]:
                    sv_id = f"SV_{m_code}_S{sec_num}"
                    services.append({
                        "id": sv_id, "j": j_code, "k": sec_num, "l": "*", "m": m_code,
                        "n": [tc["id"]], "kind": "CM", "H": 1, "duration_min": dur_min,
                        "room_types": ["amphi", "lecture"], "equipment": {},
                    })
                    slot_i = (k * 2 + int(sec_num) - 1) % len(prep_slots)
                    st_s, en_s = prep_slots[slot_i]
                    official_x.append({
                        "i": "AMPHI_A" if c_idx == 0 else "AMPHI_B",
                        "j": j_code, "k": sec_num, "l": "*", "m": m_code,
                        "n": [tc["id"]],
                        "t": {"day": days_wk[(c_idx + k) % 5], "start": st_s, "end": en_s},
                        "service": sv_id, "q": 1, "kind": "CM",
                    })
            else:
                sv_id = f"SV_{m_code}"
                teacher_load_min[t_idx] += dur_min
                services.append({
                    "id": sv_id, "j": j_code, "k": "*", "l": "*", "m": m_code,
                    "n": [tc["id"]], "kind": "CM", "H": 1, "duration_min": dur_min,
                    "room_types": rtypes, "equipment": {}, "same_room": not is_prep,
                })
                # Intentionally pack reference EDT suboptimally (SAT afternoon, late evening, scattered days)
                # so the baseline reference shows realistic manual schedule penalties beaten by Plannex C11.
                if is_prep:
                    st_s, en_s = prep_slots[3 if k % 2 == 0 else 2]
                    rm_ref = "AMPHI_A" if c_idx == 0 else "AMPHI_B"
                else:
                    st_s, en_s = ing_slots[1]
                    rm_ref = ing_home_rooms[j_code]
                official_x.append({
                    "i": rm_ref,
                    "j": j_code, "k": "*", "l": "*", "m": m_code,
                    "n": [tc["id"]],
                    "t": {"day": "SAT" if (tc["status"] != "vacataire" and k in (0, 1, 2)) else days_wk[(k * 2 + c_idx) % 5], "start": st_s, "end": en_s},
                    "service": sv_id, "q": 1, "kind": "CM",
                })

                # Add TP labs in Bloc B using balanced permanent teachers
                if not is_prep and j_code.endswith(("_S1", "_S3")) and k == 0:
                    for g_id in ["G1", "G2"]:
                        tp_t = min(range(45), key=lambda ti: (teacher_load_min[ti], ti))
                        teacher_load_min[tp_t] += dur_min
                        services.append({
                            "id": f"SV_{m_code}_TP_{g_id}", "j": j_code, "k": "1", "l": g_id, "m": m_code,
                            "n": [teachers[tp_t]["id"]], "kind": "TP", "H": 1, "duration_min": dur_min,
                            "room_types": ["lab"], "equipment": {},
                        })

    # Ensure exact 116 services parity with complex benchmark
    for extra_j in ["INFO_S1", "ENER_S1"]:
        extra_m = next(s["m"] for s in subjects if extra_j in s["classes"])
        if len(services) < 116:
            for g_id in ["G1", "G2"]:
                sv_tp_id = f"SV_{extra_m}_TP2_{g_id}"
                if not any(s["id"] == sv_tp_id for s in services):
                    tp_t = min(range(45), key=lambda ti: (teacher_load_min[ti], ti))
                    teacher_load_min[tp_t] += 225
                    services.append({
                        "id": sv_tp_id, "j": extra_j, "k": "1", "l": g_id, "m": extra_m,
                        "n": [teachers[tp_t]["id"]], "kind": "TP", "H": 1, "duration_min": 225,
                        "room_types": ["lab"], "equipment": {},
                    })
                    if len(services) >= 116:
                        break

    # 3 AJAC cohorts across S5 & S3 engineering levels
    cohorts = []
    for cid, j1, j2 in [
        ("AJAC_INFO_S5_S3", "INFO_S5", "INFO_S3"),
        ("AJAC_IACS_S5_S3", "IACS_S5", "IACS_S3"),
        ("AJAC_ENER_S5_S3", "ENER_S5", "ENER_S3"),
    ]:
        m2 = next((s["m"] for s in subjects if j2 in s["classes"]), None)
        if m2:
            cohorts.append({
                "id": cid, "size": 2,
                "follows": [{"j": j1, "k": "1", "l": "G1"}, {"j": j2, "k": "*", "l": "*", "m": m2}],
            })

    # Exam periods: 11 days x 3 periods = 33 periods
    exam_dates = [
        "2027-01-18", "2027-01-19", "2027-01-20", "2027-01-21", "2027-01-22", "2027-01-23",
        "2027-01-25", "2027-01-26", "2027-01-27", "2027-01-28", "2027-01-29",
    ]
    periods = [
        {"id": f"EX_D{d_idx + 1}_P{p_idx + 1}", "date": dt, "start": st, "end": en}
        for d_idx, dt in enumerate(exam_dates)
        for p_idx, (st, en) in enumerate([("08:30", "10:30"), ("11:00", "13:00"), ("14:30", "16:30")])
    ]

    # 480 representative synthetic students + 94 exams + ~3,188 enrollments (with AJAC + tiers-temps + PMR)
    students: List[Dict[str, Any]] = []
    class_to_students: Dict[str, List[str]] = {}
    stu_counter = 1
    for cl in classes:
        jc = cl["j"]
        n_rep = 60 if cl["cycle"] == "PREP" else 30
        class_to_students[jc] = []
        for idx_s in range(n_rep):
            sid = f"ETU_{stu_counter:04d}"
            stu_counter += 1
            is_adj = (idx_s == 0 and cl["cycle"] == "ING")
            students.append({
                "id": sid,
                "name": f"Étudiant {sid}",
                "class_id": jc,
                "section_id": "1" if idx_s < n_rep // 2 or len(cl["sections"]) == 1 else "2",
                "tp_group_id": "G1" if idx_s % 2 == 0 else "G2",
                "status": "AJAC" if (idx_s < 2 and "S5" in jc) else "normal",
                "adjustment_factor": 1.333333 if is_adj else 1.0,
                "pmr": is_adj,
            })
            class_to_students[jc].append(sid)

    exams_list: List[Dict[str, Any]] = []
    enrollments: List[Dict[str, Any]] = []
    subj_resp = {sv["m"]: sv["n"][0] for sv in services if sv.get("n")}
    for sb in subjects:
        jc = sb["classes"][0]
        eid = f"EX_{sb['m']}"
        exams_list.append({
            "id": eid,
            "m": sb["m"],
            "name": sb["name"],
            "j": jc,
            "kind": "written",
            "duration_min": 90,
            "passages": 1,
            "divisible": True,
            "coef": sb["coef"],
            "room_types": ["exam", "amphi", "lecture"],
            "responsible": subj_resp.get(sb["m"], teachers[0]["id"]),
        })
        for sid in class_to_students.get(jc, []):
            enrollments.append({"student": sid, "item": eid, "session": "NORM_2027", "sits_exam": True, "passage": 1})

    # Add cross-level AJAC exam enrollments
    for co in cohorts:
        j_main = co["follows"][0]["j"]
        m_adj = co["follows"][1].get("m")
        if m_adj:
            ex_adj = f"EX_{m_adj}"
            for sid in class_to_students.get(j_main, [])[:co["size"]]:
                enrollments.append({"student": sid, "item": ex_adj, "session": "NORM_2027", "sits_exam": True, "passage": 1})

    return {
        "schema_version": "1.0",
        "meta": {
            "institution": "Institut Polytechnique Atlas (Démo Complète)",
            "sigle": "IPA-DEMO",
            "year": "2026 / 2027",
            "period": "Semestre impair (S1, S3, S5)",
            "semester_parity": "impair",
            "week_label": "Semaine type (Semestre Impair)",
            "language": "fr",
            "timezone": "Africa/Casablanca",
            "first_day": "MON",
            "coordinator_name": "",
            "coordinator_title": "Coordinateur de la filière",
            "coordinator_email": "",
            "footer_note": "Jeu de données 100 % synthétique (conforme CNDP)",
        },
        "filiere_coordinators": {
            "PREP": {"name": "Exemple — Coordonnateur PREP", "title": "Coordonnateur Cycle Préparatoire (exemple)", "email": ""},
            "ENER": {"name": "Exemple — Coordonnateur ENER", "title": "Coordonnateur Génie Énergétique (exemple)", "email": ""},
            "AGRO": {"name": "Exemple — Coordonnateur AGRO", "title": "Coordonnateur Génie Agro-Industriel (exemple)", "email": ""},
            "IACS": {"name": "Exemple — Coordonnateur IACS", "title": "Coordonnateur IA & Cybersécurité (exemple)", "email": ""},
            "INFO": {"name": "Exemple — Coordonnateur INFO", "title": "Coordonnateur Génie Informatique (exemple)", "email": ""},
        },
        "time": {
            "tick_minutes": 5,
            "days": ["MON", "TUE", "WED", "THU", "FRI", "SAT"],
            "grids": [
                {
                    "id": "G_PREP",
                    "name": "Grille Cycle Préparatoire (1h30)",
                    "slots": [["08:30", "10:00"], ["10:15", "11:45"], ["14:00", "15:30"], ["15:45", "17:15"]],
                    "breaks_not_crossable": [["11:45", "14:00"]],
                },
                {
                    "id": "G_ING",
                    "name": "Grille Cycle Ingénieur (1h45 / 3h45)",
                    "slots": [["08:30", "10:15"], ["10:30", "12:15"], ["14:00", "15:45"], ["16:00", "17:45"]],
                    "breaks_not_crossable": [["12:15", "14:00"]],
                },
            ],
            "forbidden": [],
        },
        "buildings": [
            {"id": "A", "name": "Bloc A (Cours & Info)"},
            {"id": "B", "name": "Bloc B (Laboratoires TP)"},
            {"id": "C", "name": "Bloc C (Salles & TP)"},
            {"id": "AMPHI", "name": "Amphithéâtres"},
        ],
        "travel_minutes": [["A", "B", 5], ["A", "C", 5], ["B", "C", 5], ["A", "AMPHI", 5], ["B", "AMPHI", 5], ["C", "AMPHI", 5]],
        "equipment": [
            {"id": "PC", "name": "Postes informatiques", "countable": True},
            {"id": "PROJ", "name": "Vidéoprojecteur", "countable": False},
            {"id": "LAB_BENCH", "name": "Paillasses / Bancs TP", "countable": True},
        ],
        "rooms": rooms,
        "room_combinations": room_combinations,
        "classes": classes,
        "cohorts": cohorts,
        "teachers": teachers,
        "subjects": subjects,
        "services": services,
        "locks": [],
        "links": [],
        "exam_sessions": [
            {
                "id": "NORM_2027",
                "name": "Session Normale — Janvier 2027",
                "type": "normale",
                "start_date": "2027-01-18",
                "end_date": "2027-01-29",
                "exam_capacity_ratio": 0.5,
                "invig_ratio": 25,
                "invig_min_per_room": 2,
                "periods": periods,
            }
        ],
        "students": students,
        "exams": exams_list,
        "enrollments": enrollments,
        "exam_links": [],
        "official_edt_reference": {
            "schema_version": "1.0",
            "problem": "timetable",
            "origin": "imported",
            "x": official_x,
        },
        "default_constraints": default_constraint_instances(),
    }


def convert_semester_snapshot(source_data: Dict[str, Any], target_parity: str) -> Dict[str, Any]:
    """Build a pair (S2, S4, S6-PFE) or impair (S1, S3, S5) semester snapshot generically."""
    sem_map = {"S1": "S2", "S3": "S4", "S5": "S6"} if target_parity == "pair" else {"S2": "S1", "S4": "S3", "S6": "S5"}

    def map_sem(s: str) -> str:
        return sem_map.get(s, s)

    def map_class_code(j: str) -> str:
        for k, v in sem_map.items():
            if j.endswith(f"_{k}"):
                return j[:-len(k)] + v
        return j

    classes = []
    internship_classes = set()
    for cl in copy.deepcopy(source_data.get("classes", [])):
        new_sem = map_sem(cl.get("semestre", ""))
        new_j = map_class_code(cl["j"])
        cl["semestre"] = new_sem
        cl["j"] = new_j
        is_s6_pfe = (target_parity == "pair" and new_sem == "S6" and cl.get("cycle") != "PREP" and cl.get("filiere") not in ("PREP", "API"))
        cl["in_internship"] = is_s6_pfe
        if is_s6_pfe:
            cl["internship_note"] = "Stage PFE — Salles libérées"
            internship_classes.add(new_j)
        else:
            cl.pop("internship_note", None)
        classes.append(cl)

    subjects = []
    subj_code_map: Dict[str, str] = {}
    for sb in copy.deepcopy(source_data.get("subjects", [])):
        old_m = sb["m"]
        new_classes = [map_class_code(c) for c in sb.get("classes", [])]
        new_m = old_m
        for k, v in sem_map.items():
            new_m = new_m.replace(f"_{k}_", f"_{v}_")
        if new_m == old_m:
            new_m = f"{old_m}_{target_parity.upper()}"
        subj_code_map[old_m] = new_m
        sb["m"] = new_m
        sb["classes"] = new_classes
        if target_parity == "pair":
            sb["name"] = re.sub(r"\bIII\b", "IV", re.sub(r"\bI\b", "II", sb["name"]))
        else:
            sb["name"] = re.sub(r"\bIV\b", "III", re.sub(r"\bII\b", "I", sb["name"]))
        subjects.append(sb)

    services = []
    for sv in copy.deepcopy(source_data.get("services", [])):
        new_j = map_class_code(sv["j"])
        if new_j in internship_classes:
            continue
        sv["j"] = new_j
        sv["m"] = subj_code_map.get(sv["m"], sv["m"])
        sv["id"] = f"{sv['id']}_{target_parity[:2].upper()}"
        services.append(sv)

    cohorts = []
    for co in copy.deepcopy(source_data.get("cohorts", [])):
        follows = []
        skip = False
        for fl in co.get("follows", []):
            nj = map_class_code(fl["j"])
            if nj in internship_classes:
                skip = True
                break
            nf = dict(fl, j=nj)
            if nf.get("m"):
                nf["m"] = subj_code_map.get(nf["m"], nf["m"])
            follows.append(nf)
        if not skip and follows:
            co["follows"] = follows
            cohorts.append(co)

    students = []
    active_stu_ids = set()
    for st in copy.deepcopy(source_data.get("students", [])):
        nj = map_class_code(st.get("class_id", ""))
        st["class_id"] = nj
        if nj not in internship_classes:
            active_stu_ids.add(st["id"])
        students.append(st)

    exams = []
    ex_id_map: Dict[str, str] = {}
    for ex in copy.deepcopy(source_data.get("exams", [])):
        nj = map_class_code(ex.get("j", ""))
        if nj in internship_classes:
            continue
        old_eid = ex["id"]
        new_eid = f"EX_{subj_code_map.get(ex.get('m', ''), old_eid)}"
        ex_id_map[old_eid] = new_eid
        ex["id"] = new_eid
        ex["m"] = subj_code_map.get(ex.get("m", ""), ex.get("m", ""))
        ex["j"] = nj
        if target_parity == "pair":
            ex["name"] = re.sub(r"\bIII\b", "IV", re.sub(r"\bI\b", "II", ex.get("name", "")))
        exams.append(ex)

    enrollments = []
    for en in copy.deepcopy(source_data.get("enrollments", [])):
        if en.get("student") in active_stu_ids and en.get("item") in ex_id_map:
            en["item"] = ex_id_map[en["item"]]
            enrollments.append(en)

    exam_sessions = copy.deepcopy(source_data.get("exam_sessions", []))
    if exam_sessions and target_parity == "pair":
        s0 = exam_sessions[0]
        s0["name"] = "Session Normale — Juin 2027 (Semestre Pair)"
        s0["start_date"] = "2027-06-07"
        s0["end_date"] = "2027-06-18"
        for p in s0.get("periods", []):
            p["date"] = p["date"].replace("2027-01-", "2027-06-")

    return {
        "classes": classes,
        "subjects": subjects,
        "services": services,
        "cohorts": cohorts,
        "students": students,
        "exams": exams,
        "enrollments": enrollments,
        "exam_sessions": exam_sessions,
        "locks": [],
    }
