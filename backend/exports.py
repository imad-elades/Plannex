from __future__ import annotations
import base64
import copy
import csv
import datetime as dt_mod
import html
import io
import re
import zipfile
from typing import Any, Dict, List, Optional, Tuple


def _esc(val: Any) -> str:
    return html.escape("" if val is None else str(val), quote=False)


def _dur_min(start_hhmm: str, end_hhmm: str) -> int:
    try:
        sh, sm = map(int, start_hhmm.split(":"))
        eh, em = map(int, end_hhmm.split(":"))
        return max(0, (eh * 60 + em) - (sh * 60 + sm))
    except Exception:
        return 0


def _unique_sheet_name(wb: openpyxl.Workbook, raw: str) -> str:
    cleaned = re.sub(r"[:\\/?*\[\]]", "_", raw or "Feuille").strip().strip("'")
    base = (cleaned or "Feuille")[:31]
    name = base
    n = 2
    while name in wb.sheetnames:
        suffix = f"_{n}"
        name = f"{base[:31 - len(suffix)]}{suffix}"
        n += 1
    return name
import openpyxl
from openpyxl.drawing.image import Image as XLImage
from openpyxl.styles import Alignment, Border, Font, PatternFill, Side
from PIL import Image as PILImage
from reportlab.lib import colors
from reportlab.lib.enums import TA_CENTER, TA_LEFT
from reportlab.lib.pagesizes import A4, landscape
from reportlab.lib.styles import ParagraphStyle, getSampleStyleSheet
from reportlab.platypus import HRFlowable, Image as RLImage, KeepTogether, PageBreak, Paragraph, SimpleDocTemplate, Spacer, Table, TableStyle

DAYS_ORDER = ["MON", "TUE", "WED", "THU", "FRI", "SAT"]
DAY_LABELS = {
    "MON": "Lundi", "TUE": "Mardi", "WED": "Mercredi",
    "THU": "Jeudi", "FRI": "Vendredi", "SAT": "Samedi", "SUN": "Dimanche",
}
CREAM_HEX = "#FCF2D6"
CREAM_XLSX = "FCF2D6"
ORANGE_DIV = "#D97706"
DEFAULT_TT_SLOTS = [["08:30", "10:15"], ["10:30", "12:15"], ["14:00", "15:45"], ["16:00", "17:45"]]
DEFAULT_EX_SLOTS = [("08:30", "10:30"), ("11:00", "13:00"), ("14:30", "16:30")]
CONSOLIDATED_BLOCK_MIN_THRESHOLD_MIN = 180


def _solver_provenance_note(sol: Dict[str, Any]) -> str:
    eng = sol.get("engine") or {}
    st = sol.get("status") or {}
    if not eng:
        return ""
    parts = []
    if "seed" in eng:
        parts.append(f"Seed={eng['seed']}")
    if eng.get("iterations") is not None:
        it_s = f"{int(eng['iterations'])}"
        if eng.get("max_iterations"):
            it_s += f"/{int(eng['max_iterations'])}"
        parts.append(f"Itérations={it_s}")
    if eng.get("time_limit_s"):
        parts.append(f"Budget={eng['time_limit_s']}s")
    if st.get("stop_reason"):
        parts.append(f"Arrêt={st['stop_reason']}")
    return " · ".join(parts)


def pseudonymize(project_data: Dict[str, Any], solution: Dict[str, Any], enabled: bool) -> tuple[Dict[str, Any], Dict[str, Any]]:
    if not enabled:
        return project_data, solution
    pd = copy.deepcopy(project_data)
    sol = copy.deepcopy(solution)
    for idx, t in enumerate(pd.get("teachers", []), start=1):
        t["name"] = f"Enseignant {idx:02d}"
    s_map = {}
    for idx, s in enumerate(pd.get("students", []), start=1):
        alias = f"ETU_ANON_{idx:04d}"
        s_map[s["id"]] = alias
        s["name"] = f"Étudiant {idx:04d}"
        s["id"] = alias
    for r in sol.get("seating", []):
        if r.get("student") in s_map:
            r["student"] = s_map[r["student"]]
    return pd, sol


def _decode_logo_png(logo_data_url: str) -> Optional[bytes]:
    if not logo_data_url or not isinstance(logo_data_url, str):
        return None
    try:
        b64 = logo_data_url.split(",", 1)[1] if "," in logo_data_url else logo_data_url
        raw = base64.b64decode(b64)
        img = PILImage.open(io.BytesIO(raw)).convert("RGBA")
        out = io.BytesIO()
        img.save(out, format="PNG")
        return out.getvalue()
    except Exception:
        return None


def _slots_for_class(pd: Dict[str, Any], class_obj: Optional[Dict[str, Any]]) -> List[Tuple[str, str]]:
    grids = pd.get("time", {}).get("grids", [])
    grid_id = (class_obj or {}).get("grid")
    grid = next((g for g in grids if g["id"] == grid_id), grids[0] if grids else None)
    slots = (grid or {}).get("slots") or DEFAULT_TT_SLOTS
    return [(s[0], s[1]) for s in slots]


def _slot_col_index(start_hhmm: str, slots: List[Tuple[str, str]]) -> int:
    sh, sm = map(int, start_hhmm.split(":"))
    st_m = sh * 60 + sm
    best_idx = 0
    best_diff = 10**9
    for i, (s0, _) in enumerate(slots):
        h0, m0 = map(int, s0.split(":"))
        diff = abs(st_m - (h0 * 60 + m0))
        if diff < best_diff:
            best_diff = diff
            best_idx = i
    return best_idx


def _fmt_arrow(s: str, e: str) -> str:
    return f"{s.replace(':', 'h')} ---> {e.replace(':', 'h')}"


def _build_matrix_pdf_page(
    story: List[Any],
    institution: str,
    year: str,
    title_line_prefix: str,
    title_line_red: str,
    filiere_line: str,
    rooms_red: str,
    morning_slots: List[Tuple[str, str]],
    afternoon_slots: List[Tuple[str, str]],
    row_labels: List[str],
    grid_cells: List[List[Tuple[str, str]]],
    coord_name: str,
    coord_title: str,
    coord_email: str,
    footer_note: str = "",
    logo_png: Optional[bytes] = None,
    cell_spans: Optional[List[List[int]]] = None,
) -> None:
    """Render one page matching resources_2/EDT TDI S5.pdf (banner + orange slot dividers + 2-row day grid + footer)."""
    styles = getSampleStyleSheet()
    st_banner = ParagraphStyle("Banner", parent=styles["Normal"], alignment=TA_CENTER, fontSize=11, leading=15.5, fontName="Helvetica-Bold")
    st_hdr = ParagraphStyle("Hdr", parent=styles["Normal"], alignment=TA_CENTER, fontSize=9.5, leading=12, fontName="Helvetica-Bold")
    st_day = ParagraphStyle("Day", parent=styles["Normal"], alignment=TA_CENTER, fontSize=9.5, leading=12, fontName="Helvetica-Bold")
    st_mod = ParagraphStyle("Mod", parent=styles["Normal"], alignment=TA_CENTER, fontSize=8.8, leading=10.8, fontName="Helvetica")
    st_prof = ParagraphStyle("Prof", parent=styles["Normal"], alignment=TA_CENTER, fontSize=8.3, leading=10.2, fontName="Helvetica-Oblique")
    st_foot = ParagraphStyle("Foot", parent=styles["Normal"], alignment=TA_LEFT, fontSize=9, leading=12, fontName="Helvetica")

    # 1. Cream Banner Box (with optional uploaded school logo on left)
    banner_html = (
        f"<b>{_esc(institution)}</b><br/>"
        f"Année universitaire : {_esc(year)}<br/>"
        f"{_esc(title_line_prefix)} <font color='#C81E1E'>{_esc(title_line_red)}</font><br/>"
        f"{_esc(filiere_line)}<br/>"
        f"Salle(s) : <font color='#C81E1E'>{_esc(rooms_red)}</font>"
    )
    if logo_png:
        pil = PILImage.open(io.BytesIO(logo_png))
        w, h = pil.size
        target_h = 48.0
        target_w = min(96.0, target_h * (w / max(1, h)))
        rl_logo = RLImage(io.BytesIO(logo_png), width=target_w, height=target_h)
        banner_tbl = Table([[rl_logo, Paragraph(banner_html, st_banner), ""]], colWidths=[106, 548, 106])
        banner_tbl.setStyle(TableStyle([
            ("BACKGROUND", (0, 0), (-1, -1), colors.HexColor(CREAM_HEX)),
            ("VALIGN", (0, 0), (-1, -1), "MIDDLE"),
            ("ALIGN", (0, 0), (0, 0), "CENTER"),
            ("TOPPADDING", (0, 0), (-1, -1), 7),
            ("BOTTOMPADDING", (0, 0), (-1, -1), 7),
        ]))
    else:
        banner_tbl = Table([[Paragraph(banner_html, st_banner)]], colWidths=[760])
        banner_tbl.setStyle(TableStyle([
            ("BACKGROUND", (0, 0), (-1, -1), colors.HexColor(CREAM_HEX)),
            ("TOPPADDING", (0, 0), (-1, -1), 8),
            ("BOTTOMPADDING", (0, 0), (-1, -1), 8),
            ("LEFTPADDING", (0, 0), (-1, -1), 14),
            ("RIGHTPADDING", (0, 0), (-1, -1), 14),
        ]))
    story.append(banner_tbl)
    story.append(Spacer(1, 8))

    # 2. Matrix Table with orange divider columns inside Matin and Après midi (matching EDT TDI S5.pdf)
    n_morn = len(morning_slots)
    n_aft = len(afternoon_slots)
    # Build columns: [Day, M0, (sep, M1...), A0, (sep, A1...)]
    col_specs: List[Tuple[str, Optional[Tuple[str, str]]]] = [("day", None)]
    for i, sl in enumerate(morning_slots):
        if i > 0:
            col_specs.append(("sep", None))
        col_specs.append(("morn", sl))
    for i, sl in enumerate(afternoon_slots):
        if i > 0:
            col_specs.append(("sep", None))
        col_specs.append(("aft", sl))

    n_seps = sum(1 for k, _ in col_specs if k == "sep")
    n_slots = n_morn + n_aft
    sep_w = 2.8
    day_w = 82.0
    slot_w = (760.0 - day_w - n_seps * sep_w) / max(1, n_slots)
    col_widths = [day_w if k == "day" else (sep_w if k == "sep" else slot_w) for k, _ in col_specs]

    morn_cols = [idx for idx, (k, _) in enumerate(col_specs) if k == "morn"]
    aft_cols = [idx for idx, (k, _) in enumerate(col_specs) if k == "aft"]

    row0: List[Any] = ["" for _ in col_specs]
    if morn_cols:
        row0[morn_cols[0]] = Paragraph("Matin", st_hdr)
    if aft_cols:
        row0[aft_cols[0]] = Paragraph("Après midi", st_hdr)

    row1: List[Any] = ["" for _ in col_specs]
    for idx, (k, sl) in enumerate(col_specs):
        if sl is not None:
            row1[idx] = Paragraph(_fmt_arrow(sl[0], sl[1]), st_hdr)

    table_data: List[List[Any]] = [row0, row1]
    tstyle: List[Any] = [
        ("BOX", (0, 0), (-1, -1), 1.2, colors.black),
        ("GRID", (0, 0), (-1, -1), 0.7, colors.black),
        ("BACKGROUND", (1, 0), (-1, 1), colors.HexColor(CREAM_HEX)),
        ("BACKGROUND", (0, 0), (0, 1), colors.HexColor("#F4F6F9")),
        ("SPAN", (0, 0), (0, 1)),
        ("VALIGN", (0, 0), (-1, -1), "MIDDLE"),
        ("TOPPADDING", (0, 0), (-1, -1), 2.4),
        ("BOTTOMPADDING", (0, 0), (-1, -1), 2.4),
    ]
    if morn_cols:
        tstyle.append(("SPAN", (morn_cols[0], 0), (morn_cols[-1], 0)))
    if aft_cols:
        tstyle.append(("SPAN", (aft_cols[0], 0), (aft_cols[-1], 0)))

    # Style orange vertical divider bars in slot sub-header row (row 1)
    for idx, (k, _) in enumerate(col_specs):
        if k == "sep":
            tstyle.append(("BACKGROUND", (idx, 1), (idx, 1), colors.HexColor(ORANGE_DIV)))
            tstyle.append(("LEFTPADDING", (idx, 0), (idx, -1), 0))
            tstyle.append(("RIGHTPADDING", (idx, 0), (idx, -1), 0))

    slot_to_tbl_col: List[int] = [idx for idx, (_, sl) in enumerate(col_specs) if sl is not None]

    for r_idx, r_label in enumerate(row_labels):
        top_r = 2 + r_idx * 2
        bot_r = top_r + 1
        r_top: List[Any] = ["" for _ in col_specs]
        r_bot: List[Any] = ["" for _ in col_specs]
        r_top[0] = Paragraph(_esc(r_label), st_day)
        spanned_cols: set[int] = set()
        slot_c = 0
        for col_i, (k, sl) in enumerate(col_specs):
            if sl is not None:
                top_txt, sub_txt = grid_cells[r_idx][slot_c]
                # Preserve intentional <br/> line breaks while escaping user text cleanly
                top_safe = "<br/>".join(_esc(part) for part in top_txt.split("<br/>"))
                sub_safe = "<br/>".join(_esc(part) for part in sub_txt.split("<br/>"))
                r_top[col_i] = Paragraph(top_safe, st_mod)
                r_bot[col_i] = Paragraph(sub_safe, st_prof)
                sp = cell_spans[r_idx][slot_c] if cell_spans else 1
                if sp > 1 and slot_c + sp - 1 < len(slot_to_tbl_col):
                    end_col = slot_to_tbl_col[slot_c + sp - 1]
                    tstyle.append(("SPAN", (col_i, top_r), (end_col, top_r)))
                    tstyle.append(("SPAN", (col_i, bot_r), (end_col, bot_r)))
                    for sc_i in range(col_i, end_col + 1):
                        spanned_cols.add(sc_i)
                slot_c += 1
        table_data.append(r_top)
        table_data.append(r_bot)
        tstyle.append(("SPAN", (0, top_r), (0, bot_r)))
        bg = colors.HexColor(CREAM_HEX) if (r_idx % 2 == 1) else colors.white
        tstyle.append(("BACKGROUND", (0, top_r), (-1, bot_r), bg))
        for col_i, (k, _) in enumerate(col_specs):
            if k == "sep" and col_i not in spanned_cols:
                tstyle.append(("SPAN", (col_i, top_r), (col_i, bot_r)))
                tstyle.append(("LINEBEFORE", (col_i, top_r), (col_i, bot_r), 0.7, colors.black))
                tstyle.append(("LINEAFTER", (col_i, top_r), (col_i, bot_r), 0.7, colors.black))

    mat_tbl = Table(table_data, colWidths=col_widths, repeatRows=2)
    mat_tbl.setStyle(TableStyle(tstyle))
    story.append(mat_tbl)
    story.append(Spacer(1, 8))

    # 3. Coordinator Footer kept together so it never spills onto an orphan page
    foot_parts = []
    if coord_name:
        foot_parts.append(_esc(coord_name))
    if coord_title:
        foot_parts.append(_esc(coord_title))
    if coord_email:
        foot_parts.append(f"E-mail : <font color='#2F6FEB'>{_esc(coord_email)}</font>")
    if footer_note:
        foot_parts.append(f"<font color='#5B6476' size='8'>{_esc(footer_note)}</font>")
    footer_html = "<br/>".join(foot_parts)
    if footer_html:
        story.append(KeepTogether([
            HRFlowable(width="18%", thickness=0.8, color=colors.black, hAlign="LEFT"),
            Spacer(1, 3),
            Paragraph(footer_html, st_foot),
        ]))


def _resolve_coordinator(
    pd: Dict[str, Any],
    filiere: Optional[str] = None,
    fallback_title: Optional[str] = None,
) -> Tuple[str, str, str]:
    """Return (name, title, email) strictly from user-provided fields (no fabricated emails)."""
    meta = pd.get("meta", {})
    fc_map = pd.get("filiere_coordinators") or {}
    fc = fc_map.get(filiere or "") or {}

    name = (fc.get("name") or "").strip() or (meta.get("coordinator_name") or "").strip()
    email = (fc.get("email") or "").strip() or (meta.get("coordinator_email") or "").strip()
    custom_title = (fc.get("title") or "").strip()
    if custom_title:
        title = custom_title
    elif name and filiere:
        title = f"{meta.get('coordinator_title', 'Coordinateur de la filière')} : {filiere}"
    elif fallback_title:
        title = fallback_title
    elif filiere and meta.get("coordinator_title"):
        title = f"{meta['coordinator_title']} : {filiere}"
    else:
        title = (meta.get("coordinator_title") or "").strip()
    return name, title, email


def _match_section_tp(row: Dict[str, Any], filter_section: Optional[str], filter_tp: Optional[str]) -> bool:
    sec_ok = True
    tp_ok = True
    if filter_section:
        rk = row.get("k")
        sec_ok = rk in (None, "", "*", filter_section)
    if filter_tp:
        rl = row.get("l")
        tp_ok = rl in (None, "", "*", filter_tp)
    return sec_ok and tp_ok


def export_timetable_pdf(
    project_data: Dict[str, Any],
    solution: Dict[str, Any],
    filter_class: Optional[str] = None,
    filter_teacher: Optional[str] = None,
    filter_section: Optional[str] = None,
    filter_tp: Optional[str] = None,
    pseudo: bool = False,
) -> bytes:
    """Export EDT in exact EDT TDI S5.pdf matrix format (with optional school logo)."""
    pd, sol = pseudonymize(project_data, solution, pseudo)
    t_names = {t["id"]: t["name"] for t in pd.get("teachers", [])}
    m_names = {s["m"]: s["name"] for s in pd.get("subjects", [])}
    classes = {c["j"]: c for c in pd.get("classes", [])}
    meta = pd.get("meta", {})
    institution = meta.get("institution", "Établissement Académique")
    year = meta.get("year", "2026 / 2027")
    week_label = meta.get("week_label", meta.get("period", "Semaine type"))
    footer_note = meta.get("footer_note", "")
    prov = _solver_provenance_note(sol)
    effective_footer = f"{footer_note} | {prov}" if (footer_note and prov) else (footer_note or prov)
    logo_png = _decode_logo_png(meta.get("logo", ""))

    buf = io.BytesIO()
    doc = SimpleDocTemplate(buf, pagesize=landscape(A4), leftMargin=28, rightMargin=28, topMargin=14, bottomMargin=14)
    story: List[Any] = []

    all_x = sol.get("x", [])
    if filter_teacher:
        targets = [("teacher", filter_teacher)]
    elif filter_class:
        targets = [("class", filter_class)]
    else:
        active_classes = [c["j"] for c in pd.get("classes", []) if not c.get("in_internship")]
        targets = [("class", j) for j in active_classes] or [("class", "ALL")]

    for idx_t, (kind_t, target_id) in enumerate(targets):
        if idx_t > 0:
            story.append(PageBreak())
        if kind_t == "teacher":
            rows = [r for r in all_x if target_id in r.get("n", [])]
            cl_obj = None
            title_red = f"{t_names.get(target_id, target_id)} -- {week_label}"
            filiere_line = "Emploi du temps individuel enseignant"
            coord_name, coord_title, coord_email = _resolve_coordinator(pd, None)
        else:
            rows = [
                r for r in all_x
                if (target_id == "ALL" or r.get("j") == target_id)
                and _match_section_tp(r, filter_section, filter_tp)
            ]
            cl_obj = classes.get(target_id)
            sem = (cl_obj or {}).get("semestre", "")
            fil = (cl_obj or {}).get("filiere", target_id)
            sub_tags: List[str] = []
            if filter_section:
                sub_tags.append(f"Section {filter_section}")
            if filter_tp:
                sub_tags.append(filter_tp)
            sub_lbl = f" · {' · '.join(sub_tags)}" if sub_tags else ""
            title_red = f"{sem} ({target_id}{sub_lbl}) -- {week_label}"
            filiere_line = f"Filière : « {fil} »{sub_lbl}"
            coord_name, coord_title, coord_email = _resolve_coordinator(pd, fil)

        slots = _slots_for_class(pd, cl_obj)
        morning = [s for s in slots if int(s[0][:2]) < 13] or slots[:2]
        afternoon = [s for s in slots if int(s[0][:2]) >= 13] or slots[2:]
        all_s = morning + afternoon
        rooms_used = ", ".join(sorted({r["i"] for r in rows})) or "—"

        cells: List[List[Tuple[str, str]]] = [[("", "") for _ in range(len(all_s))] for _ in DAYS_ORDER]
        spans: List[List[int]] = [[1 for _ in range(len(all_s))] for _ in DAYS_ORDER]
        for r in rows:
            if r["t"]["day"] not in DAYS_ORDER:
                continue
            d_idx = DAYS_ORDER.index(r["t"]["day"])
            c_idx = _slot_col_index(r["t"]["start"], all_s)
            dur = _dur_min(r["t"]["start"], r["t"]["end"])
            # 3h45 (225 min) Cycle Ingénieur block spans both morning or both afternoon columns just like EDT TDI S5.pdf
            if dur >= CONSOLIDATED_BLOCK_MIN_THRESHOLD_MIN:
                if c_idx == 0 and len(morning) >= 2 and not cells[d_idx][1][0]:
                    spans[d_idx][c_idx] = 2
                elif c_idx == len(morning) and len(afternoon) >= 2 and c_idx + 1 < len(all_s) and not cells[d_idx][c_idx + 1][0]:
                    spans[d_idx][c_idx] = 2
            mod = m_names.get(r["m"], r["m"])
            kind_lbl = f" [{r.get('kind', 'CM')}]" if r.get("kind") and r.get("kind") != "CM" else ""
            grp_lbl = f" ({r['l']})" if r.get("l") not in (None, "*", "") else (f" (S{r['k']})" if r.get("k") not in (None, "*", "") else "")
            profs = ", ".join(t_names.get(tid, tid) for tid in r.get("n", []))
            sub = f"{profs} · {r['i']}" if (len(set(x['i'] for x in rows)) > 1 or kind_t == "teacher") else profs
            prev_t, prev_s = cells[d_idx][c_idx]
            top_txt = f"{mod}{kind_lbl}{grp_lbl}"
            cells[d_idx][c_idx] = (
                f"{prev_t}<br/>{top_txt}" if prev_t else top_txt,
                f"{prev_s}<br/>{sub}" if prev_s else sub,
            )

        _build_matrix_pdf_page(
            story, institution, year,
            "Emploi du temps –", title_red, filiere_line, rooms_used,
            morning, afternoon, [DAY_LABELS[d] for d in DAYS_ORDER], cells,
            coord_name, coord_title, coord_email, footer_note, logo_png, spans,
        )

    doc.build(story)
    return buf.getvalue()


def _aggregate_exam_cells(
    c_evs: List[Dict[str, Any]],
    c_dates: List[str],
    all_s: List[Tuple[str, str]],
    ex_names: Dict[str, str],
) -> List[List[Tuple[str, str]]]:
    """Merge multi-passage / room-split events of the same exam at the same slot into one clean cell."""
    buckets: List[List[Dict[str, Dict[str, int]]]] = [[{} for _ in range(len(all_s))] for _ in c_dates]
    for ev in c_evs:
        if ev["period"]["date"] not in c_dates:
            continue
        d_idx = c_dates.index(ev["period"]["date"])
        c_idx = _slot_col_index(ev["period"]["start"], all_s)
        title = ex_names.get(ev["exam"], ev["event"])
        rm_map = buckets[d_idx][c_idx].setdefault(title, {})
        for r in ev.get("rooms", []):
            rm_map[r["i"]] = rm_map.get(r["i"], 0) + int(r.get("count", 0))

    cells: List[List[Tuple[str, str]]] = [[("", "") for _ in range(len(all_s))] for _ in c_dates]
    for d_idx in range(len(c_dates)):
        for c_idx in range(len(all_s)):
            cell_dict = buckets[d_idx][c_idx]
            if not cell_dict:
                continue
            titles = list(cell_dict.keys())
            room_lines = [
                ", ".join(f"{r_id} ({cnt} ét.)" for r_id, cnt in sorted(cell_dict[t].items()))
                for t in titles
            ]
            cells[d_idx][c_idx] = ("<br/>".join(titles), "<br/>".join(room_lines))
    return cells


def export_exams_pdf(project_data: Dict[str, Any], solution: Dict[str, Any], doc_type: str = "calendar", pseudo: bool = False) -> bytes:
    """Export Exams in exact EDT TDI S5.pdf matrix format (with optional school logo)."""
    pd, sol = pseudonymize(project_data, solution, pseudo)
    t_names = {t["id"]: t["name"] for t in pd.get("teachers", [])}
    ex_names = {e["id"]: e.get("name", e["m"]) for e in pd.get("exams", [])}
    ex_classes = {e["id"]: e.get("j", "") for e in pd.get("exams", [])}
    stu_names = {s["id"]: s.get("name", s["id"]) for s in pd.get("students", [])}
    meta = pd.get("meta", {})
    institution = meta.get("institution", "Établissement Académique")
    year = meta.get("year", "2026 / 2027")
    footer_note = meta.get("footer_note", "")
    prov = _solver_provenance_note(sol)
    effective_footer = f"{footer_note} | {prov}" if (footer_note and prov) else (footer_note or prov)
    logo_png = _decode_logo_png(meta.get("logo", ""))
    session = (pd.get("exam_sessions") or [{}])[0]

    buf = io.BytesIO()
    doc = SimpleDocTemplate(buf, pagesize=landscape(A4), leftMargin=28, rightMargin=28, topMargin=14, bottomMargin=14)
    styles = getSampleStyleSheet()
    story: List[Any] = []

    if doc_type == "calendar":
        events = sol.get("events", [])
        dates = sorted({ev["period"]["date"] for ev in events}) or [session.get("start_date", "2027-01-18")]
        all_periods = session.get("periods", [])
        distinct_starts = sorted({(p["start"], p["end"]) for p in all_periods}) or DEFAULT_EX_SLOTS
        morning = [s for s in distinct_starts if int(s[0][:2]) < 13] or distinct_starts[:2]
        afternoon = [s for s in distinct_starts if int(s[0][:2]) >= 13]
        all_s = morning + afternoon

        classes_map = {c["j"]: c for c in pd.get("classes", [])}
        active_classes = sorted({ex_classes.get(ev["exam"], "") for ev in events if ex_classes.get(ev["exam"], "")}) or ["ALL"]
        for idx_c, j_code in enumerate(active_classes):
            if idx_c > 0:
                story.append(PageBreak())
            c_evs = [ev for ev in events if j_code == "ALL" or ex_classes.get(ev["exam"]) == j_code]
            c_dates = sorted({ev["period"]["date"] for ev in c_evs}) or dates
            rooms_used = ", ".join(sorted({r["i"] for ev in c_evs for r in ev.get("rooms", [])})) or "—"
            cells = _aggregate_exam_cells(c_evs, c_dates, all_s, ex_names)
            fil_code = (classes_map.get(j_code) or {}).get("filiere")
            c_name, c_title, c_email = _resolve_coordinator(pd, fil_code, fallback_title="Cellule des Examens")
            _build_matrix_pdf_page(
                story, institution, year,
                "Planning des Examens –", f"{session.get('name', 'Session')} -- {j_code}",
                f"Promotion : « {j_code} »", rooms_used,
                morning, afternoon, c_dates, cells,
                c_name, c_title, c_email,
                effective_footer, logo_png,
            )
    elif doc_type == "convocations":
        story.append(Paragraph(f"<b>{institution}</b> — Convocations de Surveillance", styles["Title"]))
        story.append(Spacer(1, 10))
        by_t: Dict[str, List[List[str]]] = {}
        for ev in sol.get("events", []):
            for r in ev.get("rooms", []):
                for tid in r.get("invigilators", []):
                    by_t.setdefault(tid, []).append([
                        t_names.get(tid, tid), ev["period"]["date"],
                        f"{ev['period']['start']}–{ev['period']['end']}", r["i"], ex_names.get(ev["exam"], ev["event"])[:45],
                    ])
        data = [["Surveillant", "Date", "Horaire", "Salle", "Épreuve"]]
        for tid in sorted(by_t.keys()):
            for row in sorted(by_t[tid], key=lambda x: (x[1], x[2])):
                data.append(row)
        tbl = Table(data, colWidths=[160, 80, 95, 80, 320], repeatRows=1)
        tbl.setStyle(TableStyle([
            ("BACKGROUND", (0, 0), (-1, 0), colors.HexColor(CREAM_HEX)),
            ("TEXTCOLOR", (0, 0), (-1, 0), colors.black),
            ("FONTNAME", (0, 0), (-1, 0), "Helvetica-Bold"),
            ("FONTSIZE", (0, 0), (-1, -1), 8),
            ("GRID", (0, 0), (-1, -1), 0.5, colors.black),
            ("ROWBACKGROUNDS", (0, 1), (-1, -1), [colors.white, colors.HexColor(CREAM_HEX)]),
        ]))
        story.append(tbl)
    else:
        all_seating = sorted(
            sol.get("seating", []),
            key=lambda x: (x["event"], x["i"], int(x.get("seat", 0))),
        )
        story.append(Paragraph(
            f"<b>{_esc(institution)}</b> — Listes d'émargement & Plans de salle ({len(all_seating)} affectations)",
            styles["Title"],
        ))
        story.append(Spacer(1, 10))
        if not all_seating:
            story.append(Paragraph("Aucune affectation en salle enregistrée.", styles["Normal"]))
        else:
            # Paginate full seating list by event + room so every student/seat is printed cleanly
            by_ev_room: Dict[Tuple[str, str], List[Dict[str, Any]]] = {}
            for s in all_seating:
                by_ev_room.setdefault((s["event"], s["i"]), []).append(s)
            for idx_grp, ((ev_id, rm_id), rows_grp) in enumerate(by_ev_room.items()):
                if idx_grp > 0:
                    story.append(Spacer(1, 8))
                story.append(Paragraph(f"<b>{_esc(ev_id)}</b> — Salle <b>{_esc(rm_id)}</b> ({len(rows_grp)} inscrits)", styles["Heading4"]))
                data = [["Événement", "Salle", "Place", "Matricule", "Nom"]]
                for s in rows_grp:
                    data.append([s["event"], s["i"], str(s["seat"]), s["student"], stu_names.get(s["student"], s["student"])])
                tbl = Table(data, colWidths=[150, 90, 60, 140, 260], repeatRows=1)
                tbl.setStyle(TableStyle([
                    ("BACKGROUND", (0, 0), (-1, 0), colors.HexColor(CREAM_HEX)),
                    ("TEXTCOLOR", (0, 0), (-1, 0), colors.black),
                    ("FONTNAME", (0, 0), (-1, 0), "Helvetica-Bold"),
                    ("FONTSIZE", (0, 0), (-1, -1), 8),
                    ("GRID", (0, 0), (-1, -1), 0.5, colors.black),
                    ("ROWBACKGROUNDS", (0, 1), (-1, -1), [colors.white, colors.HexColor(CREAM_HEX)]),
                ]))
                story.append(tbl)

    doc.build(story)
    return buf.getvalue()


def _write_xlsx_matrix_sheet(
    ws: Any,
    institution: str,
    year: str,
    title_line: str,
    filiere_line: str,
    rooms_str: str,
    morning: List[Tuple[str, str]],
    afternoon: List[Tuple[str, str]],
    row_labels: List[str],
    cells: List[List[Tuple[str, str]]],
    coord_name: str,
    coord_email: str,
    logo_png: Optional[bytes] = None,
) -> None:
    cream = PatternFill("solid", fgColor=CREAM_XLSX)
    thin = Side(border_style="thin", color="000000")
    border = Border(left=thin, right=thin, top=thin, bottom=thin)
    n_cols = 1 + len(morning) + len(afternoon)
    end_col = openpyxl.utils.get_column_letter(n_cols)

    banner_lines = [
        (institution, Font(bold=True, size=12)),
        (f"Année universitaire : {year}", Font(bold=True, size=10)),
        (title_line, Font(bold=True, size=10, color="C81E1E")),
        (filiere_line, Font(bold=True, size=10)),
        (f"Salle(s) : {rooms_str}", Font(bold=True, size=10, color="C81E1E")),
    ]
    for r_i, (txt, fnt) in enumerate(banner_lines, start=1):
        ws.merge_cells(f"A{r_i}:{end_col}{r_i}")
        cell = ws.cell(r_i, 1, txt)
        cell.font = fnt
        cell.alignment = Alignment(horizontal="center", vertical="center")
        for c_i in range(1, n_cols + 1):
            ws.cell(r_i, c_i).fill = cream

    if logo_png:
        try:
            xl_img = XLImage(io.BytesIO(logo_png))
            xl_img.height = 68
            xl_img.width = 68
            ws.add_image(xl_img, "A1")
        except Exception:
            pass

    hdr_row = 7
    sub_row = 8
    ws.merge_cells(f"A{hdr_row}:A{sub_row}")
    ws.merge_cells(start_row=hdr_row, start_column=2, end_row=hdr_row, end_column=1 + len(morning))
    c_m = ws.cell(hdr_row, 2, "Matin")
    c_m.font = Font(bold=True)
    c_m.alignment = Alignment(horizontal="center", vertical="center")
    if afternoon:
        ws.merge_cells(start_row=hdr_row, start_column=2 + len(morning), end_row=hdr_row, end_column=n_cols)
        c_a = ws.cell(hdr_row, 2 + len(morning), "Après midi")
        c_a.font = Font(bold=True)
        c_a.alignment = Alignment(horizontal="center", vertical="center")

    for idx_s, (s, e) in enumerate(morning + afternoon, start=2):
        sc = ws.cell(sub_row, idx_s, _fmt_arrow(s, e))
        sc.font = Font(bold=True, size=9)
        sc.alignment = Alignment(horizontal="center", vertical="center")

    for r in (hdr_row, sub_row):
        for c in range(1, n_cols + 1):
            ws.cell(r, c).fill = cream
            ws.cell(r, c).border = border

    cur_r = 9
    for d_idx, lbl in enumerate(row_labels):
        ws.merge_cells(start_row=cur_r, start_column=1, end_row=cur_r + 1, end_column=1)
        dc = ws.cell(cur_r, 1, lbl)
        dc.font = Font(bold=True)
        dc.alignment = Alignment(horizontal="center", vertical="center")
        for c_idx in range(len(morning) + len(afternoon)):
            top_txt, sub_txt = cells[d_idx][c_idx]
            tc = ws.cell(cur_r, 2 + c_idx, top_txt.replace("<br/>", "\n"))
            tc.alignment = Alignment(horizontal="center", vertical="center", wrap_text=True)
            bc = ws.cell(cur_r + 1, 2 + c_idx, sub_txt.replace("<br/>", "\n"))
            bc.font = Font(italic=True, size=9)
            bc.alignment = Alignment(horizontal="center", vertical="center", wrap_text=True)
        for rr in (cur_r, cur_r + 1):
            for cc in range(1, n_cols + 1):
                ws.cell(rr, cc).border = border
                if d_idx % 2 == 1:
                    ws.cell(rr, cc).fill = cream
        ws.row_dimensions[cur_r].height = 24
        ws.row_dimensions[cur_r + 1].height = 20
        cur_r += 2

    foot_txt = " · ".join(p for p in (coord_name, coord_email) if p)
    if foot_txt:
        ws.cell(cur_r + 1, 1, foot_txt).font = Font(size=9, color="5B6476")
    ws.column_dimensions["A"].width = 14
    for c_i in range(2, n_cols + 1):
        ws.column_dimensions[openpyxl.utils.get_column_letter(c_i)].width = 30


def _fill_tt_xlsx_cells(
    rows: List[Dict[str, Any]],
    all_s: List[Tuple[str, str]],
    m_names: Dict[str, str],
    t_names: Dict[str, str],
) -> List[List[Tuple[str, str]]]:
    cells: List[List[Tuple[str, str]]] = [[("", "") for _ in range(len(all_s))] for _ in DAYS_ORDER]
    for r in rows:
        if r["t"]["day"] not in DAYS_ORDER:
            continue
        d_idx = DAYS_ORDER.index(r["t"]["day"])
        c_idx = _slot_col_index(r["t"]["start"], all_s)
        mod = m_names.get(r["m"], r["m"])
        kind_lbl = f" [{r.get('kind', 'CM')}]" if r.get("kind") and r.get("kind") != "CM" else ""
        grp_lbl = f" ({r['l']})" if r.get("l") not in (None, "*", "") else (f" (S{r['k']})" if r.get("k") not in (None, "*", "") else "")
        profs = ", ".join(t_names.get(tid, tid) for tid in r.get("n", []))
        prev_t, prev_s = cells[d_idx][c_idx]
        top_txt = f"{mod}{kind_lbl}{grp_lbl}"
        cells[d_idx][c_idx] = (
            f"{prev_t}<br/>{top_txt}" if prev_t else top_txt,
            f"{prev_s}<br/>{profs} · {r['i']}" if prev_s else f"{profs} · {r['i']}",
        )
    return cells


def export_timetable_xlsx(
    project_data: Dict[str, Any],
    solution: Dict[str, Any],
    pseudo: bool = False,
    filter_class: Optional[str] = None,
    filter_section: Optional[str] = None,
    filter_tp: Optional[str] = None,
) -> bytes:
    pd, sol = pseudonymize(project_data, solution, pseudo)
    t_names = {t["id"]: t["name"] for t in pd.get("teachers", [])}
    m_names = {s["m"]: s["name"] for s in pd.get("subjects", [])}
    meta = pd.get("meta", {})
    institution = meta.get("institution", "Établissement Académique")
    year = meta.get("year", "2026 / 2027")
    week_label = meta.get("week_label", meta.get("period", "Semaine type"))
    logo_png = _decode_logo_png(meta.get("logo", ""))

    raw_rows = [
        row for row in sol.get("x", [])
        if (not filter_class or row.get("j") == filter_class)
        and _match_section_tp(row, filter_section, filter_tp)
    ]

    wb = openpyxl.Workbook()
    ws_raw = wb.active
    ws_raw.title = "Données brutes"
    ws_raw.append(["Jour", "Début", "Fin", "Classe", "Section", "Groupe", "Type", "Module", "Enseignant(s)", "Salle"])
    for row in sorted(raw_rows, key=lambda a: (DAYS_ORDER.index(a["t"]["day"]) if a["t"]["day"] in DAYS_ORDER else 9, a["t"]["start"], a["j"])):
        ws_raw.append([
            DAY_LABELS.get(row["t"]["day"], row["t"]["day"]), row["t"]["start"], row["t"]["end"],
            row["j"], row["k"], row["l"], row.get("kind", "CM"), m_names.get(row["m"], row["m"]),
            ", ".join(t_names.get(tid, tid) for tid in row.get("n", [])), row["i"],
        ])

    for cl in pd.get("classes", []):
        if cl.get("in_internship"):
            continue
        j = cl["j"]
        if filter_class and j != filter_class:
            continue
        slots = _slots_for_class(pd, cl)
        morning = [s for s in slots if int(s[0][:2]) < 13] or slots[:2]
        afternoon = [s for s in slots if int(s[0][:2]) >= 13] or slots[2:]
        all_s = morning + afternoon
        c_name, c_title, c_email = _resolve_coordinator(pd, cl.get("filiere"))

        if filter_section or filter_tp:
            rows = [r for r in raw_rows if r.get("j") == j]
            sub_tags = ([f"Sec.{filter_section}"] if filter_section else []) + ([filter_tp] if filter_tp else [])
            sub_lbl = f" · {' · '.join(sub_tags)}" if sub_tags else ""
            cells = _fill_tt_xlsx_cells(rows, all_s, m_names, t_names)
            ws_c = wb.create_sheet(_unique_sheet_name(wb, f"{j}{'_' + '_'.join(sub_tags) if sub_tags else ''}"))
            _write_xlsx_matrix_sheet(
                ws_c, institution, year,
                f"Emploi du temps – {cl.get('semestre', '')} ({j}{sub_lbl}) -- {week_label}",
                f"Filière : « {cl.get('filiere', j)} »{sub_lbl}",
                ", ".join(sorted({r["i"] for r in rows})) or "—",
                morning, afternoon, [DAY_LABELS[d] for d in DAYS_ORDER], cells,
                f"{c_name} ({c_title})", c_email,
                logo_png,
            )
        else:
            rows = [r for r in sol.get("x", []) if r.get("j") == j]
            cells = _fill_tt_xlsx_cells(rows, all_s, m_names, t_names)
            ws_c = wb.create_sheet(_unique_sheet_name(wb, j))
            _write_xlsx_matrix_sheet(
                ws_c, institution, year,
                f"Emploi du temps – {cl.get('semestre', '')} ({j}) -- {week_label}",
                f"Filière : « {cl.get('filiere', j)} »",
                ", ".join(sorted({r["i"] for r in rows})) or "—",
                morning, afternoon, [DAY_LABELS[d] for d in DAYS_ORDER], cells,
                f"{c_name} ({c_title})", c_email,
                logo_png,
            )
            # For multi-section classes (e.g. Cycle Préparatoire), also generate dedicated per-section sheets
            secs = cl.get("sections") or []
            if len(secs) > 1:
                for sec in secs:
                    sk = str(sec.get("k", ""))
                    s_rows = [r for r in rows if _match_section_tp(r, sk, None)]
                    s_cells = _fill_tt_xlsx_cells(s_rows, all_s, m_names, t_names)
                    ws_s = wb.create_sheet(_unique_sheet_name(wb, f"{j}_S{sk}"))
                    _write_xlsx_matrix_sheet(
                        ws_s, institution, year,
                        f"Emploi du temps – {cl.get('semestre', '')} ({j} · Section {sk}) -- {week_label}",
                        f"Filière : « {cl.get('filiere', j)} » · Section {sk}",
                        ", ".join(sorted({r["i"] for r in s_rows})) or "—",
                        morning, afternoon, [DAY_LABELS[d] for d in DAYS_ORDER], s_cells,
                        f"{c_name} ({c_title})", c_email,
                        logo_png,
                    )

    buf = io.BytesIO()
    wb.save(buf)
    return buf.getvalue()


def export_exams_xlsx(project_data: Dict[str, Any], solution: Dict[str, Any], pseudo: bool = False) -> bytes:
    pd, sol = pseudonymize(project_data, solution, pseudo)
    t_names = {t["id"]: t["name"] for t in pd.get("teachers", [])}
    ex_names = {e["id"]: e.get("name", e["m"]) for e in pd.get("exams", [])}
    ex_classes = {e["id"]: e.get("j", "") for e in pd.get("exams", [])}
    meta = pd.get("meta", {})
    logo_png = _decode_logo_png(meta.get("logo", ""))
    session = (pd.get("exam_sessions") or [{}])[0]

    wb = openpyxl.Workbook()
    ws_raw = wb.active
    ws_raw.title = "Calendrier Brut"
    ws_raw.append(["Date", "Début", "Fin", "Promotion", "Épreuve", "Salles & Surveillants"])
    events = sol.get("events", [])
    for ev in sorted(events, key=lambda x: (x["period"]["date"], x["period"]["start"])):
        rm_str = "; ".join(f"{r['i']} ({r['count']} ét. | {', '.join(t_names.get(t, t) for t in r.get('invigilators', []))})" for r in ev.get("rooms", []))
        ws_raw.append([ev["period"]["date"], ev["period"]["start"], ev["period"]["end"], ex_classes.get(ev["exam"], ""), ex_names.get(ev["exam"], ev["event"]), rm_str])

    dates = sorted({ev["period"]["date"] for ev in events}) or [session.get("start_date", "2027-01-18")]
    distinct_starts = sorted({(p["start"], p["end"]) for p in session.get("periods", [])}) or [("08:30", "10:30"), ("11:00", "13:00"), ("14:30", "16:30")]
    morning = [s for s in distinct_starts if int(s[0][:2]) < 13] or distinct_starts[:2]
    afternoon = [s for s in distinct_starts if int(s[0][:2]) >= 13]
    all_s = morning + afternoon

    classes_map = {c["j"]: c for c in pd.get("classes", [])}
    for j_code in sorted({ex_classes.get(ev["exam"], "") for ev in events if ex_classes.get(ev["exam"], "")}):
        c_evs = [ev for ev in events if ex_classes.get(ev["exam"]) == j_code]
        c_dates = sorted({ev["period"]["date"] for ev in c_evs}) or dates
        cells = _aggregate_exam_cells(c_evs, c_dates, all_s, ex_names)
        ws_c = wb.create_sheet(_unique_sheet_name(wb, j_code))
        fil_code = (classes_map.get(j_code) or {}).get("filiere")
        c_name, c_title, c_email = _resolve_coordinator(pd, fil_code, fallback_title="Cellule des Examens")
        _write_xlsx_matrix_sheet(
            ws_c, meta.get("institution", "Établissement Académique"), meta.get("year", "2026 / 2027"),
            f"Planning des Examens – {session.get('name', 'Session')} -- {j_code}",
            f"Promotion : « {j_code} »",
            ", ".join(sorted({r["i"] for ev in c_evs for r in ev.get("rooms", [])})) or "—",
            morning, afternoon, c_dates, cells,
            f"{c_name} ({c_title})", c_email,
            logo_png,
        )

    buf = io.BytesIO()
    wb.save(buf)
    return buf.getvalue()


def export_timetable_csv(project_data: Dict[str, Any], solution: Dict[str, Any], pseudo: bool = False) -> bytes:
    pd, sol = pseudonymize(project_data, solution, pseudo)
    t_names = {t["id"]: t["name"] for t in pd.get("teachers", [])}
    m_names = {s["m"]: s["name"] for s in pd.get("subjects", [])}

    buf = io.StringIO()
    buf.write("\ufeff")
    w = csv.writer(buf, delimiter=";")
    w.writerow(["Jour", "Début", "Fin", "Classe", "Section", "Groupe", "Type", "Module", "Enseignant(s)", "Salle"])
    for row in sorted(sol.get("x", []), key=lambda a: (DAYS_ORDER.index(a["t"]["day"]) if a["t"]["day"] in DAYS_ORDER else 9, a["t"]["start"], a["j"])):
        profs = ", ".join(t_names.get(tid, tid) for tid in row.get("n", []))
        w.writerow([
            DAY_LABELS.get(row["t"]["day"], row["t"]["day"]),
            row["t"]["start"], row["t"]["end"],
            row["j"], row["k"], row["l"], row.get("kind", "CM"),
            m_names.get(row["m"], row["m"]), profs, row["i"],
        ])
    return buf.getvalue().encode("utf-8")


def _resolve_ics_base_monday(pd: Dict[str, Any]) -> dt_mod.date:
    start_raw = (pd.get("time") or {}).get("start_date") or (pd.get("meta") or {}).get("start_date") or ""
    if isinstance(start_raw, str) and re.match(r"^\d{4}-\d{2}-\d{2}", start_raw.strip()):
        try:
            d0 = dt_mod.date.fromisoformat(start_raw.strip()[:10])
            return d0 - dt_mod.timedelta(days=d0.weekday())
        except ValueError:
            pass
    year_str = str((pd.get("meta") or {}).get("year") or "")
    m_y = re.search(r"20\d{2}", year_str)
    yr = int(m_y.group(0)) if m_y else dt_mod.date.today().year
    oct1 = dt_mod.date(yr, 10, 1)
    days_ahead = (0 - oct1.weekday()) % 7
    return oct1 + dt_mod.timedelta(days=days_ahead)


def export_timetable_ics(
    project_data: Dict[str, Any],
    solution: Dict[str, Any],
    filter_teacher: Optional[str] = None,
    filter_class: Optional[str] = None,
    filter_section: Optional[str] = None,
    filter_tp: Optional[str] = None,
    pseudo: bool = False,
) -> bytes:
    pd, sol = pseudonymize(project_data, solution, pseudo)
    t_names = {t["id"]: t["name"] for t in pd.get("teachers", [])}
    m_names = {s["m"]: s["name"] for s in pd.get("subjects", [])}
    meta = pd.get("meta") or {}
    tz = str(meta.get("timezone") or "Africa/Casablanca").strip() or "Africa/Casablanca"
    inst_slug = re.sub(r"[^a-z0-9]+", "-", str(meta.get("institution") or "plannex").lower()).strip("-") or "plannex"
    dtstamp = dt_mod.datetime.now(dt_mod.timezone.utc).strftime("%Y%m%dT%H%M%SZ")

    base_monday = _resolve_ics_base_monday(pd)
    all_days = ["MON", "TUE", "WED", "THU", "FRI", "SAT", "SUN"]
    day_offsets = {
        d: (base_monday + dt_mod.timedelta(days=idx)).strftime("%Y%m%d")
        for idx, d in enumerate(all_days)
    }

    lines = [
        "BEGIN:VCALENDAR",
        "VERSION:2.0",
        "PRODID:-//Plannex//Academic Scheduler//FR",
        f"X-WR-TIMEZONE:{tz}",
    ]
    for idx, row in enumerate(sol.get("x", [])):
        if filter_teacher and filter_teacher not in row.get("n", []):
            continue
        if filter_class and row.get("j") != filter_class:
            continue
        if filter_class and not _match_section_tp(row, filter_section, filter_tp):
            continue
        d_str = day_offsets.get(row["t"]["day"], base_monday.strftime("%Y%m%d"))
        s_str = row["t"]["start"].replace(":", "") + "00"
        e_str = row["t"]["end"].replace(":", "") + "00"
        subj = m_names.get(row["m"], row["m"])
        profs = ", ".join(t_names.get(tid, tid) for tid in row.get("n", []))
        lines.extend([
            "BEGIN:VEVENT",
            f"UID:plannex-{idx}-{row['service']}@{inst_slug}.local",
            f"DTSTAMP:{dtstamp}",
            f"DTSTART;TZID={tz}:{d_str}T{s_str}",
            f"DTEND;TZID={tz}:{d_str}T{e_str}",
            "RRULE:FREQ=WEEKLY;COUNT=14",
            f"SUMMARY:{subj} ({row.get('kind', 'CM')}) — {row['j']}",
            f"LOCATION:Salle {row['i']}",
            f"DESCRIPTION:Enseignant(s): {profs}",
            "END:VEVENT",
        ])
    lines.append("END:VCALENDAR")
    return "\r\n".join(lines).encode("utf-8")


def export_batch_zip(project_data: Dict[str, Any], tt_solution: Optional[Dict[str, Any]], ex_solution: Optional[Dict[str, Any]], pseudo: bool = False) -> bytes:
    buf = io.BytesIO()
    with zipfile.ZipFile(buf, "w", zipfile.ZIP_DEFLATED) as zf:
        if tt_solution:
            zf.writestr("edt_complet.csv", export_timetable_csv(project_data, tt_solution, pseudo))
            zf.writestr("edt_tableaux.xlsx", export_timetable_xlsx(project_data, tt_solution, pseudo))
            zf.writestr("edt_complet.ics", export_timetable_ics(project_data, tt_solution, pseudo=pseudo))
            zf.writestr("edt_global.pdf", export_timetable_pdf(project_data, tt_solution, pseudo=pseudo))
            for cl in project_data.get("classes", []):
                if not cl.get("in_internship"):
                    zf.writestr(f"edt_classes/{cl['j']}.pdf", export_timetable_pdf(project_data, tt_solution, filter_class=cl["j"], pseudo=pseudo))
                    secs = cl.get("sections") or []
                    if len(secs) > 1:
                        for sec in secs:
                            sk = str(sec.get("k", ""))
                            zf.writestr(
                                f"edt_sections/{cl['j']}_Sec{sk}.pdf",
                                export_timetable_pdf(project_data, tt_solution, filter_class=cl["j"], filter_section=sk, pseudo=pseudo),
                            )
        if ex_solution:
            zf.writestr("examens_tableaux.xlsx", export_exams_xlsx(project_data, ex_solution, pseudo))
            zf.writestr("examens_calendrier.pdf", export_exams_pdf(project_data, ex_solution, "calendar", pseudo))
            zf.writestr("examens_convocations.pdf", export_exams_pdf(project_data, ex_solution, "convocations", pseudo))
            zf.writestr("examens_emargement.pdf", export_exams_pdf(project_data, ex_solution, "seating", pseudo))
    return buf.getvalue()
