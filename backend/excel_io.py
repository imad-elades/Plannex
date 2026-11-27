from __future__ import annotations
import io
from typing import Any, Dict, List, Optional, Tuple
import openpyxl
from openpyxl.styles import Font, PatternFill

_DAY_ALIASES: Dict[str, str] = {
    "MON": "MON", "MO": "MON", "LUN": "MON", "LUNDI": "MON",
    "TUE": "TUE", "TU": "TUE", "MAR": "TUE", "MARDI": "TUE",
    "WED": "WED", "WE": "WED", "MER": "WED", "MERCREDI": "WED",
    "THU": "THU", "TH": "THU", "JEU": "THU", "JEUDI": "THU",
    "FRI": "FRI", "FR": "FRI", "VEN": "FRI", "VENDREDI": "FRI",
    "SAT": "SAT", "SA": "SAT", "SAM": "SAT", "SAMEDI": "SAT",
    "SUN": "SUN", "SU": "SUN", "DIM": "SUN", "DIMANCHE": "SUN",
}


def generate_import_template_bytes() -> bytes:
    """Generate §14.4 modele_import.xlsx with all entity sheets, Lisez-moi, and [EXEMPLE] sample markers."""
    wb = openpyxl.Workbook()
    header_fill = PatternFill("solid", fgColor="2F6FEB")
    header_font = Font(bold=True, color="FFFFFF")

    ws_readme = wb.active
    ws_readme.title = "Lisez-moi"
    ws_readme.append(["Modèle d'import complet — Plannex (EDT & Examens)"])
    ws_readme.append(["Instructions", "Remplissez chaque onglet sans modifier la ligne d'en-tête. Les colonnes marquées * sont obligatoires."])
    ws_readme.append(["Onglets supportés", "Grilles, Salles, Formations, Cohortes, Modules, Enseignants, Disponibilités, Services, Étudiants, Épreuves, Inscriptions, Périodes_Examens"])
    ws_readme.append(["Lignes [EXEMPLE]", "Chaque onglet contient une ligne pré-remplie marquée [EXEMPLE] dans la dernière colonne : elle est ignorée à l'import pour ne pas polluer vos données. Effacez '[EXEMPLE]' si vous souhaitez importer cette ligne."])
    ws_readme.append(["Jours acceptés", "MON, TUE, WED, THU, FRI, SAT (ou Lundi, Mardi, Mercredi, Jeudi, Vendredi, Samedi)."])
    ws_readme.append(["Mode d'import", "Ajout/Fusion (préserve les équipements, quotas et préférences existants) ou Remplacement total."])

    sheets = [
        ("Grilles", ["id*", "name", "slots (HH:MM-HH:MM virgules)*", "breaks (HH:MM-HH:MM)", "statut_ligne"],
         ["G_DEFAULT", "Grille standard 1h45", "08:30-10:15,10:30-12:15,14:00-15:45,16:00-17:45", "12:15-14:00", "[EXEMPLE]"]),
        ("Salles", ["id*", "name", "building*", "types (virgules)*", "capacity*", "exam_capacity", "accessible_pmr", "statut_ligne"],
         ["A14", "Salle A14", "A", "lecture,exam", 64, 32, "oui", "[EXEMPLE]"]),
        ("Formations", ["j (code classe)*", "filiere*", "semestre*", "size*", "grid*", "sections (nb)", "tp_groups_per_sec", "statut_ligne"],
         ["INFO_S5", "INFO", "S5", 40, "G_DEFAULT", 1, 2, "[EXEMPLE]"]),
        ("Cohortes", ["id*", "size*", "follows (j:k:l:m séparés par ;)", "statut_ligne"],
         ["AJAC_1", 3, "INFO_S5:1:G1;INFO_S3:*:*:INFO_S3_M1", "[EXEMPLE]"]),
        ("Modules", ["m (code)*", "name*", "classes (virgules)*", "coef", "statut_ligne"],
         ["INFO_S5_OPT", "Optimisation Combinatoire", "INFO_S5", 2, "[EXEMPLE]"]),
        ("Enseignants", ["id*", "name*", "status", "max_day_min", "max_week_min", "max_days", "can_invigilate", "statut_ligne"],
         [["P_EXEMPLE_1", "Prof. Exemple 1", "permanent", 360, 1080, 6, "oui", "[EXEMPLE]"],
          ["P_EXEMPLE_2", "Prof. Exemple 2", "permanent", 360, 1080, 6, "oui", "[EXEMPLE]"]]),
        ("Disponibilités", ["teacher_id*", "day (MON..SAT)*", "availability (ex: 1111 ou 1100)*", "wishes (ex: 0022)", "statut_ligne"],
         ["P_EXEMPLE_1", "SAT", "0000", "", "[EXEMPLE]"]),
        ("Services", ["id*", "j*", "k", "l", "m*", "n (profs virgules)*", "kind", "H*", "duration_min*", "room_types", "statut_ligne"],
         ["SV_OPT", "INFO_S5", "*", "*", "INFO_S5_OPT", "P_EXEMPLE_1", "CM", 1, 105, "lecture", "[EXEMPLE]"]),
        ("Étudiants", ["id*", "name*", "class_id*", "section_id", "tp_group_id", "status", "adjustment_factor", "pmr", "statut_ligne"],
         ["ETU_0001", "Étudiant 1", "INFO_S5", "1", "G1", "normal", 1.0, "non", "[EXEMPLE]"]),
        ("Épreuves", ["id*", "m*", "j*", "kind", "duration_min*", "passages", "divisible", "coef", "responsible", "statut_ligne"],
         ["EX_INFO_S5_OPT", "INFO_S5_OPT", "INFO_S5", "written", 90, 1, "oui", 2, "P_EXEMPLE_1", "[EXEMPLE]"]),
        ("Inscriptions", ["student*", "item (epreuve)*", "session*", "sits_exam", "passage", "statut_ligne"],
         ["ETU_0001", "EX_INFO_S5_OPT", "NORM_2027", "oui", 1, "[EXEMPLE]"]),
        ("Périodes_Examens", ["id*", "date (YYYY-MM-DD)*", "start (HH:MM)*", "end (HH:MM)*", "statut_ligne"],
         ["EX_D1_P1", "2027-01-18", "08:30", "10:30", "[EXEMPLE]"]),
    ]

    for title, headers, sample in sheets:
        ws = wb.create_sheet(title)
        ws.append(headers)
        for col_idx in range(1, len(headers) + 1):
            cell = ws.cell(1, col_idx)
            cell.fill = header_fill
            cell.font = header_font
            ws.column_dimensions[openpyxl.utils.get_column_letter(col_idx)].width = 24
        if sample and isinstance(sample[0], list):
            for row_s in sample:
                ws.append(row_s)
        else:
            ws.append(sample)
        ws.freeze_panes = "A2"

    buf = io.BytesIO()
    wb.save(buf)
    return buf.getvalue()


def _col(row: List[Any], idx: int) -> Any:
    return row[idx] if idx < len(row) else None


def _nonempty(v: Any) -> bool:
    return v is not None and str(v).strip() != ""


def _is_sample_row(row: List[Any]) -> bool:
    for v in row:
        if v is not None and str(v).strip().upper().startswith("[EXEMPLE]"):
            return True
    return False


def _as_bool(v: Any, default: bool = True) -> bool:
    if not _nonempty(v):
        return default
    if isinstance(v, bool):
        return v
    s = str(v).strip().lower()
    if s in ("oui", "yes", "true", "1", "vrai"):
        return True
    if s in ("non", "no", "false", "0", "faux"):
        return False
    return default


def _safe_int(val: Any, default: int, sheet: str, row_idx: int, col_name: str, report: List[Dict[str, Any]]) -> Optional[int]:
    if not _nonempty(val):
        return default
    try:
        return int(float(str(val).strip()))
    except (ValueError, TypeError):
        report.append({"sheet": sheet, "row": row_idx, "level": "error", "message": f"Feuille '{sheet}', ligne {row_idx} — {col_name} invalide : '{val}' (entier attendu)"})
        return None


def _safe_float(val: Any, default: float, sheet: str, row_idx: int, col_name: str, report: List[Dict[str, Any]]) -> Optional[float]:
    if not _nonempty(val):
        return default
    try:
        return float(str(val).strip().replace(",", "."))
    except (ValueError, TypeError):
        report.append({"sheet": sheet, "row": row_idx, "level": "error", "message": f"Feuille '{sheet}', ligne {row_idx} — {col_name} invalide : '{val}' (nombre attendu)"})
        return None


def import_excel_bytes(raw: bytes, project_data: Dict[str, Any], replace: bool = False) -> Tuple[Dict[str, Any], List[Dict[str, Any]]]:
    """Import ALL entity sheets from an Excel workbook matching modele_import.xlsx."""
    wb = openpyxl.load_workbook(io.BytesIO(raw), data_only=True)
    report: List[Dict[str, Any]] = []

    def rows_of(sheet_name: str) -> List[Tuple[int, List[Any]]]:
        if sheet_name not in wb.sheetnames:
            return []
        ws = wb[sheet_name]
        out: List[Tuple[int, List[Any]]] = []
        for r in range(2, ws.max_row + 1):
            vals = [ws.cell(r, c).value for c in range(1, ws.max_column + 1)]
            if any(_nonempty(v) for v in vals):
                if _is_sample_row(vals):
                    report.append({
                        "sheet": sheet_name, "row": r, "level": "info",
                        "message": f"Feuille '{sheet_name}', ligne {r} : ligne modèle [EXEMPLE] ignorée.",
                    })
                else:
                    out.append((r, vals))
        return out

    # 1. Grilles
    has_grilles = "Grilles" in wb.sheetnames
    g_rows = rows_of("Grilles")
    if has_grilles and (g_rows or replace):
        project_data.setdefault("time", {"tick_minutes": 5, "days": ["MON", "TUE", "WED", "THU", "FRI", "SAT"], "grids": [], "forbidden": []})
        if replace:
            project_data["time"]["grids"] = []
        existing = {g["id"]: dict(g) for g in project_data["time"].get("grids", [])}
        cnt = 0
        for idx, row in g_rows:
            gid = str(_col(row, 0) or "").strip()
            if not gid:
                report.append({"sheet": "Grilles", "row": idx, "level": "error", "message": f"Feuille 'Grilles', ligne {idx} : id manquant"})
                continue
            prev = existing.get(gid, {})
            slots = []
            for part in str(_col(row, 2) or "").split(","):
                if "-" in part:
                    a, b = part.strip().split("-", 1)
                    slots.append([a.strip(), b.strip()])
            breaks = []
            for part in str(_col(row, 3) or "").split(","):
                if "-" in part:
                    a, b = part.strip().split("-", 1)
                    breaks.append([a.strip(), b.strip()])
            existing[gid] = {
                **prev,
                "id": gid,
                "name": str(_col(row, 1)).strip() if _nonempty(_col(row, 1)) else prev.get("name", gid),
                "slots": slots if slots else prev.get("slots", []),
                "breaks_not_crossable": breaks if _nonempty(_col(row, 3)) else prev.get("breaks_not_crossable", []),
            }
            cnt += 1
        project_data["time"]["grids"] = list(existing.values())
        report.append({"sheet": "Grilles", "row": 0, "level": "info", "message": f"{cnt} grille(s) importée(s)"})

    # 2. Salles (+ auto-add missing buildings)
    has_rooms = "Salles" in wb.sheetnames
    r_rows = rows_of("Salles")
    if has_rooms and (r_rows or replace):
        if replace:
            project_data["rooms"] = []
            project_data["buildings"] = []
        existing = {r["id"]: dict(r) for r in project_data.get("rooms", [])}
        bldgs = {b["id"]: b for b in project_data.get("buildings", [])}
        cnt = 0
        for idx, row in r_rows:
            rid = str(_col(row, 0) or "").strip()
            if not rid:
                report.append({"sheet": "Salles", "row": idx, "level": "error", "message": f"Feuille 'Salles', ligne {idx} : id manquant"})
                continue
            prev = existing.get(rid, {})
            bid = str(_col(row, 2)).strip() if _nonempty(_col(row, 2)) else prev.get("building", "A")
            if bid not in bldgs:
                bldgs[bid] = {"id": bid, "name": f"Bloc {bid}"}
            cap_def = prev.get("capacity", 40)
            cap = _safe_int(_col(row, 4), cap_def, "Salles", idx, "capacité", report)
            ecap_def = prev.get("exam_capacity", (cap // 2) if cap is not None else 20)
            ecap = _safe_int(_col(row, 5), ecap_def, "Salles", idx, "capacité_examen", report)
            if cap is None or ecap is None or cap <= 0 or ecap < 0:
                if cap is not None and cap <= 0:
                    report.append({"sheet": "Salles", "row": idx, "level": "error", "message": f"Feuille 'Salles', ligne {idx} : capacité négative ou nulle ({cap})"})
                continue
            types_val = [x.strip() for x in str(_col(row, 3) or "").split(",") if x.strip()]
            existing[rid] = {
                **prev,
                "id": rid,
                "name": str(_col(row, 1)).strip() if _nonempty(_col(row, 1)) else prev.get("name", rid),
                "building": bid,
                "types": types_val if types_val else prev.get("types", ["lecture"]),
                "capacity": cap,
                "exam_capacity": ecap,
                "equipment": prev.get("equipment", {}),
                "accessible_pmr": _as_bool(_col(row, 6), prev.get("accessible_pmr", True)),
                "active": prev.get("active", True),
                "cost": prev.get("cost", 0),
            }
            cnt += 1
        project_data["buildings"] = list(bldgs.values())
        project_data["rooms"] = list(existing.values())
        report.append({"sheet": "Salles", "row": 0, "level": "info", "message": f"{cnt} salle(s) importée(s)"})

    # 3. Formations
    has_classes = "Formations" in wb.sheetnames
    f_rows = rows_of("Formations")
    if has_classes and (f_rows or replace):
        if replace:
            project_data["classes"] = []
        existing = {c["j"]: dict(c) for c in project_data.get("classes", [])}
        default_grid = (project_data.get("time", {}).get("grids") or [{"id": "G_DEFAULT"}])[0]["id"]
        cnt = 0
        for idx, row in f_rows:
            cj = str(_col(row, 0) or "").strip()
            if not cj:
                report.append({"sheet": "Formations", "row": idx, "level": "error", "message": f"Feuille 'Formations', ligne {idx} : code classe j manquant"})
                continue
            prev = existing.get(cj, {})
            fil = str(_col(row, 1)).strip() if _nonempty(_col(row, 1)) else prev.get("filiere", cj.split("_")[0])
            sem = str(_col(row, 2)).strip() if _nonempty(_col(row, 2)) else prev.get("semestre", "S1")
            size = _safe_int(_col(row, 3), prev.get("size", 40), "Formations", idx, "effectif", report)
            grid = str(_col(row, 4)).strip() if _nonempty(_col(row, 4)) else prev.get("grid", default_grid)
            n_sec_raw = _safe_int(_col(row, 5), len(prev.get("sections", [])) or 1, "Formations", idx, "sections", report)
            n_tp_raw = _safe_int(_col(row, 6), 0, "Formations", idx, "tp_groups", report)
            if size is None or n_sec_raw is None or n_tp_raw is None:
                continue
            n_sec = max(1, n_sec_raw)
            n_tp = max(0, n_tp_raw)
            if _nonempty(_col(row, 5)) or _nonempty(_col(row, 6)) or not prev.get("sections"):
                base_sec = max(1, size // n_sec)
                rem_sec = max(0, size - base_sec * n_sec)
                sections = []
                for s in range(1, n_sec + 1):
                    sec_sz = base_sec + (1 if s <= rem_sec else 0)
                    tps = []
                    if n_tp > 0:
                        base_tp = max(1, sec_sz // n_tp)
                        rem_tp = max(0, sec_sz - base_tp * n_tp)
                        tps = [{"l": f"G{g}", "size": base_tp + (1 if g <= rem_tp else 0)} for g in range(1, n_tp + 1)]
                    sections.append({"k": str(s), "size": sec_sz, "tp_groups": tps})
            else:
                sections = prev["sections"]
            existing[cj] = {**prev, "j": cj, "filiere": fil, "semestre": sem, "size": size, "grid": grid, "sections": sections}
            cnt += 1
        project_data["classes"] = list(existing.values())
        report.append({"sheet": "Formations", "row": 0, "level": "info", "message": f"{cnt} classe(s) importée(s)"})

    # 4. Cohortes
    has_coh = "Cohortes" in wb.sheetnames
    co_rows = rows_of("Cohortes")
    if has_coh and (co_rows or replace):
        if replace:
            project_data["cohorts"] = []
        existing = {c["id"]: dict(c) for c in project_data.get("cohorts", [])}
        cnt = 0
        for idx, row in co_rows:
            cid = str(_col(row, 0) or "").strip()
            if not cid:
                report.append({"sheet": "Cohortes", "row": idx, "level": "error", "message": f"Feuille 'Cohortes', ligne {idx} : id manquant"})
                continue
            prev = existing.get(cid, {})
            sz = _safe_int(_col(row, 1), prev.get("size", 1), "Cohortes", idx, "size", report)
            if sz is None:
                continue
            follows = []
            for part in str(_col(row, 2) or "").split(";"):
                segs = [x.strip() for x in part.strip().split(":")]
                if not segs or not segs[0]:
                    continue
                fl: Dict[str, Any] = {"j": segs[0], "k": segs[1] if len(segs) > 1 else "*", "l": segs[2] if len(segs) > 2 else "*"}
                if len(segs) > 3 and segs[3]:
                    fl["m"] = segs[3]
                follows.append(fl)
            existing[cid] = {**prev, "id": cid, "size": sz, "follows": follows if _nonempty(_col(row, 2)) else prev.get("follows", [])}
            cnt += 1
        project_data["cohorts"] = list(existing.values())
        report.append({"sheet": "Cohortes", "row": 0, "level": "info", "message": f"{cnt} cohorte(s) importée(s)"})

    # 5. Modules
    has_mod = "Modules" in wb.sheetnames
    m_rows = rows_of("Modules")
    if has_mod and (m_rows or replace):
        if replace:
            project_data["subjects"] = []
        existing = {s["m"]: dict(s) for s in project_data.get("subjects", [])}
        cnt = 0
        for idx, row in m_rows:
            mc = str(_col(row, 0) or "").strip()
            if not mc:
                report.append({"sheet": "Modules", "row": idx, "level": "error", "message": f"Feuille 'Modules', ligne {idx} : code module m manquant"})
                continue
            prev = existing.get(mc, {})
            coef = _safe_float(_col(row, 3), prev.get("coef", 1.0), "Modules", idx, "coef", report)
            if coef is None:
                continue
            cls_val = [x.strip() for x in str(_col(row, 2) or "").split(",") if x.strip()]
            existing[mc] = {
                **prev,
                "m": mc,
                "name": str(_col(row, 1)).strip() if _nonempty(_col(row, 1)) else prev.get("name", mc),
                "classes": cls_val if _nonempty(_col(row, 2)) else prev.get("classes", []),
                "coef": coef,
            }
            cnt += 1
        project_data["subjects"] = list(existing.values())
        report.append({"sheet": "Modules", "row": 0, "level": "info", "message": f"{cnt} module(s) importé(s)"})

    # 6. Enseignants
    has_teach = "Enseignants" in wb.sheetnames
    t_rows = rows_of("Enseignants")
    if has_teach and (t_rows or replace):
        if replace:
            project_data["teachers"] = []
        existing = {t["id"]: dict(t) for t in project_data.get("teachers", [])}
        cnt = 0
        for idx, row in t_rows:
            tid = str(_col(row, 0) or "").strip()
            if not tid:
                report.append({"sheet": "Enseignants", "row": idx, "level": "error", "message": f"Feuille 'Enseignants', ligne {idx} : id manquant"})
                continue
            prev = existing.get(tid, {})
            status = str(_col(row, 2)).strip() if _nonempty(_col(row, 2)) else prev.get("status", "permanent")
            max_day = _safe_int(_col(row, 3), prev.get("max_day_min", 360), "Enseignants", idx, "max_day_min", report)
            max_week = _safe_int(_col(row, 4), prev.get("max_week_min", 1080), "Enseignants", idx, "max_week_min", report)
            max_days = _safe_int(_col(row, 5), prev.get("max_days", 2 if status == "vacataire" else 6), "Enseignants", idx, "max_days", report)
            if max_day is None or max_week is None or max_days is None:
                continue
            default_avail = {"MON": "1111", "TUE": "1111", "WED": "1111", "THU": "1111", "FRI": "1111", "SAT": "1111"}
            existing[tid] = {
                **prev,
                "id": tid,
                "name": str(_col(row, 1)).strip() if _nonempty(_col(row, 1)) else prev.get("name", tid),
                "status": status,
                "max_day_min": max_day,
                "max_week_min": max_week,
                "max_consecutive": prev.get("max_consecutive", 3),
                "max_days": max_days,
                "can_invigilate": _as_bool(_col(row, 6), prev.get("can_invigilate", True)),
                "invig_quota_session": prev.get("invig_quota_session", 8),
                "invig_quota_day": prev.get("invig_quota_day", 2),
                "availability": prev.get("availability", default_avail),
                "wishes": prev.get("wishes", {}),
            }
            cnt += 1
        project_data["teachers"] = list(existing.values())
        report.append({"sheet": "Enseignants", "row": 0, "level": "info", "message": f"{cnt} enseignant(s) importé(s)"})

    # 7. Disponibilités
    has_disp = "Disponibilités" in wb.sheetnames
    d_rows = rows_of("Disponibilités")
    if has_disp and d_rows:
        tmap = {t["id"]: t for t in project_data.get("teachers", [])}
        cnt = 0
        for idx, row in d_rows:
            tid = str(_col(row, 0) or "").strip()
            raw_day = str(_col(row, 1) or "").strip().upper()
            day = _DAY_ALIASES.get(raw_day, "")
            av = str(_col(row, 2) or "").strip()
            ws = str(_col(row, 3) or "").strip() if _nonempty(_col(row, 3)) else ""
            if not day:
                report.append({
                    "sheet": "Disponibilités", "row": idx, "level": "error",
                    "message": f"Feuille 'Disponibilités', ligne {idx} — jour inconnu : '{raw_day}' (attendu MON..SAT ou Lundi..Samedi)",
                })
                continue
            if tid not in tmap:
                report.append({"sheet": "Disponibilités", "row": idx, "level": "warning", "message": f"Feuille 'Disponibilités', ligne {idx} : enseignant '{tid}' inconnu"})
                continue
            tmap[tid].setdefault("availability", {})[day] = av
            if ws:
                tmap[tid].setdefault("wishes", {})[day] = ws
            cnt += 1
        report.append({"sheet": "Disponibilités", "row": 0, "level": "info", "message": f"{cnt} règle(s) de disponibilité importée(s)"})

    # 8. Services
    has_sv = "Services" in wb.sheetnames
    sv_rows = rows_of("Services")
    if has_sv and (sv_rows or replace):
        if replace:
            project_data["services"] = []
        existing = {s["id"]: dict(s) for s in project_data.get("services", [])}
        cnt = 0
        for idx, row in sv_rows:
            sid = str(_col(row, 0) or "").strip()
            cj = str(_col(row, 1) or "").strip()
            sm = str(_col(row, 4) or "").strip()
            if not sid or not cj or not sm:
                report.append({"sheet": "Services", "row": idx, "level": "error", "message": f"Feuille 'Services', ligne {idx} : id, j ou m manquant"})
                continue
            prev = existing.get(sid, {})
            h_val = _safe_int(_col(row, 7), prev.get("H", 1), "Services", idx, "H", report)
            dur_val = _safe_int(_col(row, 8), prev.get("duration_min", 105), "Services", idx, "duration_min", report)
            if h_val is None or dur_val is None:
                continue
            if h_val < 1 or h_val > 40 or dur_val < 1:
                report.append({"sheet": "Services", "row": idx, "level": "error", "message": f"Feuille 'Services', ligne {idx} : H ({h_val}) ou duration_min ({dur_val}) hors bornes"})
                continue
            profs = [x.strip() for x in str(_col(row, 5) or "").split(",") if x.strip()]
            rtypes = [x.strip() for x in str(_col(row, 9) or "").split(",") if x.strip()]
            existing[sid] = {
                **prev,
                "id": sid,
                "j": cj,
                "k": str(_col(row, 2)).strip() if _nonempty(_col(row, 2)) else prev.get("k", "*"),
                "l": str(_col(row, 3)).strip() if _nonempty(_col(row, 3)) else prev.get("l", "*"),
                "m": sm,
                "n": profs if _nonempty(_col(row, 5)) else prev.get("n", []),
                "kind": str(_col(row, 6)).strip() if _nonempty(_col(row, 6)) else prev.get("kind", "CM"),
                "H": h_val,
                "duration_min": dur_val,
                "room_types": rtypes if _nonempty(_col(row, 9)) else prev.get("room_types", ["lecture"]),
                "equipment": prev.get("equipment", {}),
            }
            cnt += 1
        project_data["services"] = list(existing.values())
        report.append({"sheet": "Services", "row": 0, "level": "info", "message": f"{cnt} service(s) importé(s)"})

    # 9. Étudiants
    has_stu = "Étudiants" in wb.sheetnames
    st_rows = rows_of("Étudiants")
    if has_stu and (st_rows or replace):
        if replace:
            project_data["students"] = []
        existing = {s["id"]: dict(s) for s in project_data.get("students", [])}
        cnt = 0
        for idx, row in st_rows:
            sid = str(_col(row, 0) or "").strip()
            if not sid:
                report.append({"sheet": "Étudiants", "row": idx, "level": "error", "message": f"Feuille 'Étudiants', ligne {idx} : id manquant"})
                continue
            prev = existing.get(sid, {})
            adj = _safe_float(_col(row, 6), prev.get("adjustment_factor", 1.0), "Étudiants", idx, "adjustment_factor", report)
            if adj is None:
                continue
            existing[sid] = {
                **prev,
                "id": sid,
                "name": str(_col(row, 1)).strip() if _nonempty(_col(row, 1)) else prev.get("name", sid),
                "class_id": str(_col(row, 2)).strip() if _nonempty(_col(row, 2)) else prev.get("class_id", ""),
                "section_id": str(_col(row, 3)).strip() if _nonempty(_col(row, 3)) else prev.get("section_id", "1"),
                "tp_group_id": str(_col(row, 4)).strip() if _nonempty(_col(row, 4)) else prev.get("tp_group_id", "G1"),
                "status": str(_col(row, 5)).strip() if _nonempty(_col(row, 5)) else prev.get("status", "normal"),
                "adjustment_factor": adj,
                "pmr": _as_bool(_col(row, 7), prev.get("pmr", False)),
            }
            cnt += 1
        project_data["students"] = list(existing.values())
        report.append({"sheet": "Étudiants", "row": 0, "level": "info", "message": f"{cnt} étudiant(s) importé(s)"})

    # 10. Épreuves
    has_ex = "Épreuves" in wb.sheetnames
    ex_rows = rows_of("Épreuves")
    if has_ex and (ex_rows or replace):
        if replace:
            project_data["exams"] = []
        existing = {e["id"]: dict(e) for e in project_data.get("exams", [])}
        cnt = 0
        for idx, row in ex_rows:
            eid = str(_col(row, 0) or "").strip()
            if not eid:
                report.append({"sheet": "Épreuves", "row": idx, "level": "error", "message": f"Feuille 'Épreuves', ligne {idx} : id manquant"})
                continue
            prev = existing.get(eid, {})
            dur = _safe_int(_col(row, 4), prev.get("duration_min", 90), "Épreuves", idx, "duration_min", report)
            psg = _safe_int(_col(row, 5), prev.get("passages", 1), "Épreuves", idx, "passages", report)
            coef = _safe_float(_col(row, 7), prev.get("coef", 1.0), "Épreuves", idx, "coef", report)
            if dur is None or psg is None or coef is None:
                continue
            ex_obj: Dict[str, Any] = {
                **prev,
                "id": eid,
                "m": str(_col(row, 1)).strip() if _nonempty(_col(row, 1)) else prev.get("m", eid),
                "name": str(_col(row, 1)).strip() if _nonempty(_col(row, 1)) else prev.get("name", eid),
                "j": str(_col(row, 2)).strip() if _nonempty(_col(row, 2)) else prev.get("j", ""),
                "kind": str(_col(row, 3)).strip() if _nonempty(_col(row, 3)) else prev.get("kind", "written"),
                "duration_min": dur,
                "passages": psg,
                "divisible": _as_bool(_col(row, 6), prev.get("divisible", True)),
                "coef": coef,
                "room_types": prev.get("room_types", ["exam", "amphi", "lecture"]),
            }
            if _nonempty(_col(row, 8)):
                ex_obj["responsible"] = str(_col(row, 8)).strip()
            existing[eid] = ex_obj
            cnt += 1
        project_data["exams"] = list(existing.values())
        report.append({"sheet": "Épreuves", "row": 0, "level": "info", "message": f"{cnt} épreuve(s) importée(s)"})

    # 11. Inscriptions
    has_enr = "Inscriptions" in wb.sheetnames
    en_rows = rows_of("Inscriptions")
    if has_enr and (en_rows or replace):
        if replace:
            project_data["enrollments"] = []
        existing = {(e["student"], e["item"], e.get("passage", 1)): dict(e) for e in project_data.get("enrollments", [])}
        cnt = 0
        for idx, row in en_rows:
            stu = str(_col(row, 0) or "").strip()
            it = str(_col(row, 1) or "").strip()
            sess = str(_col(row, 2) or "NORM_2027").strip()
            if not stu or not it:
                report.append({"sheet": "Inscriptions", "row": idx, "level": "error", "message": f"Feuille 'Inscriptions', ligne {idx} : étudiant ou épreuve manquant"})
                continue
            p_num = _safe_int(_col(row, 4), 1, "Inscriptions", idx, "passage", report)
            if p_num is None:
                continue
            existing[(stu, it, p_num)] = {
                "student": stu,
                "item": it,
                "session": sess,
                "sits_exam": _as_bool(_col(row, 3), True),
                "passage": p_num,
            }
            cnt += 1
        project_data["enrollments"] = list(existing.values())
        report.append({"sheet": "Inscriptions", "row": 0, "level": "info", "message": f"{cnt} inscription(s) importée(s)"})

    # 12. Périodes_Examens
    has_per = "Périodes_Examens" in wb.sheetnames
    p_rows = rows_of("Périodes_Examens")
    if has_per and (p_rows or replace):
        periods = []
        for idx, row in p_rows:
            pid = str(_col(row, 0) or f"P_{idx}").strip()
            dt = str(_col(row, 1) or "").strip()[:10]
            st = str(_col(row, 2) or "").strip()[:5]
            en = str(_col(row, 3) or "").strip()[:5]
            if dt and st and en:
                periods.append({"id": pid, "date": dt, "start": st, "end": en})
            else:
                report.append({"sheet": "Périodes_Examens", "row": idx, "level": "error", "message": f"Feuille 'Périodes_Examens', ligne {idx} : date, start ou end manquant"})
        if periods or replace:
            sessions = project_data.get("exam_sessions") or []
            if not sessions or replace:
                sessions = [{
                    "id": "NORM_2027", "name": "Session d'examens", "type": "normale",
                    "start_date": periods[0]["date"] if periods else "",
                    "end_date": periods[-1]["date"] if periods else "",
                    "exam_capacity_ratio": 0.5, "invig_ratio": 25, "invig_min_per_room": 2,
                    "periods": periods,
                }]
            else:
                sessions[0]["periods"] = periods
            project_data["exam_sessions"] = sessions
        report.append({"sheet": "Périodes_Examens", "row": 0, "level": "info", "message": f"{len(periods)} période(s) importée(s)"})

    return project_data, report
