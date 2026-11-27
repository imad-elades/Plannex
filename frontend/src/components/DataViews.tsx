import React, { useState } from "react";
import {
  Download, Upload, Plus, Trash2, Building, Building2, Users, BookOpen,
  Calendar, Layers, Image as ImageIcon, ShieldAlert, Wrench,
  Accessibility, ArrowUp, ArrowDown, Star
} from "lucide-react";
import { ProjectFull } from "../types";
import { api, apiUrl } from "../api";
import { HelpTip } from "./HelpTip";

interface Props {
  section: string;
  project: ProjectFull;
  onRefresh: () => Promise<void>;
  onToast: (msg: string) => void;
}

const ALL_DAYS = ["MON", "TUE", "WED", "THU", "FRI", "SAT", "SUN"];
const DAY_FR: Record<string, string> = {
  MON: "Lun", TUE: "Mar", WED: "Mer", THU: "Jeu", FRI: "Ven", SAT: "Sam", SUN: "Dim",
};

export const DataViews: React.FC<Props> = ({ section, project, onRefresh, onToast }) => {
  const d = project.data;
  const [selectedTeacherId, setSelectedTeacherId] = useState<string>(d.teachers?.[0]?.id || "");
  const [roomFilter, setRoomFilter] = useState("all");
  const [serviceSearch, setServiceSearch] = useState("");
  const [prefSubjPick, setPrefSubjPick] = useState("");
  const [paintState, setPaintState] = useState<"1" | "2" | "0">("0");
  const [paintTarget, setPaintTarget] = useState<"availability" | "wishes">("availability");
  const [replaceExcel, setReplaceExcel] = useState(false);
  const [excelReport, setExcelReport] = useState<any[] | null>(null);

  // Student pagination & enrollment editor
  const [stuSearch, setStuSearch] = useState("");
  const [stuPage, setStuPage] = useState(0);
  const [enrStudent, setEnrStudent] = useState("");
  const [enrExam, setEnrExam] = useState("");

  // Add forms state
  const [newRoom, setNewRoom] = useState({ id: "", name: "", building: "A", types: "lecture,exam", capacity: 40, reserved_for: "", accessible_pmr: true });
  const [newCombo, setNewCombo] = useState({ id: "", rooms: "" });
  const [newEquip, setNewEquip] = useState("");
  const [newTravel, setNewTravel] = useState({ from: "A", to: "B", minutes: 5 });
  const [newForbidden, setNewForbidden] = useState({ day: "WED", from: "12:00", to: "23:59", scope: "all", note: "" });
  const [newClass, setNewClass] = useState({ j: "", filiere: "", semestre: "S1", size: 40, sections: 1, tpMax: 24, dedicated_room: "" });
  const [newCohort, setNewCohort] = useState({ id: "", size: 2, j1: "", j2: "", m2: "" });
  const [newTeacher, setNewTeacher] = useState({ id: "", name: "", status: "permanent", max_week_hours: 18, max_days: 6 });
  const [newSubject, setNewSubject] = useState({ m: "", name: "", classId: "", coef: 1 });
  const [newService, setNewService] = useState({ j: "", m: "", teacher: "", kind: "CM", H: 1, duration_min: 0, room_type: "lecture", same_room: false });
  const [newExam, setNewExam] = useState({ id: "", name: "", j: "", duration_min: 90, coef: 1, passages: 1, responsible: "" });
  const [newPeriod, setNewPeriod] = useState({ date: "2027-01-18", start: "08:30", end: "10:30" });
  const [newStudent, setNewStudent] = useState({ id: "", name: "", class_id: "", status: "normal", adjustment_factor: 1.0, pmr: false });
  const [newGrid, setNewGrid] = useState({ id: "", name: "", slots: "08:30-10:15,10:30-12:15,14:00-15:45,16:00-17:45" });

  const saveData = async (nextData: any, msg = "Modification enregistrée.") => {
    await api.put(`/api/projects/${project.id}/data`, { data: nextData });
    await onRefresh();
    onToast(msg);
  };

  const handleExcelUpload = async (e: React.ChangeEvent<HTMLInputElement>) => {
    const file = e.target.files?.[0];
    if (!file) return;
    const fd = new FormData();
    fd.append("file", file);
    try {
      const r = await api.upload(`/api/projects/${project.id}/import-excel?replace=${replaceExcel}`, fd);
      const j = await r.json().catch(() => ({}));
      if (!r.ok) {
        const det = typeof j.detail === "object" ? j.detail : { message: j.detail || "Erreur d'import Excel" };
        setExcelReport(det.report || [{ sheet: "Excel", row: 0, level: "error", message: det.message }]);
        onToast(`✕ ${det.message || "Échec de l'import Excel"}`);
        return;
      }
      setExcelReport(j.report || []);
      await onRefresh();
      onToast(`Import Excel réussi (${j.report?.length || 0} onglet(s)).`);
    } catch (err: any) {
      onToast(`✕ Erreur réseau import Excel : ${err.message}`);
    }
  };

  if (section === "institution") {
    const meta = d.meta || {};
    const updateMeta = async (field: string, val: any) => {
      if ((meta[field] ?? "") === val) return;
      const next = structuredClone(d);
      next.meta = { ...(next.meta || {}), [field]: val };
      await saveData(next, "Paramètres de l'établissement mis à jour.");
    };

    const updateTick = async (tick: number) => {
      const next = structuredClone(d);
      next.time = { ...(next.time || {}), tick_minutes: tick };
      await saveData(next, `Pas de temps du solveur : ${tick} min.`);
    };

    const handleLogoUpload = (e: React.ChangeEvent<HTMLInputElement>) => {
      const file = e.target.files?.[0];
      if (!file) return;
      const reader = new FileReader();
      reader.onload = async () => {
        const result = reader.result as string;
        // Resize cleanly on canvas if bitmap image is large so JSON stays lightweight while preserving PNG crispness
        if (result.startsWith("data:image/svg")) {
          onToast("Veuillez importer une image PNG ou JPEG pour l'intégration PDF.");
          return;
        }
        const img = new window.Image();
        img.onload = async () => {
          const maxDim = 420;
          const scale = Math.min(1, maxDim / Math.max(img.width, img.height));
          const canvas = document.createElement("canvas");
          canvas.width = Math.max(1, Math.round(img.width * scale));
          canvas.height = Math.max(1, Math.round(img.height * scale));
          const ctx = canvas.getContext("2d");
          if (ctx) {
            ctx.drawImage(img, 0, 0, canvas.width, canvas.height);
            const dataUrl = canvas.toDataURL("image/png");
            await updateMeta("logo", dataUrl);
          } else {
            await updateMeta("logo", result);
          }
        };
        img.src = result;
      };
      reader.readAsDataURL(file);
    };

    return (
      <div style={{ display: "flex", flexDirection: "column", gap: 16 }}>
        <div style={{ display: "flex", justifyContent: "space-between", alignItems: "center", flexWrap: "wrap", gap: 10 }}>
          <div>
            <h2><Building size={18} style={{ verticalAlign: "-3px" }} /> Établissement, Identité & Branding PDF (§6.1)</h2>
            <div style={{ color: "var(--ink-muted)" }}>
              Configurez le nom, le logo et les signatures de votre école utilisés dans tous les plannings exportés (PDF & Excel).
            </div>
          </div>
          <div style={{ display: "flex", gap: 8, alignItems: "center", flexWrap: "wrap" }}>
            <a className="btn" href={apiUrl("/api/excel/template")} download="modele_import.xlsx">
              <Download size={15} /> Modèle Excel (12 onglets)
            </a>
            <label className="btn btn-primary" style={{ cursor: "pointer" }}>
              <Upload size={15} /> Importer Excel
              <input type="file" accept=".xlsx" hidden onChange={handleExcelUpload} />
            </label>
          </div>
        </div>

        <div className="grid-2">
          <div className="card" style={{ display: "flex", flexDirection: "column", gap: 12 }}>
            <h3>Identité & Logo de l'établissement</h3>
            <div style={{ display: "grid", gridTemplateColumns: "1fr 130px", gap: 10 }}>
              <label>
                <div style={{ fontSize: 12, color: "var(--ink-muted)", marginBottom: 3 }}>Nom complet de l'établissement</div>
                <input type="text" style={{ width: "100%" }} key={`inst-${meta.institution}`} defaultValue={meta.institution || ""} onBlur={(e) => updateMeta("institution", e.target.value)} />
              </label>
              <label>
                <div style={{ fontSize: 12, color: "var(--ink-muted)", marginBottom: 3 }}>
                  Sigle <HelpTip text="Abréviation courte de l'établissement affichée dans les en-têtes PDF/Excel et dans la barre latérale." />
                </div>
                <input type="text" className="mono" style={{ width: "100%" }} key={`sig-${meta.sigle}`} defaultValue={meta.sigle || ""} placeholder="SIGLE" onBlur={(e) => updateMeta("sigle", e.target.value)} />
              </label>
            </div>

            <div style={{ display: "flex", gap: 14, alignItems: "center", padding: 12, borderRadius: 12, border: "1px dashed var(--border)", background: "var(--surface)" }}>
              <div style={{ width: 84, height: 84, borderRadius: 10, background: "#fff", border: "1px solid var(--border)", display: "grid", placeItems: "center", overflow: "hidden", flexShrink: 0 }}>
                {meta.logo ? (
                  <img src={meta.logo} alt="Logo" style={{ maxWidth: "100%", maxHeight: "100%", objectFit: "contain" }} />
                ) : (
                  <ImageIcon size={28} color="var(--ink-muted)" />
                )}
              </div>
              <div style={{ display: "flex", flexDirection: "column", gap: 6 }}>
                <div style={{ fontWeight: 600 }}>Logo officiel (PNG / JPG)</div>
                <div style={{ fontSize: 12, color: "var(--ink-muted)" }}>Affiché dans le bandeau crème des emplois du temps et plannings d'examens exportés.</div>
                <div style={{ display: "flex", gap: 8, flexWrap: "wrap" }}>
                  <label className="btn btn-primary" style={{ cursor: "pointer", padding: "5px 12px", fontSize: 12 }}>
                    <Upload size={13} /> {meta.logo ? "Changer le logo" : "Importer un logo"}
                    <input type="file" accept="image/png,image/jpeg,image/webp" hidden onChange={handleLogoUpload} />
                  </label>
                  {meta.logo && (
                    <button className="btn" style={{ padding: "5px 10px", fontSize: 12, color: "var(--error)" }} onClick={() => updateMeta("logo", "")}>
                      <Trash2 size={13} /> Retirer
                    </button>
                  )}
                </div>
              </div>
            </div>

            {/* Live PDF Banner Preview matching EDT TDI S5.pdf */}
            <div>
              <div style={{ fontSize: 11, color: "var(--ink-muted)", marginBottom: 4 }}>Aperçu en direct de l'en-tête PDF (modèle officiel) :</div>
              <div style={{ background: "#FCF2D6", border: "1px solid #000", borderRadius: 6, padding: "10px 14px", color: "#111", display: "grid", gridTemplateColumns: meta.logo ? "64px 1fr" : "1fr", alignItems: "center", gap: 10 }}>
                {meta.logo && <img src={meta.logo} alt="Logo aperçu" style={{ width: 60, height: 60, objectFit: "contain" }} />}
                <div style={{ textAlign: "center", lineHeight: 1.35 }}>
                  <div style={{ fontWeight: 700, fontSize: 14 }}>{meta.institution || "Établissement"}</div>
                  <div style={{ fontWeight: 700, fontSize: 12 }}>Année Universitaire : {meta.year || "2026-2027"}</div>
                  <div style={{ fontWeight: 700, fontSize: 12, color: "#D92626" }}>Emploi du temps ({meta.week_label || meta.period || "Semestre 1"})</div>
                  <div style={{ fontWeight: 700, fontSize: 12 }}>Filière : Exemple — <span style={{ color: "#D92626" }}>Salle : A1</span></div>
                </div>
              </div>
            </div>
          </div>

          <div className="card" style={{ display: "flex", flexDirection: "column", gap: 12 }}>
            <h3>Paramètres académiques & Signatures PDF</h3>
            <div className="grid-2">
              <label>
                <div style={{ fontSize: 12, color: "var(--ink-muted)", marginBottom: 3 }}>Année universitaire</div>
                <input type="text" style={{ width: "100%" }} key={`yr-${meta.year}`} defaultValue={meta.year || ""} onBlur={(e) => updateMeta("year", e.target.value)} />
              </label>
              <label>
                <div style={{ fontSize: 12, color: "var(--ink-muted)", marginBottom: 3 }}>Période / Semestre</div>
                <input type="text" style={{ width: "100%" }} key={`pr-${meta.period}`} defaultValue={meta.period || ""} onBlur={(e) => updateMeta("period", e.target.value)} />
              </label>
            </div>

            <label>
              <div style={{ fontSize: 12, color: "var(--ink-muted)", marginBottom: 3 }}>Libellé de semaine / En-tête rouge PDF</div>
              <input type="text" style={{ width: "100%" }} key={`wk-${meta.week_label}`} defaultValue={meta.week_label || ""} onBlur={(e) => updateMeta("week_label", e.target.value)} />
            </label>

            <div className="grid-3">
              <label>
                <div style={{ fontSize: 12, color: "var(--ink-muted)", marginBottom: 3 }}>Langue</div>
                <select style={{ width: "100%" }} value={meta.language || "fr"} onChange={(e) => updateMeta("language", e.target.value)}>
                  <option value="fr">Français</option>
                  <option value="en">English</option>
                </select>
              </label>
              <label>
                <div style={{ fontSize: 12, color: "var(--ink-muted)", marginBottom: 3 }}>
                  1er jour semaine <HelpTip text="Premier jour affiché dans les grilles hebdomadaires (Lundi ou Dimanche selon le calendrier)." />
                </div>
                <select style={{ width: "100%" }} value={meta.first_day || "MON"} onChange={(e) => updateMeta("first_day", e.target.value)}>
                  <option value="MON">Lundi</option>
                  <option value="SUN">Dimanche</option>
                </select>
              </label>
              <label>
                <div style={{ fontSize: 12, color: "var(--ink-muted)", marginBottom: 3 }}>
                  Granularité (tick) <HelpTip text="Pas de temps élémentaire du solveur C11 (5, 10 ou 15 min) utilisé pour aligner créneaux et durées." />
                </div>
                <select style={{ width: "100%" }} value={d.time?.tick_minutes || 15} onChange={(e) => updateTick(Number(e.target.value))}>
                  <option value={5}>5 min</option>
                  <option value={10}>10 min</option>
                  <option value={15}>15 min</option>
                </select>
              </label>
            </div>

            <label>
              <div style={{ fontSize: 12, color: "var(--ink-muted)", marginBottom: 3 }}>Fuseau horaire</div>
              <input type="text" className="mono" style={{ width: "100%" }} key={`tz-${meta.timezone}`} defaultValue={meta.timezone || "Africa/Casablanca"} onBlur={(e) => updateMeta("timezone", e.target.value)} />
            </label>

            <div className="grid-2">
              <label>
                <div style={{ fontSize: 12, color: "var(--ink-muted)", marginBottom: 3 }}>Nom coordinateur (signature PDF)</div>
                <input type="text" style={{ width: "100%" }} key={`cn-${meta.coordinator_name}`} defaultValue={meta.coordinator_name || ""} onBlur={(e) => updateMeta("coordinator_name", e.target.value)} />
              </label>
              <label>
                <div style={{ fontSize: 12, color: "var(--ink-muted)", marginBottom: 3 }}>Titre coordinateur</div>
                <input type="text" style={{ width: "100%" }} key={`ct-${meta.coordinator_title}`} defaultValue={meta.coordinator_title || ""} onBlur={(e) => updateMeta("coordinator_title", e.target.value)} />
              </label>
            </div>

            <label>
              <div style={{ fontSize: 12, color: "var(--ink-muted)", marginBottom: 3 }}>Email coordinateur</div>
              <input type="email" style={{ width: "100%" }} key={`ce-${meta.coordinator_email}`} defaultValue={meta.coordinator_email || ""} onBlur={(e) => updateMeta("coordinator_email", e.target.value)} />
            </label>

            <label>
              <div style={{ fontSize: 12, color: "var(--ink-muted)", marginBottom: 3 }}>Note de pied de page (optionnelle)</div>
              <input type="text" style={{ width: "100%" }} key={`fn-${meta.footer_note}`} defaultValue={meta.footer_note || ""} placeholder="Ex : Version officielle — Sous réserve de modification" onBlur={(e) => updateMeta("footer_note", e.target.value)} />
            </label>
          </div>
        </div>
      </div>
    );
  }

  if (section === "calendar") {
    const activeDays: string[] = d.time?.days || ["MON", "TUE", "WED", "THU", "FRI", "SAT"];
    const forbidden: any[] = d.time?.forbidden || [];
    const wedForbidden = forbidden.some((f: any) => f.day === "WED");

    const toggleDay = async (day: string) => {
      const next = structuredClone(d);
      const cur: string[] = next.time.days || [];
      const set = new Set(cur);
      if (set.has(day) && set.size > 1) set.delete(day);
      else set.add(day);
      next.time.days = ALL_DAYS.filter((x) => set.has(x));
      await saveData(next, `Jours ouvrables mis à jour (${next.time.days.join(", ")}).`);
    };

    const toggleWedPm = async (checked: boolean) => {
      const next = structuredClone(d);
      next.time.forbidden = (next.time.forbidden || []).filter((f: any) => f.day !== "WED");
      if (checked) {
        next.time.forbidden.push({ day: "WED", from: "12:00", to: "23:59", scope: "all", note: "Mercredi après-midi libre" });
      }
      await saveData(next);
    };

    const addForbidden = async () => {
      const next = structuredClone(d);
      next.time.forbidden = [...(next.time.forbidden || []), { ...newForbidden }];
      setNewForbidden({ day: "WED", from: "12:00", to: "23:59", scope: "all", note: "" });
      await saveData(next, "Créneau interdit ajouté.");
    };

    const deleteForbidden = async (idx: number) => {
      const next = structuredClone(d);
      next.time.forbidden = (next.time.forbidden || []).filter((_: any, i: number) => i !== idx);
      await saveData(next, "Créneau interdit supprimé.");
    };

    const updateGridSlots = async (gId: string, slotsText: string) => {
      const slots = slotsText.split(",").map((s) => s.trim().split("-").map((x) => x.trim())).filter((p) => p.length === 2 && p[0] && p[1]);
      if (slots.length === 0) return;
      const next = structuredClone(d);
      const g = next.time.grids.find((x: any) => x.id === gId);
      if (g) { g.slots = slots; await saveData(next, `Grille ${gId} mise à jour.`); }
    };

    const deleteGrid = async (gId: string) => {
      const next = structuredClone(d);
      next.time.grids = next.time.grids.filter((x: any) => x.id !== gId);
      await saveData(next, `Grille ${gId} supprimée.`);
    };

    const addGrid = async () => {
      if (!newGrid.id.trim()) return;
      const slots = newGrid.slots.split(",").map((s) => s.trim().split("-").map((x) => x.trim())).filter((p) => p.length === 2);
      const next = structuredClone(d);
      next.time.grids = [...(next.time.grids || []), { id: newGrid.id.trim(), name: newGrid.name.trim() || newGrid.id.trim(), slots, breaks_not_crossable: [["12:15", "14:00"]] }];
      setNewGrid({ id: "", name: "", slots: "08:30-10:15,10:30-12:15,14:00-15:45,16:00-17:45" });
      await saveData(next, "Grille horaire ajoutée.");
    };

    return (
      <div style={{ display: "flex", flexDirection: "column", gap: 16 }}>
        <div style={{ display: "flex", justifyContent: "space-between", alignItems: "center", flexWrap: "wrap", gap: 10 }}>
          <div>
            <h2><Calendar size={18} style={{ verticalAlign: "-3px" }} /> Calendrier, Jours ouvrables, Exceptions & Grilles (§6.2)</h2>
            <div style={{ color: "var(--ink-muted)" }}>Activez les jours de cours, gérez les plages bloquées et personnalisez les grilles horaires ou importez votre fichier Excel.</div>
          </div>
          <div style={{ display: "flex", gap: 8, alignItems: "center", flexWrap: "wrap" }}>
            <label style={{ display: "flex", alignItems: "center", gap: 5, fontSize: 12 }}>
              <input type="checkbox" checked={replaceExcel} onChange={(e) => setReplaceExcel(e.target.checked)} />
              Remplacer existant
            </label>
            <a className="btn" href={apiUrl("/api/excel/template")} download="modele_import.xlsx">
              <Download size={15} /> Modèle Excel (12 onglets)
            </a>
            <label className="btn btn-primary" style={{ cursor: "pointer" }}>
              <Upload size={15} /> Importer Excel
              <input type="file" accept=".xlsx" hidden onChange={handleExcelUpload} />
            </label>
          </div>
        </div>

        {excelReport && (
          <div className="card" style={{ borderLeft: "4px solid var(--primary)" }}>
            <strong>Rapport d'import Excel :</strong>
            <ul style={{ margin: "6px 0 0 18px", padding: 0, fontSize: 12 }}>
              {excelReport.map((m, i) => (
                <li key={i} style={{ color: m.level === "error" ? "var(--error)" : "var(--ink)" }}>
                  <strong>[{m.sheet}]</strong> {m.message}
                </li>
              ))}
            </ul>
          </div>
        )}

        <div className="grid-2">
          <div className="card" style={{ display: "flex", flexDirection: "column", gap: 12 }}>
            <h3>Jours ouvrables & Plages interdites (H-12)</h3>
            <div>
              <div style={{ fontSize: 12, color: "var(--ink-muted)", marginBottom: 6 }}>Jours actifs de l'établissement :</div>
              <div style={{ display: "flex", gap: 6, flexWrap: "wrap" }}>
                {ALL_DAYS.map((dy) => {
                  const on = activeDays.includes(dy);
                  return (
                    <button key={dy} className={`btn ${on ? "btn-primary" : ""}`} style={{ padding: "5px 11px", fontSize: 12 }} onClick={() => toggleDay(dy)}>
                      {DAY_FR[dy]}
                    </button>
                  );
                })}
              </div>
            </div>

            <label style={{ display: "flex", alignItems: "center", gap: 8, padding: 10, borderRadius: 10, background: "var(--surface)" }}>
              <input type="checkbox" checked={wedForbidden} onChange={(e) => toggleWedPm(e.target.checked)} />
              <span><strong>Interdire le mercredi après-midi</strong> (H-12 rapide) <HelpTip text="Contrainte dure H-12 : bloque le créneau mercredi 12h00–23h59 pour activités culturelles ou rattrapages." /></span>
            </label>

            <div>
              <div style={{ fontSize: 12, fontWeight: 600, marginBottom: 6 }}><ShieldAlert size={14} style={{ verticalAlign: "-2px" }} /> Plages bloquées / jours fériés ({forbidden.length})</div>
              <div style={{ display: "flex", gap: 6, flexWrap: "wrap", marginBottom: 8 }}>
                <select value={newForbidden.day} onChange={(e) => setNewForbidden({ ...newForbidden, day: e.target.value })}>
                  {ALL_DAYS.map((dy) => <option key={dy} value={dy}>{DAY_FR[dy]}</option>)}
                </select>
                <input type="text" value={newForbidden.from} onChange={(e) => setNewForbidden({ ...newForbidden, from: e.target.value })} style={{ width: 68 }} title="Début HH:MM" />
                <input type="text" value={newForbidden.to} onChange={(e) => setNewForbidden({ ...newForbidden, to: e.target.value })} style={{ width: 68 }} title="Fin HH:MM" />
                <select value={newForbidden.scope} onChange={(e) => setNewForbidden({ ...newForbidden, scope: e.target.value })}>
                  <option value="all">Tout</option><option value="CM">CM</option><option value="TD">TD</option><option value="TP">TP</option><option value="exams">Examens</option>
                </select>
                <input type="text" placeholder="Motif (optionnel)" value={newForbidden.note} onChange={(e) => setNewForbidden({ ...newForbidden, note: e.target.value })} style={{ flex: 1, minWidth: 110 }} />
                <button className="btn btn-primary" onClick={addForbidden}><Plus size={14} /></button>
              </div>
              <div style={{ display: "flex", flexDirection: "column", gap: 5, maxHeight: 160, overflow: "auto" }}>
                {forbidden.map((f: any, idx: number) => (
                  <div key={idx} style={{ display: "flex", justifyContent: "space-between", alignItems: "center", padding: "5px 10px", borderRadius: 8, background: "var(--surface)", fontSize: 12 }}>
                    <span><strong>{DAY_FR[f.day] || f.day}</strong> {f.from}–{f.to} <span className="pill pill-warn">{f.scope || "all"}</span> {f.note}</span>
                    <button className="btn" style={{ padding: "2px 6px" }} onClick={() => deleteForbidden(idx)}><Trash2 size={12} /></button>
                  </div>
                ))}
              </div>
            </div>
          </div>

          <div className="card">
            <h3 style={{ marginBottom: 10 }}>Grilles horaires (éditables)</h3>
            {(d.time?.grids || []).map((g: any) => (
              <div key={g.id} style={{ marginBottom: 10, padding: 10, border: "1px solid var(--border)", borderRadius: 10 }}>
                <div style={{ display: "flex", justifyContent: "space-between", alignItems: "center", marginBottom: 6 }}>
                  <strong>{g.name || g.id} <span className="mono" style={{ fontSize: 11 }}>({g.id})</span></strong>
                  <button className="btn" style={{ padding: "2px 6px" }} onClick={() => deleteGrid(g.id)} title="Supprimer grille"><Trash2 size={12} /></button>
                </div>
                <input
                  type="text"
                  className="mono"
                  aria-label={`Créneaux de la grille ${g.id}`}
                  style={{ width: "100%", fontSize: 12 }}
                  defaultValue={(g.slots || []).map((sl: string[]) => `${sl[0]}-${sl[1]}`).join(", ")}
                  onBlur={(e) => updateGridSlots(g.id, e.target.value)}
                />
              </div>
            ))}
            <div style={{ display: "flex", gap: 6, flexWrap: "wrap", marginTop: 10 }}>
              <input type="text" placeholder="Code grille (ex: G_SOIR)" aria-label="Code nouvelle grille" value={newGrid.id} onChange={(e) => setNewGrid({ ...newGrid, id: e.target.value })} style={{ width: 140 }} />
              <input type="text" placeholder="Créneaux (08:30-10:15,...)" aria-label="Créneaux nouvelle grille" value={newGrid.slots} onChange={(e) => setNewGrid({ ...newGrid, slots: e.target.value })} style={{ flex: 1 }} />
              <button className="btn btn-primary" onClick={addGrid}><Plus size={14} /> Grille</button>
            </div>
          </div>
        </div>
      </div>
    );
  }

  if (section === "rooms") {
    const rooms = d.rooms || [];
    const combos = d.room_combinations || [];
    const buildings = d.buildings || [];
    const equipList: any[] = d.equipment || [];
    const travelList: any[] = Array.isArray(d.travel_minutes) ? d.travel_minutes : [];
    const filtered = rooms.filter((r: any) => roomFilter === "all" || r.building === roomFilter);
    const totalSeats = rooms.filter((r: any) => r.active !== false).reduce((acc: number, r: any) => acc + (r.capacity || 0), 0);

    const addRoom = async () => {
      if (!newRoom.id.trim()) return;
      const next = structuredClone(d);
      next.buildings = next.buildings || [];
      if (!next.buildings.some((b: any) => b.id === newRoom.building)) {
        next.buildings.push({ id: newRoom.building, name: `Bloc ${newRoom.building}` });
      }
      next.rooms.push({
        id: newRoom.id.trim(), name: newRoom.name.trim() || newRoom.id.trim(), building: newRoom.building,
        types: newRoom.types.split(",").map((x) => x.trim()).filter(Boolean),
        capacity: Number(newRoom.capacity) || 40, exam_capacity: Math.floor((Number(newRoom.capacity) || 40) / 2),
        equipment: {}, accessible_pmr: newRoom.accessible_pmr, reserved_for: newRoom.reserved_for.trim() || null, active: true, cost: 0,
      });
      setNewRoom({ id: "", name: "", building: "A", types: "lecture,exam", capacity: 40, reserved_for: "", accessible_pmr: true });
      await saveData(next, "Salle ajoutée.");
    };

    const editRoom = async (rid: string, field: string, value: any) => {
      const next = structuredClone(d);
      const rm = next.rooms.find((r: any) => r.id === rid);
      if (!rm) return;
      rm[field] = value;
      if (field === "building" && !next.buildings.some((b: any) => b.id === value)) {
        next.buildings.push({ id: value, name: `Bloc ${value}` });
      }
      await saveData(next, `Salle ${rid} mise à jour.`);
    };

    const deleteRoom = async (rid: string) => {
      const impClasses = (d.classes || []).filter((c: any) => c.dedicated_room === rid).map((c: any) => `Classe attitrée ${c.j}`);
      const impCombos = (d.room_combinations || []).filter((c: any) => (c.rooms || []).includes(rid)).map((c: any) => `Combinaison ${c.id}`);
      const impTeachers = (d.teachers || []).filter((t: any) => t.preferred_room === rid).map((t: any) => `Préf. prof ${t.name}`);
      const impLocks = (d.locks || []).filter((lk: any) => lk.room === rid).map((lk: any) => `Verrou ${lk.service}`);
      const affected = [...impClasses, ...impCombos, ...impTeachers, ...impLocks];
      if (affected.length > 0 && !window.confirm(`La salle ${rid} est référencée par ${affected.length} élément(s) :\n- ${affected.join("\n- ")}\n\nSupprimer la salle et nettoyer ces références ?`)) {
        return;
      }
      const next = structuredClone(d);
      next.rooms = next.rooms.filter((r: any) => r.id !== rid);
      (next.classes || []).forEach((c: any) => { if (c.dedicated_room === rid) c.dedicated_room = null; });
      (next.teachers || []).forEach((t: any) => { if (t.preferred_room === rid) t.preferred_room = null; });
      next.room_combinations = (next.room_combinations || []).filter((c: any) => !(c.rooms || []).includes(rid));
      next.locks = (next.locks || []).filter((lk: any) => lk.room !== rid);
      await saveData(next, `Salle ${rid} supprimée (références nettoyées).`);
    };

    const addCombo = async () => {
      if (!newCombo.id.trim() || !newCombo.rooms.trim()) return;
      const next = structuredClone(d);
      next.room_combinations = next.room_combinations || [];
      next.room_combinations.push({
        id: newCombo.id.trim(),
        rooms: newCombo.rooms.split(",").map((x) => x.trim()).filter(Boolean),
      });
      setNewCombo({ id: "", rooms: "" });
      await saveData(next, "Salle combinée ajoutée.");
    };

    const deleteCombo = async (cid: string) => {
      const next = structuredClone(d);
      next.room_combinations = (next.room_combinations || []).filter((c: any) => c.id !== cid);
      await saveData(next, "Salle combinée supprimée.");
    };

    const addEquip = async () => {
      const code = newEquip.trim().toUpperCase();
      if (!code) return;
      const next = structuredClone(d);
      next.equipment = next.equipment || [];
      if (!next.equipment.some((x: any) => (typeof x === "string" ? x : x.id) === code)) {
        next.equipment.push({ id: code, name: code, countable: false });
      }
      setNewEquip("");
      await saveData(next, `Équipement ${code} ajouté.`);
    };

    const deleteEquip = async (code: string) => {
      const next = structuredClone(d);
      next.equipment = (next.equipment || []).filter((x: any) => (typeof x === "string" ? x : x.id) !== code);
      await saveData(next);
    };

    const saveTravelPair = async () => {
      if (!newTravel.from || !newTravel.to || newTravel.from === newTravel.to) return;
      const next = structuredClone(d);
      const list = Array.isArray(next.travel_minutes) ? next.travel_minutes : [];
      const [a, b] = [newTravel.from.trim(), newTravel.to.trim()].sort();
      const filteredTravel = list.filter((tr: any) => {
        const [x, y] = [tr[0], tr[1]].sort();
        return !(x === a && y === b);
      });
      filteredTravel.push([a, b, Number(newTravel.minutes)]);
      next.travel_minutes = filteredTravel;
      await saveData(next, `Trajet ${a} ↔ ${b} = ${newTravel.minutes} min.`);
    };

    return (
      <div style={{ display: "flex", flexDirection: "column", gap: 16 }}>
        <div style={{ display: "flex", justifyContent: "space-between", alignItems: "center", flexWrap: "wrap", gap: 10 }}>
          <div>
            <h2>Salles, Blocs, Équipements & Salles combinées (§6.3–6.4)</h2>
            <div style={{ color: "var(--ink-muted)" }}>
              {rooms.filter((r: any) => r.active !== false).length} salles actives · Capacité totale {totalSeats} places · {combos.length} combinaisons
            </div>
          </div>
          <select value={roomFilter} onChange={(e) => setRoomFilter(e.target.value)}>
            <option value="all">Tous les blocs</option>
            {buildings.map((b: any) => <option key={b.id} value={b.id}>{b.name || b.id}</option>)}
          </select>
        </div>

        <div className="card" style={{ display: "flex", gap: 8, flexWrap: "wrap", alignItems: "flex-end" }}>
          <label><div style={{ fontSize: 11, color: "var(--ink-muted)" }}>Code salle</div><input type="text" placeholder="ex: B01" value={newRoom.id} onChange={(e) => setNewRoom({ ...newRoom, id: e.target.value })} style={{ width: 90 }} /></label>
          <label><div style={{ fontSize: 11, color: "var(--ink-muted)" }}>Nom</div><input type="text" placeholder="Libellé" value={newRoom.name} onChange={(e) => setNewRoom({ ...newRoom, name: e.target.value })} style={{ width: 130 }} /></label>
          <label><div style={{ fontSize: 11, color: "var(--ink-muted)" }}>Bloc</div><input type="text" placeholder="A" value={newRoom.building} onChange={(e) => setNewRoom({ ...newRoom, building: e.target.value })} style={{ width: 60 }} /></label>
          <label><div style={{ fontSize: 11, color: "var(--ink-muted)" }}>Types (virgules)</div><input type="text" value={newRoom.types} onChange={(e) => setNewRoom({ ...newRoom, types: e.target.value })} style={{ width: 160 }} /></label>
          <label><div style={{ fontSize: 11, color: "var(--ink-muted)" }}>Capacité</div><input type="number" value={newRoom.capacity} onChange={(e) => setNewRoom({ ...newRoom, capacity: Number(e.target.value) })} style={{ width: 70 }} /></label>
          <label><div style={{ fontSize: 11, color: "var(--ink-muted)" }}>Réservée à</div><input type="text" placeholder="Filière/opt." value={newRoom.reserved_for} onChange={(e) => setNewRoom({ ...newRoom, reserved_for: e.target.value })} style={{ width: 95 }} /></label>
          <label style={{ display: "flex", alignItems: "center", gap: 4, fontSize: 12, paddingBottom: 6 }}>
            <input type="checkbox" checked={newRoom.accessible_pmr} onChange={(e) => setNewRoom({ ...newRoom, accessible_pmr: e.target.checked })} /> PMR
          </label>
          <button className="btn btn-primary" onClick={addRoom}><Plus size={14} /> Ajouter salle</button>
        </div>

        <div className="grid-2">
          {/* Combined rooms section (H-23) */}
          <div className="card">
            <h3 style={{ marginBottom: 8 }}>Salles virtuelles combinées (H-23)</h3>
            <div style={{ display: "flex", gap: 8, flexWrap: "wrap", alignItems: "center", marginBottom: 10 }}>
              <input type="text" placeholder="Code combiné (ex: A11+A12)" value={newCombo.id} onChange={(e) => setNewCombo({ ...newCombo, id: e.target.value })} style={{ width: 170 }} />
              <input type="text" placeholder="Salles (ex: A11, A12)" value={newCombo.rooms} onChange={(e) => setNewCombo({ ...newCombo, rooms: e.target.value })} style={{ flex: 1, minWidth: 130 }} />
              <button className="btn btn-primary" onClick={addCombo}><Plus size={14} /> Combiner</button>
            </div>
            <div style={{ display: "flex", gap: 8, flexWrap: "wrap" }}>
              {combos.map((c: any) => (
                <div key={c.id} className="pill pill-info" style={{ gap: 8, padding: "5px 12px" }}>
                  <strong className="mono">{c.id}</strong> ({(c.rooms || []).join(" + ")})
                  <button style={{ border: 0, background: "transparent", cursor: "pointer", color: "var(--error)" }} onClick={() => deleteCombo(c.id)} title="Supprimer">×</button>
                </div>
              ))}
            </div>
          </div>

          {/* Equipment catalog & Inter-building travel time */}
          <div className="card" style={{ display: "flex", flexDirection: "column", gap: 10 }}>
            <h3><Wrench size={15} /> Équipements & Temps de trajet entre blocs</h3>
            <div style={{ display: "flex", gap: 6, flexWrap: "wrap", alignItems: "center" }}>
              <input type="text" placeholder="Nouvel équip. (ex: VISIO)" value={newEquip} onChange={(e) => setNewEquip(e.target.value)} style={{ width: 160 }} />
              <button className="btn btn-primary" onClick={addEquip}><Plus size={13} /></button>
              {equipList.map((eq: any) => {
                const code = typeof eq === "string" ? eq : eq.id;
                const label = typeof eq === "string" ? eq : (eq.name ? `${eq.id}` : eq.id);
                return (
                  <span key={code} className="pill pill-ok mono" style={{ gap: 5 }} title={typeof eq === "string" ? eq : eq.name}>
                    {label} <button style={{ border: 0, background: "transparent", cursor: "pointer", color: "var(--error)" }} onClick={() => deleteEquip(code)}>×</button>
                  </span>
                );
              })}
            </div>
            <div style={{ display: "flex", gap: 6, flexWrap: "wrap", alignItems: "center", paddingTop: 6, borderTop: "1px solid var(--border)" }}>
              <span style={{ fontSize: 12, color: "var(--ink-muted)" }}>Trajet inter-blocs :</span>
              <input type="text" value={newTravel.from} onChange={(e) => setNewTravel({ ...newTravel, from: e.target.value })} style={{ width: 46 }} />
              <span>↔</span>
              <input type="text" value={newTravel.to} onChange={(e) => setNewTravel({ ...newTravel, to: e.target.value })} style={{ width: 46 }} />
              <input type="number" value={newTravel.minutes} onChange={(e) => setNewTravel({ ...newTravel, minutes: Number(e.target.value) })} style={{ width: 58 }} /> min
              <button className="btn" onClick={saveTravelPair}>Appliquer</button>
              <div style={{ display: "flex", gap: 6, flexWrap: "wrap", width: "100%", fontSize: 11, color: "var(--ink-muted)" }}>
                {travelList.map((tr: any) => (
                  <span key={`${tr[0]}-${tr[1]}`} className="mono" style={{ background: "var(--surface)", padding: "2px 7px", borderRadius: 6 }}>{tr[0]}↔{tr[1]}: {tr[2]}m</span>
                ))}
              </div>
            </div>
          </div>
        </div>

        <div className="grid-2">
          {buildings.map((b: any) => {
            const bRooms = rooms.filter((r: any) => r.building === b.id);
            return (
              <div key={b.id} className="card">
                <h3 style={{ marginBottom: 10 }}><Building2 size={15} /> {b.name || `Bloc ${b.id}`} ({bRooms.length})</h3>
                <div style={{ display: "flex", flexWrap: "wrap", gap: 8 }}>
                  {bRooms.map((r: any) => (
                    <div key={r.id} style={{ minWidth: Math.max(92, Math.min(185, (r.capacity || 24) * 1.4)), padding: "8px 10px", borderRadius: 10, border: "1px solid var(--border)", background: r.active === false ? "var(--error-bg)" : "var(--surface)", opacity: r.active === false ? 0.65 : 1 }}>
                      <div style={{ display: "flex", alignItems: "center", justifyContent: "space-between", gap: 6, fontWeight: 700, fontSize: 13 }}>
                        <span>{r.id}</span>
                        {r.accessible_pmr !== false && (
                          <span className="pmr-badge" title="Accessible PMR (Personnes à Mobilité Réduite)">
                            <Accessibility size={11} /> PMR
                          </span>
                        )}
                      </div>
                      <div className="mono" style={{ fontSize: 11, color: "var(--ink-muted)" }}>{r.capacity} pl. (ex: {r.exam_capacity})</div>
                      <div style={{ fontSize: 10, color: "var(--primary)" }}>{(r.types || []).join(", ")}</div>
                    </div>
                  ))}
                </div>
              </div>
            );
          })}
        </div>

        <div className="card" style={{ overflowX: "auto" }}>
          <table>
            <thead>
              <tr>
                <th>Code</th>
                <th>Nom</th>
                <th>Bloc</th>
                <th>Types (virgules)</th>
                <th>Cap. cours <HelpTip text="Nombre maximal de places assises pour les enseignements (CM/TD/TP)." /></th>
                <th>Cap. exam <HelpTip text="Capacité réduite en examen (en général 50 % avec espacement 1 place sur 2)." /></th>
                <th>Réservée <HelpTip text="Code de la filière/classe à laquelle cette salle est réservée en priorité." /></th>
                <th>PMR <HelpTip text="Personne à Mobilité Réduite : indique si la salle est accessible sans escalier (rampe/ascenseur) pour H-22." /></th>
                <th>Active <HelpTip text="Décochez pour mettre la salle hors-service (travaux ou indisponible) sans la supprimer." /></th>
                <th></th>
              </tr>
            </thead>
            <tbody>
              {filtered.map((r: any) => (
                <tr key={r.id}>
                  <td className="mono" style={{ fontWeight: 700 }}>{r.id}</td>
                  <td><input type="text" defaultValue={r.name} onBlur={(e) => e.target.value !== r.name && editRoom(r.id, "name", e.target.value)} style={{ width: 150 }} /></td>
                  <td><input type="text" defaultValue={r.building} onBlur={(e) => e.target.value !== r.building && editRoom(r.id, "building", e.target.value)} style={{ width: 55 }} /></td>
                  <td><input type="text" defaultValue={(r.types || []).join(",")} onBlur={(e) => editRoom(r.id, "types", e.target.value.split(",").map((x) => x.trim()).filter(Boolean))} style={{ width: 140 }} /></td>
                  <td><input type="number" defaultValue={r.capacity} onBlur={(e) => Number(e.target.value) !== r.capacity && editRoom(r.id, "capacity", Number(e.target.value))} style={{ width: 65 }} /></td>
                  <td><input type="number" defaultValue={r.exam_capacity} onBlur={(e) => Number(e.target.value) !== r.exam_capacity && editRoom(r.id, "exam_capacity", Number(e.target.value))} style={{ width: 65 }} /></td>
                  <td><input type="text" defaultValue={r.reserved_for || ""} placeholder="—" onBlur={(e) => (e.target.value || null) !== (r.reserved_for || null) && editRoom(r.id, "reserved_for", e.target.value.trim() || null)} style={{ width: 80 }} /></td>
                  <td><input type="checkbox" checked={r.accessible_pmr !== false} onChange={(e) => editRoom(r.id, "accessible_pmr", e.target.checked)} /></td>
                  <td><input type="checkbox" checked={r.active !== false} onChange={(e) => editRoom(r.id, "active", e.target.checked)} /></td>
                  <td><button className="btn" onClick={() => deleteRoom(r.id)} title="Supprimer"><Trash2 size={13} /></button></td>
                </tr>
              ))}
            </tbody>
          </table>
        </div>
      </div>
    );
  }

  if (section === "formations") {
    const grids = d.time?.grids || [];
    const subjects = d.subjects || [];
    const rooms = d.rooms || [];

    const addClass = async () => {
      if (!newClass.j.trim()) return;
      const next = structuredClone(d);
      const nSec = Math.max(1, newClass.sections);
      const secSz = Math.max(1, Math.floor(newClass.size / nSec));
      const tpMax = Math.max(1, newClass.tpMax || 24);
      const nTp = Math.max(1, Math.ceil(secSz / tpMax));
      const sections = Array.from({ length: nSec }, (_, si) => ({
        k: String(si + 1), size: secSz,
        tp_groups: Array.from({ length: nTp }, (__, gi) => ({ l: `G${gi + 1}`, size: Math.ceil(secSz / nTp) })),
      }));
      next.classes.push({
        j: newClass.j.trim(), filiere: newClass.filiere.trim() || newClass.j.split("_")[0],
        semestre: newClass.semestre, size: Number(newClass.size) || 40,
        grid: grids[0]?.id || "G_DEFAULT", dedicated_room: newClass.dedicated_room || null, in_internship: false, sections,
      });
      setNewClass({ j: "", filiere: "", semestre: "S1", size: 40, sections: 1, tpMax: 24, dedicated_room: "" });
      await saveData(next, "Classe et groupes TP créés.");
    };

    const editClass = async (jCode: string, field: string, value: any) => {
      const next = structuredClone(d);
      const cl = next.classes.find((c: any) => c.j === jCode);
      if (!cl) return;
      cl[field] = value;
      await saveData(next, `Classe ${jCode} mise à jour.`);
    };

    const resplitClass = async (jCode: string, nSec: number, tpMax: number) => {
      const next = structuredClone(d);
      const cl = next.classes.find((c: any) => c.j === jCode);
      if (!cl) return;
      const secSz = Math.max(1, Math.floor(cl.size / Math.max(1, nSec)));
      const nTp = Math.max(1, Math.ceil(secSz / Math.max(1, tpMax)));
      cl.sections = Array.from({ length: Math.max(1, nSec) }, (_, si) => ({
        k: String(si + 1), size: secSz,
        tp_groups: Array.from({ length: nTp }, (__, gi) => ({ l: `G${gi + 1}`, size: Math.ceil(secSz / nTp) })),
      }));
      await saveData(next, `Sections & TP de ${jCode} recalculés.`);
    };

    const addTpGroup = async (jCode: string, secK: string) => {
      const next = structuredClone(d);
      const cl = next.classes.find((c: any) => c.j === jCode);
      const sec = cl?.sections?.find((s: any) => s.k === secK);
      if (!sec) return;
      sec.tp_groups = sec.tp_groups || [];
      sec.tp_groups.push({ l: `G${sec.tp_groups.length + 1}`, size: Math.max(10, Math.round(sec.size / (sec.tp_groups.length + 1))) });
      await saveData(next, `Groupe TP ajouté à ${jCode} sec.${secK}.`);
    };

    const deleteTpGroup = async (jCode: string, secK: string, lCode: string) => {
      const next = structuredClone(d);
      const cl = next.classes.find((c: any) => c.j === jCode);
      const sec = cl?.sections?.find((s: any) => s.k === secK);
      if (!sec) return;
      sec.tp_groups = (sec.tp_groups || []).filter((g: any) => g.l !== lCode);
      await saveData(next);
    };

    const deleteClass = async (jCode: string) => {
      const impServices = (d.services || []).filter((s: any) => s.j === jCode).map((s: any) => `Service ${s.id}`);
      const impExams = (d.exams || []).filter((e: any) => e.j === jCode).map((e: any) => `Épreuve ${e.id}`);
      const impCohorts = (d.cohorts || []).filter((co: any) => (co.follows || []).some((f: any) => f.j === jCode)).map((co: any) => `Cohorte ${co.id}`);
      const impStuCount = (d.students || []).filter((st: any) => st.class_id === jCode).length;
      const affected = [...impServices, ...impExams, ...impCohorts, ...(impStuCount > 0 ? [`${impStuCount} étudiant(s)`] : [])];
      if (affected.length > 0 && !window.confirm(`La classe ${jCode} impacte ${affected.length} élément(s) :\n- ${affected.slice(0, 12).join("\n- ")}${affected.length > 12 ? "\n..." : ""}\n\nSupprimer la classe et toutes ses dépendances associées ?`)) {
        return;
      }
      const next = structuredClone(d);
      const delSrvIds = new Set((next.services || []).filter((s: any) => s.j === jCode).map((s: any) => s.id));
      const delExamIds = new Set((next.exams || []).filter((e: any) => e.j === jCode).map((e: any) => e.id));
      const delStuIds = new Set((next.students || []).filter((st: any) => st.class_id === jCode).map((st: any) => st.id));
      next.classes = next.classes.filter((c: any) => c.j !== jCode);
      next.services = (next.services || []).filter((s: any) => s.j !== jCode);
      next.locks = (next.locks || []).filter((lk: any) => !delSrvIds.has(lk.service));
      next.links = (next.links || []).filter((lk: any) => !delSrvIds.has(lk.a?.service) && !delSrvIds.has(lk.b?.service));
      next.exams = (next.exams || []).filter((e: any) => e.j !== jCode);
      next.students = (next.students || []).filter((st: any) => st.class_id !== jCode);
      next.enrollments = (next.enrollments || []).filter((en: any) => !delExamIds.has(en.item) && !delStuIds.has(en.student));
      next.cohorts = (next.cohorts || []).filter((co: any) => !(co.follows || []).some((f: any) => f.j === jCode));
      await saveData(next, `Classe ${jCode} et ses dépendances supprimées.`);
    };

    const addCohort = async () => {
      if (!newCohort.id.trim() || !newCohort.j1 || !newCohort.j2) return;
      const next = structuredClone(d);
      next.cohorts = next.cohorts || [];
      next.cohorts.push({
        id: newCohort.id.trim(), size: Number(newCohort.size) || 2,
        follows: [{ j: newCohort.j1, k: "1", l: "G1" }, { j: newCohort.j2, k: "*", l: "*", ...(newCohort.m2 ? { m: newCohort.m2 } : {}) }],
      });
      setNewCohort({ id: "", size: 2, j1: "", j2: "", m2: "" });
      await saveData(next, "Cohorte AJAC ajoutée.");
    };

    const deleteCohort = async (cid: string) => {
      const next = structuredClone(d);
      next.cohorts = next.cohorts.filter((c: any) => c.id !== cid);
      await saveData(next, "Cohorte supprimée.");
    };

    const j2Subjects = subjects.filter((s: any) => !newCohort.j2 || (s.classes || []).includes(newCohort.j2));
    const filiereList = Array.from(
      new Set([
        ...(d.classes || []).map((c: any) => c.filiere || String(c.j).split("_")[0]).filter(Boolean),
        ...Object.keys(d.filiere_coordinators || {}),
      ])
    ).sort();

    const updateFiliereCoord = async (fil: string, field: "name" | "title" | "email", value: string) => {
      const next = structuredClone(d);
      next.filiere_coordinators = next.filiere_coordinators || {};
      next.filiere_coordinators[fil] = {
        name: "",
        title: `Coordinateur de la filière ${fil}`,
        email: "",
        ...(next.filiere_coordinators[fil] || {}),
        [field]: value,
      };
      await saveData(next, `Coordonnateur de ${fil} mis à jour.`);
    };

    return (
      <div style={{ display: "flex", flexDirection: "column", gap: 16 }}>
        <div>
          <h2>Arbre des formations, Salles attitrées (H-28), Stages PFE & Cohortes AJAC (§6.5)</h2>
          <div style={{ color: "var(--ink-muted)" }}>
            Modifiez effectifs, grilles, salles attitrées, groupes TP ou cochez <strong>Stage PFE</strong> sur une promotion (ex. S6) pour libérer ses salles.
          </div>
        </div>

        <div className="card" style={{ display: "flex", gap: 8, flexWrap: "wrap", alignItems: "flex-end" }}>
          <label><div style={{ fontSize: 11, color: "var(--ink-muted)" }}>Code classe</div><input type="text" placeholder="INFO_S1" value={newClass.j} onChange={(e) => setNewClass({ ...newClass, j: e.target.value })} style={{ width: 105 }} /></label>
          <label><div style={{ fontSize: 11, color: "var(--ink-muted)" }}>Filière</div><input type="text" placeholder="INFO" value={newClass.filiere} onChange={(e) => setNewClass({ ...newClass, filiere: e.target.value })} style={{ width: 85 }} /></label>
          <label><div style={{ fontSize: 11, color: "var(--ink-muted)" }}>Semestre</div><input type="text" placeholder="S1" value={newClass.semestre} onChange={(e) => setNewClass({ ...newClass, semestre: e.target.value })} style={{ width: 58 }} /></label>
          <label><div style={{ fontSize: 11, color: "var(--ink-muted)" }}>Effectif</div><input type="number" value={newClass.size} onChange={(e) => setNewClass({ ...newClass, size: Number(e.target.value) })} style={{ width: 65 }} /></label>
          <label><div style={{ fontSize: 11, color: "var(--ink-muted)" }}>Sections</div><input type="number" value={newClass.sections} onChange={(e) => setNewClass({ ...newClass, sections: Number(e.target.value) })} style={{ width: 60 }} /></label>
          <label><div style={{ fontSize: 11, color: "var(--ink-muted)" }}>Max/TP</div><input type="number" value={newClass.tpMax} onChange={(e) => setNewClass({ ...newClass, tpMax: Number(e.target.value) })} style={{ width: 60 }} /></label>
          <label>
            <div style={{ fontSize: 11, color: "var(--ink-muted)" }}>
              Salle attitrée <HelpTip text="Contrainte H-28 : salle fixe attribuée à cette filière (Cycle Ingénieur) pour tous ses cours/TD compatibles." />
            </div>
            <select value={newClass.dedicated_room} onChange={(e) => setNewClass({ ...newClass, dedicated_room: e.target.value })}>
              <option value="">Aucune</option>
              {rooms.map((r: any) => <option key={r.id} value={r.id}>{r.id}</option>)}
            </select>
          </label>
          <button className="btn btn-primary" onClick={addClass}><Plus size={14} /> Découper & Ajouter</button>
        </div>

        <div className="grid-2">
          <div className="card">
            <h3 style={{ marginBottom: 10 }}>
              <Layers size={15} /> Classes & Sections ({(d.classes || []).length}){" "}
              <HelpTip text="Chaque classe regroupe sections (CM/TD) et groupes TP (≤ 24). Cochez Stage PFE pour exclure la promo (ex: S6) et libérer sa salle." />
            </h3>
            <div style={{ display: "flex", flexDirection: "column", gap: 10, maxHeight: 580, overflow: "auto" }}>
              {(d.classes || []).map((c: any) => (
                <div key={c.j} style={{ padding: 10, border: "1px solid var(--border)", borderRadius: 10, background: c.in_internship ? "var(--success-bg)" : undefined }}>
                  <div style={{ display: "flex", justifyContent: "space-between", alignItems: "center", flexWrap: "wrap", gap: 6 }}>
                    <div>
                      <strong>{c.j}</strong> <span className="mono" style={{ fontSize: 11, color: "var(--ink-muted)" }}>({c.semestre || "—"})</span>
                    </div>
                    <div style={{ display: "flex", gap: 6, alignItems: "center", flexWrap: "wrap" }}>
                      <input type="number" defaultValue={c.size} onBlur={(e) => Number(e.target.value) !== c.size && editClass(c.j, "size", Number(e.target.value))} style={{ width: 58 }} title="Effectif" />
                      <select value={c.grid} onChange={(e) => editClass(c.j, "grid", e.target.value)} title="Grille horaire">
                        {grids.map((g: any) => <option key={g.id} value={g.id}>{g.id}</option>)}
                      </select>
                      <select value={c.dedicated_room || ""} onChange={(e) => editClass(c.j, "dedicated_room", e.target.value || null)} title="Salle attitrée (H-28)">
                        <option value="">Salle: auto</option>
                        {rooms.map((r: any) => <option key={r.id} value={r.id}>Attitrée: {r.id}</option>)}
                      </select>
                      <button className="btn" style={{ padding: "3px 8px", fontSize: 11 }} onClick={() => resplitClass(c.j, (c.sections || []).length || 1, 24)} title="Recalculer groupes TP (≤ 24)">
                        TP ≤24
                      </button>
                      <label style={{ display: "flex", alignItems: "center", gap: 4, fontSize: 12 }}>
                        <input type="checkbox" checked={!!c.in_internship} onChange={(e) => editClass(c.j, "in_internship", e.target.checked)} />
                        Stage PFE <HelpTip text="Projet de Fin d'Études (semestre S6) : désactive la planification en salle de la classe pour libérer des locaux." />
                      </label>
                      <button className="btn" style={{ padding: "3px 6px" }} onClick={() => deleteClass(c.j)}><Trash2 size={12} /></button>
                    </div>
                  </div>
                  {c.in_internship ? (
                    <div style={{ fontSize: 12, color: "var(--success)", fontWeight: 600, marginTop: 4 }}>
                      ✓ En stage PFE — aucune séance/examen en salle (salles libérées)
                    </div>
                  ) : (
                    <div style={{ marginTop: 6, display: "flex", flexDirection: "column", gap: 4 }}>
                      {(c.sections || []).map((s: any) => (
                        <div key={s.k} style={{ fontSize: 12, color: "var(--ink-muted)", paddingLeft: 10, borderLeft: "2px solid var(--primary)", display: "flex", gap: 6, flexWrap: "wrap", alignItems: "center" }}>
                          <strong>Sec.{s.k} ({s.size}) :</strong>
                          {(s.tp_groups || []).map((g: any) => (
                            <span key={g.l} className="pill pill-info" style={{ fontSize: 11, padding: "1px 7px" }}>
                              {g.l} ({g.size})
                              <button style={{ border: 0, background: "transparent", cursor: "pointer", color: "var(--error)", padding: 0, marginLeft: 3 }} onClick={() => deleteTpGroup(c.j, s.k, g.l)}>×</button>
                            </span>
                          ))}
                          <button className="btn" style={{ padding: "1px 6px", fontSize: 11 }} onClick={() => addTpGroup(c.j, s.k)}>+ TP</button>
                        </div>
                      ))}
                    </div>
                  )}
                </div>
              ))}
            </div>
          </div>

          <div className="card">
            <h3 style={{ marginBottom: 10 }}>
              Cohortes AJAC ({(d.cohorts || []).length}){" "}
              <HelpTip text="AJAC (Ajourné Autorisé à Continuer) : étudiants inscrits à la fois en année N et à un ou plusieurs modules de N-1, sans chevauchement horaire." />
            </h3>
            <div style={{ display: "flex", gap: 6, flexWrap: "wrap", marginBottom: 12, alignItems: "flex-end" }}>
              <label><div style={{ fontSize: 10, color: "var(--ink-muted)" }}>ID cohorte</div><input type="text" placeholder="AJAC_1" value={newCohort.id} onChange={(e) => setNewCohort({ ...newCohort, id: e.target.value })} style={{ width: 95 }} /></label>
              <label><div style={{ fontSize: 10, color: "var(--ink-muted)" }}>Nb</div><input type="number" value={newCohort.size} onChange={(e) => setNewCohort({ ...newCohort, size: Number(e.target.value) })} style={{ width: 50 }} /></label>
              <label>
                <div style={{ fontSize: 10, color: "var(--ink-muted)" }}>Classe N</div>
                <select value={newCohort.j1} onChange={(e) => setNewCohort({ ...newCohort, j1: e.target.value })}>
                  <option value="">Choisir...</option>
                  {(d.classes || []).map((c: any) => <option key={c.j} value={c.j}>{c.j}</option>)}
                </select>
              </label>
              <label>
                <div style={{ fontSize: 10, color: "var(--ink-muted)" }}>Classe N-1</div>
                <select value={newCohort.j2} onChange={(e) => setNewCohort({ ...newCohort, j2: e.target.value, m2: "" })}>
                  <option value="">Choisir...</option>
                  {(d.classes || []).map((c: any) => <option key={c.j} value={c.j}>{c.j}</option>)}
                </select>
              </label>
              <label>
                <div style={{ fontSize: 10, color: "var(--ink-muted)" }}>Module N-1</div>
                <select value={newCohort.m2} onChange={(e) => setNewCohort({ ...newCohort, m2: e.target.value })} style={{ maxWidth: 160 }}>
                  <option value="">Tous / au choix</option>
                  {j2Subjects.map((s: any) => <option key={s.m} value={s.m}>{s.name}</option>)}
                </select>
              </label>
              <button className="btn btn-primary" onClick={addCohort}><Plus size={14} /></button>
            </div>
            <div style={{ display: "flex", flexDirection: "column", gap: 10 }}>
              {(d.cohorts || []).map((co: any) => (
                <div key={co.id} style={{ padding: 12, border: "1px solid var(--border)", borderRadius: 10, background: "var(--surface)" }}>
                  <div style={{ display: "flex", justifyContent: "space-between", alignItems: "center" }}>
                    <strong className="mono">{co.id}</strong>
                    <div style={{ display: "flex", gap: 6, alignItems: "center" }}>
                      <span className="pill pill-exam">{co.size} étud.</span>
                      <button className="btn" style={{ padding: "2px 6px" }} onClick={() => deleteCohort(co.id)}><Trash2 size={12} /></button>
                    </div>
                  </div>
                  <ul style={{ margin: "6px 0 0 18px", padding: 0, fontSize: 12 }}>
                    {(co.follows || []).map((f: any, idx: number) => (
                      <li key={idx}>Suit {f.j} {f.m ? `— module ${f.m}` : "(tous les cours de sa classe)"}</li>
                    ))}
                  </ul>
                </div>
              ))}
            </div>
          </div>
        </div>

        {/* Coordonnateurs par Filière */}
        <div className="card">
          <div style={{ display: "flex", justifyContent: "space-between", alignItems: "center", gap: 10, marginBottom: 10, flexWrap: "wrap" }}>
            <div>
              <h3>
                Coordonnateurs par Filière ({filiereList.length}){" "}
                <HelpTip text="Chaque document exporté (PDF ou Excel) pour une promotion affichera automatiquement le nom, le titre et l'email du coordonnateur de sa filière." />
              </h3>
              <div style={{ fontSize: 12, color: "var(--ink-muted)" }}>
                Personnalisez le coordonnateur signataire pour chaque filière (sinon le coordonnateur par défaut de l'établissement est utilisé).
              </div>
            </div>
          </div>
          <datalist id="teachers-datalist">
            {(d.teachers || []).map((t: any) => <option key={t.id} value={t.name} />)}
          </datalist>
          <div style={{ overflowX: "auto" }}>
            <table>
              <thead>
                <tr>
                  <th>Filière</th>
                  <th>Promotions</th>
                  <th>Nom du coordonnateur</th>
                  <th>Titre / Fonction</th>
                  <th>Email de contact</th>
                </tr>
              </thead>
              <tbody>
                {filiereList.map((fil: string) => {
                  const fc = (d.filiere_coordinators || {})[fil] || {};
                  const filClasses = (d.classes || []).filter((c: any) => (c.filiere || String(c.j).split("_")[0]) === fil).map((c: any) => c.j);
                  return (
                    <tr key={fil}>
                      <td><span className="pill pill-info mono" style={{ fontWeight: 700 }}>{fil}</span></td>
                      <td className="mono" style={{ fontSize: 11, color: "var(--ink-muted)" }}>{filClasses.join(", ") || "—"}</td>
                      <td>
                        <input
                          type="text"
                          list="teachers-datalist"
                          style={{ width: 190 }}
                          key={`fc-n-${fil}-${fc.name || ""}`}
                          defaultValue={fc.name || ""}
                          placeholder={d.meta?.coordinator_name || "Pr. ..."}
                          onBlur={(e) => e.target.value !== (fc.name || "") && updateFiliereCoord(fil, "name", e.target.value)}
                        />
                      </td>
                      <td>
                        <input
                          type="text"
                          style={{ width: 240 }}
                          key={`fc-t-${fil}-${fc.title || ""}`}
                          defaultValue={fc.title || `Coordonnateur de la filière ${fil}`}
                          onBlur={(e) => e.target.value !== (fc.title || "") && updateFiliereCoord(fil, "title", e.target.value)}
                        />
                      </td>
                      <td>
                        <input
                          type="email"
                          style={{ width: 190 }}
                          key={`fc-e-${fil}-${fc.email || ""}`}
                          defaultValue={fc.email || ""}
                          placeholder={d.meta?.coordinator_email || "coord@ecole.ma"}
                          onBlur={(e) => e.target.value !== (fc.email || "") && updateFiliereCoord(fil, "email", e.target.value)}
                        />
                      </td>
                    </tr>
                  );
                })}
              </tbody>
            </table>
          </div>
        </div>
      </div>
    );
  }

  if (section === "teachers") {
    const teachers = d.teachers || [];
    const cur = teachers.find((t: any) => t.id === selectedTeacherId) || teachers[0];
    const days = d.time?.days || ["MON", "TUE", "WED", "THU", "FRI", "SAT"];
    const buildings = d.buildings || [];
    const rooms = d.rooms || [];

    const addTeacher = async () => {
      if (!newTeacher.name.trim()) return;
      const tid = newTeacher.id.trim() || `P_${Date.now().toString().slice(-4)}`;
      const next = structuredClone(d);
      next.teachers.push({
        id: tid, name: newTeacher.name.trim(), status: newTeacher.status,
        max_day_min: 360, max_week_min: (Number(newTeacher.max_week_hours) || 18) * 60,
        max_consecutive: 3, max_days: Number(newTeacher.max_days) || 6,
        can_invigilate: true, invig_quota_session: 8, invig_quota_day: 2,
        preferred_building: null, preferred_room: null, preferred_subjects: [],
        availability: { MON: "1111", TUE: "1111", WED: "1111", THU: "1111", FRI: "1111", SAT: "1111" }, wishes: {},
      });
      setSelectedTeacherId(tid);
      setNewTeacher({ id: "", name: "", status: "permanent", max_week_hours: 18, max_days: 6 });
      await saveData(next, "Enseignant ajouté.");
    };

    const editTeacher = async (tid: string, field: string, value: any) => {
      const next = structuredClone(d);
      const t = next.teachers.find((x: any) => x.id === tid);
      if (!t) return;
      t[field] = value;
      await saveData(next, "Fiche enseignant mise à jour.");
    };

    const deleteTeacher = async (tid: string) => {
      const soloServices = (d.services || []).filter((s: any) => (s.n || []).includes(tid) && (s.n || []).length <= 1);
      if (soloServices.length > 0) {
        onToast(`Suppression bloquée : ${tid} est l'unique enseignant sur ${soloServices.length} service(s) (${soloServices.slice(0, 3).map((s: any) => s.id).join(", ")}). Réaffectez-les d'abord.`);
        return;
      }
      const sharedServices = (d.services || []).filter((s: any) => (s.n || []).includes(tid)).map((s: any) => `Co-enseignement ${s.id}`);
      const respExams = (d.exams || []).filter((e: any) => e.responsible === tid).map((e: any) => `Responsable ${e.id}`);
      const affected = [...sharedServices, ...respExams];
      if (affected.length > 0 && !window.confirm(`L'enseignant ${tid} est lié à :\n- ${affected.join("\n- ")}\n\nSupprimer cet enseignant et retirer son nom de ces éléments ?`)) {
        return;
      }
      const next = structuredClone(d);
      next.teachers = next.teachers.filter((t: any) => t.id !== tid);
      (next.services || []).forEach((s: any) => {
        if ((s.n || []).includes(tid)) s.n = s.n.filter((x: string) => x !== tid);
      });
      (next.exams || []).forEach((e: any) => {
        if (e.responsible === tid) e.responsible = null;
      });
      await saveData(next, "Enseignant supprimé sans laisser de séance orpheline.");
    };

    const paintCell = async (day: string, slotIdx: number) => {
      if (!cur) return;
      const next = structuredClone(d);
      const tObj = next.teachers.find((t: any) => t.id === cur.id);
      const mapObj = paintTarget === "wishes" ? (tObj.wishes = tObj.wishes || {}) : (tObj.availability = tObj.availability || {});
      const defChar = paintTarget === "wishes" ? "0" : "1";
      const curStr = (mapObj[day] || defChar.repeat(4)).padEnd(4, defChar);
      const arr = curStr.split("");
      arr[slotIdx] = paintState;
      mapObj[day] = arr.join("");
      await saveData(next, `${paintTarget === "wishes" ? "Souhait" : "Disponibilité"} mis à jour pour ${cur.name}`);
    };

    const applyPreset = async (preset: "no_sat" | "all_ok" | "morning_only") => {
      if (!cur) return;
      const next = structuredClone(d);
      const tObj = next.teachers.find((t: any) => t.id === cur.id);
      for (const dy of days) {
        if (preset === "all_ok") tObj.availability[dy] = "1111";
        else if (preset === "no_sat") tObj.availability[dy] = dy === "SAT" ? "0000" : "1111";
        else if (preset === "morning_only") tObj.availability[dy] = "1100";
      }
      await saveData(next, "Modèle appliqué.");
    };

    return (
      <div style={{ display: "flex", flexDirection: "column", gap: 14 }}>
        <div className="card" style={{ display: "flex", gap: 8, flexWrap: "wrap", alignItems: "flex-end" }}>
          <label><div style={{ fontSize: 11, color: "var(--ink-muted)" }}>Code</div><input type="text" placeholder="P_ALAMI" value={newTeacher.id} onChange={(e) => setNewTeacher({ ...newTeacher, id: e.target.value })} style={{ width: 105 }} /></label>
          <label><div style={{ fontSize: 11, color: "var(--ink-muted)" }}>Nom complet</div><input type="text" placeholder="Pr. ALAMI" value={newTeacher.name} onChange={(e) => setNewTeacher({ ...newTeacher, name: e.target.value })} style={{ width: 170 }} /></label>
          <label>
            <div style={{ fontSize: 11, color: "var(--ink-muted)" }}>Statut</div>
            <select value={newTeacher.status} onChange={(e) => setNewTeacher({ ...newTeacher, status: e.target.value })}>
              <option value="permanent">Permanent</option><option value="vacataire">Vacataire</option>
            </select>
          </label>
          <label><div style={{ fontSize: 11, color: "var(--ink-muted)" }}>Max h/sem</div><input type="number" value={newTeacher.max_week_hours} onChange={(e) => setNewTeacher({ ...newTeacher, max_week_hours: Number(e.target.value) })} style={{ width: 70 }} /></label>
          <label><div style={{ fontSize: 11, color: "var(--ink-muted)" }}>Max jours</div><input type="number" value={newTeacher.max_days} onChange={(e) => setNewTeacher({ ...newTeacher, max_days: Number(e.target.value) })} style={{ width: 65 }} /></label>
          <button className="btn btn-primary" onClick={addTeacher}><Plus size={14} /> Ajouter</button>
        </div>

        <div className="grid-2">
          <div className="card" style={{ maxHeight: 620, overflow: "auto" }}>
            <h3 style={{ marginBottom: 10 }}><Users size={15} /> Enseignants ({teachers.length})</h3>
            <table>
              <thead><tr><th>Nom</th><th>Statut</th><th>Sem. / Jour</th><th>Surv.</th><th></th></tr></thead>
              <tbody>
                {teachers.map((t: any) => (
                  <tr key={t.id} onClick={() => setSelectedTeacherId(t.id)} style={{ cursor: "pointer", background: cur?.id === t.id ? "var(--primary-soft)" : undefined }}>
                    <td style={{ fontWeight: 600 }}>{t.name}</td>
                    <td>{t.status === "vacataire" ? <span className="pill pill-warn">Vacataire</span> : <span className="pill pill-info">Permanent</span>}</td>
                    <td className="mono">{Math.round((t.max_week_min || 1080) / 60)}h / {Math.round((t.max_day_min || 360) / 60)}h</td>
                    <td>{t.can_invigilate !== false ? "✓" : "—"}</td>
                    <td><button className="btn" style={{ padding: "2px 6px" }} onClick={(e) => { e.stopPropagation(); deleteTeacher(t.id); }}><Trash2 size={12} /></button></td>
                  </tr>
                ))}
              </tbody>
            </table>
          </div>

          <div className="card" style={{ overflowX: "auto" }}>
            {cur ? (
              <div style={{ display: "flex", flexDirection: "column", gap: 12 }}>
                <h3>Fiche complète & Grille — {cur.name}</h3>
                <div className="grid-3">
                  <label>
                    <div style={{ fontSize: 11, color: "var(--ink-muted)" }}>Nom complet</div>
                    <input type="text" style={{ width: "100%" }} key={`nm-${cur.id}`} defaultValue={cur.name} onBlur={(e) => e.target.value !== cur.name && editTeacher(cur.id, "name", e.target.value)} />
                  </label>
                  <label>
                    <div style={{ fontSize: 11, color: "var(--ink-muted)" }}>Statut</div>
                    <select style={{ width: "100%" }} value={cur.status || "permanent"} onChange={(e) => editTeacher(cur.id, "status", e.target.value)}>
                      <option value="permanent">Permanent</option><option value="vacataire">Vacataire</option>
                    </select>
                  </label>
                  <label>
                    <div style={{ fontSize: 11, color: "var(--ink-muted)" }}>Max jours / sem</div>
                    <input type="number" style={{ width: "100%" }} key={`md-${cur.id}`} defaultValue={cur.max_days || 6} onBlur={(e) => editTeacher(cur.id, "max_days", Number(e.target.value))} />
                  </label>
                  <label>
                    <div style={{ fontSize: 11, color: "var(--ink-muted)" }}>Max heures / sem</div>
                    <input type="number" style={{ width: "100%" }} key={`mw-${cur.id}`} defaultValue={Math.round((cur.max_week_min || 1080) / 60)} onBlur={(e) => editTeacher(cur.id, "max_week_min", Number(e.target.value) * 60)} />
                  </label>
                  <label>
                    <div style={{ fontSize: 11, color: "var(--ink-muted)" }}>Max heures / jour</div>
                    <input type="number" style={{ width: "100%" }} key={`mxd-${cur.id}`} defaultValue={Math.round((cur.max_day_min || 360) / 60)} onBlur={(e) => editTeacher(cur.id, "max_day_min", Number(e.target.value) * 60)} />
                  </label>
                  <label>
                    <div style={{ fontSize: 11, color: "var(--ink-muted)" }}>
                      Max consécutifs <HelpTip text="Nombre maximal de séances d'enseignement consécutives sans pause pour cet enseignant (contrainte H-11)." />
                    </div>
                    <input type="number" style={{ width: "100%" }} key={`mxc-${cur.id}`} defaultValue={cur.max_consecutive || 3} onBlur={(e) => editTeacher(cur.id, "max_consecutive", Number(e.target.value))} />
                  </label>
                  <label>
                    <div style={{ fontSize: 11, color: "var(--ink-muted)" }}>Bloc préféré</div>
                    <select style={{ width: "100%" }} value={cur.preferred_building || ""} onChange={(e) => editTeacher(cur.id, "preferred_building", e.target.value || null)}>
                      <option value="">Aucun</option>
                      {buildings.map((b: any) => <option key={b.id} value={b.id}>{b.name || b.id}</option>)}
                    </select>
                  </label>
                  <label>
                    <div style={{ fontSize: 11, color: "var(--ink-muted)" }}>Salle préférée</div>
                    <select style={{ width: "100%" }} value={cur.preferred_room || ""} onChange={(e) => editTeacher(cur.id, "preferred_room", e.target.value || null)}>
                      <option value="">Aucune</option>
                      {rooms.map((r: any) => <option key={r.id} value={r.id}>{r.id}</option>)}
                    </select>
                  </label>
                  <label style={{ display: "flex", alignItems: "center", gap: 6, paddingTop: 16 }}>
                    <input type="checkbox" checked={cur.can_invigilate !== false} onChange={(e) => editTeacher(cur.id, "can_invigilate", e.target.checked)} />
                    <span style={{ fontSize: 12 }}>
                      Surveille examens <HelpTip text="Autorise le solveur à affecter cet enseignant comme surveillant pendant la session d'examens (EH-07)." />
                    </span>
                  </label>
                  <label>
                    <div style={{ fontSize: 11, color: "var(--ink-muted)" }}>
                      Quota surv. session <HelpTip text="Plafond total de séances de surveillance d'examen sur toute la session pour cet enseignant." />
                    </div>
                    <input type="number" style={{ width: "100%" }} key={`iqs-${cur.id}`} defaultValue={cur.invig_quota_session ?? 8} onBlur={(e) => editTeacher(cur.id, "invig_quota_session", Number(e.target.value))} />
                  </label>
                  <label>
                    <div style={{ fontSize: 11, color: "var(--ink-muted)" }}>
                      Quota surv. / jour <HelpTip text="Nombre maximal de surveillances d'examens autorisées par journée pour cet enseignant." />
                    </div>
                    <input type="number" style={{ width: "100%" }} key={`iqd-${cur.id}`} defaultValue={cur.invig_quota_day ?? 2} onBlur={(e) => editTeacher(cur.id, "invig_quota_day", Number(e.target.value))} />
                  </label>
                </div>

                {/* Ordered Preferred Subjects */}
                <div style={{ padding: 12, borderRadius: 12, background: "var(--surface)", border: "1px solid var(--border)" }}>
                  <div style={{ display: "flex", justifyContent: "space-between", alignItems: "center", gap: 8, marginBottom: 8, flexWrap: "wrap" }}>
                    <div style={{ fontWeight: 700, fontSize: 13, display: "flex", alignItems: "center", gap: 6 }}>
                      <Star size={14} color="var(--warning)" />
                      Modules préférés (ordre de priorité)
                      <HelpTip text="Classez les vœux pédagogiques de l'enseignant par ordre (#1 prioritaire, #2 secondaire...). Sert à guider l'affectation des services et les souhaits." />
                    </div>
                    <div style={{ display: "flex", gap: 6, alignItems: "center" }}>
                      <select
                        value={prefSubjPick}
                        onChange={(e) => setPrefSubjPick(e.target.value)}
                        style={{ maxWidth: 230, fontSize: 12 }}
                        aria-label="Choisir un module préféré"
                      >
                        <option value="">+ Ajouter un module...</option>
                        {(d.subjects || [])
                          .filter((sb: any) => !(cur.preferred_subjects || []).includes(sb.m))
                          .map((sb: any) => (
                            <option key={sb.m} value={sb.m}>
                              {sb.name} ({(sb.classes || []).join("/") || sb.m})
                            </option>
                          ))}
                      </select>
                      <button
                        className="btn btn-primary"
                        style={{ padding: "4px 10px", fontSize: 12 }}
                        onClick={() => {
                          if (!prefSubjPick) return;
                          const nextPrefs = [...(cur.preferred_subjects || []), prefSubjPick];
                          setPrefSubjPick("");
                          editTeacher(cur.id, "preferred_subjects", nextPrefs);
                        }}
                      >
                        <Plus size={13} /> Ajouter
                      </button>
                    </div>
                  </div>
                  {(cur.preferred_subjects || []).length === 0 ? (
                    <div style={{ fontSize: 12, color: "var(--ink-muted)" }}>
                      Aucun module préféré renseigné pour le moment. Sélectionnez un module ci-dessus pour définir #1, #2, #3...
                    </div>
                  ) : (
                    <div style={{ display: "flex", flexDirection: "column", gap: 5 }}>
                      {(cur.preferred_subjects || []).map((mCode: string, idx: number) => {
                        const subj = (d.subjects || []).find((sb: any) => sb.m === mCode);
                        const prefs: string[] = cur.preferred_subjects || [];
                        const movePref = (dir: -1 | 1) => {
                          const target = idx + dir;
                          if (target < 0 || target >= prefs.length) return;
                          const copy = [...prefs];
                          [copy[idx], copy[target]] = [copy[target], copy[idx]];
                          editTeacher(cur.id, "preferred_subjects", copy);
                        };
                        const removePref = () => {
                          editTeacher(cur.id, "preferred_subjects", prefs.filter((_: string, i: number) => i !== idx));
                        };
                        return (
                          <div key={mCode} style={{ display: "flex", justifyContent: "space-between", alignItems: "center", gap: 8, padding: "5px 9px", borderRadius: 8, background: "var(--card)", border: "1px solid var(--border)" }}>
                            <div style={{ display: "flex", alignItems: "center", gap: 8, minWidth: 0 }}>
                              <span className="pill pill-warn mono" style={{ fontSize: 11, padding: "1px 7px" }}>#{idx + 1}</span>
                              <span style={{ fontWeight: 600, fontSize: 12, whiteSpace: "nowrap", overflow: "hidden", textOverflow: "ellipsis" }}>
                                {subj?.name || mCode}
                              </span>
                              <span className="mono" style={{ fontSize: 11, color: "var(--ink-muted)" }}>
                                {(subj?.classes || []).join(", ") || mCode}
                              </span>
                            </div>
                            <div style={{ display: "flex", gap: 4, flexShrink: 0 }}>
                              <button className="btn" style={{ padding: "2px 6px" }} disabled={idx === 0} onClick={() => movePref(-1)} title="Monter la priorité">
                                <ArrowUp size={12} />
                              </button>
                              <button className="btn" style={{ padding: "2px 6px" }} disabled={idx === prefs.length - 1} onClick={() => movePref(1)} title="Descendre la priorité">
                                <ArrowDown size={12} />
                              </button>
                              <button className="btn" style={{ padding: "2px 6px", color: "var(--error)" }} onClick={removePref} title="Retirer">
                                <Trash2 size={12} />
                              </button>
                            </div>
                          </div>
                        );
                      })}
                    </div>
                  )}
                </div>

                <div className="mode-switch">
                  <button className={paintTarget === "availability" ? "active-tt" : ""} onClick={() => setPaintTarget("availability")}>Disponibilités (H-09)</button>
                  <button className={paintTarget === "wishes" ? "active-tt" : ""} onClick={() => setPaintTarget("wishes")}>Souhaits horaires (S-01)</button>
                </div>

                <div style={{ display: "flex", gap: 8, flexWrap: "wrap" }}>
                  <button className={`btn ${paintState === "1" ? "btn-success" : ""}`} onClick={() => setPaintState("1")}>{paintTarget === "wishes" ? "★ Souhaité" : "✓ Disponible"}</button>
                  <button className={`btn ${paintState === "2" ? "btn-primary" : ""}`} onClick={() => setPaintState("2")}>⚠ À éviter</button>
                  {paintTarget === "availability" ? (
                    <button className={`btn ${paintState === "0" ? "btn-danger" : ""}`} onClick={() => setPaintState("0")}>✕ Indisponible</button>
                  ) : (
                    <button className={`btn ${paintState === "0" ? "btn-primary" : ""}`} onClick={() => setPaintState("0")}>Neutre</button>
                  )}
                </div>

                <div style={{ display: "flex", gap: 6, flexWrap: "wrap" }}>
                  <button className="btn" onClick={() => applyPreset("all_ok")}>Tout disponible</button>
                  <button className="btn" onClick={() => applyPreset("no_sat")}>Pas le samedi</button>
                  <button className="btn" onClick={() => applyPreset("morning_only")}>Matin seulement</button>
                </div>

                <div style={{ overflowX: "auto" }}>
                  <table>
                    <thead><tr><th>Créneau</th>{days.map((dy: string) => <th key={dy}>{DAY_FR[dy] || dy}</th>)}</tr></thead>
                    <tbody>
                      {["08:30 (C1)", "10:15 (C2)", "14:00 (C3)", "15:45 (C4)"].map((lbl, sl) => (
                        <tr key={sl}>
                          <td className="mono" style={{ fontSize: 11, whiteSpace: "nowrap" }}>{lbl}</td>
                          {days.map((dy: string) => {
                            const src = paintTarget === "wishes" ? (cur.wishes?.[dy] || "0000") : (cur.availability?.[dy] || "1111");
                            const ch = src[sl] || (paintTarget === "wishes" ? "0" : "1");
                            const bg = paintTarget === "wishes"
                              ? (ch === "1" ? "var(--success-bg)" : ch === "2" ? "var(--warning-bg)" : "var(--surface)")
                              : (ch === "1" ? "var(--success-bg)" : ch === "2" ? "var(--warning-bg)" : "var(--error-bg)");
                            const fg = paintTarget === "wishes"
                              ? (ch === "1" ? "var(--success)" : ch === "2" ? "var(--warning)" : "var(--ink-muted)")
                              : (ch === "1" ? "var(--success)" : ch === "2" ? "var(--warning)" : "var(--error)");
                            const txt = paintTarget === "wishes"
                              ? (ch === "1" ? "Souhait" : ch === "2" ? "Éviter" : "Neutre")
                              : (ch === "1" ? "Dispo" : ch === "2" ? "Éviter" : "Indispo");
                            return (
                              <td key={dy} style={{ padding: "4px 3px" }}>
                                <button onClick={() => paintCell(dy, sl)} style={{ width: "100%", padding: "7px 4px", borderRadius: 7, border: "1px solid var(--border)", background: bg, color: fg, fontWeight: 700, fontSize: 11, cursor: "pointer" }}>{txt}</button>
                              </td>
                            );
                          })}
                        </tr>
                      ))}
                    </tbody>
                  </table>
                </div>
              </div>
            ) : <div>Aucun enseignant</div>}
          </div>
        </div>
      </div>
    );
  }

  if (section === "services") {
    const services = d.services || [];
    const subjects = d.subjects || [];
    const subjObjMap = Object.fromEntries(subjects.map((s: any) => [s.m, s]));
    const teachMap = Object.fromEntries((d.teachers || []).map((t: any) => [t.id, t.name]));
    const filtered = services.filter((s: any) => {
      if (!serviceSearch) return true;
      const q = serviceSearch.toLowerCase();
      return s.j.toLowerCase().includes(q) || (subjObjMap[s.m]?.name || "").toLowerCase().includes(q) || s.n.some((tid: string) => (teachMap[tid] || "").toLowerCase().includes(q));
    });

    const getGridSlotMinutes = (classId: string): number => {
      const cls = (d.classes || []).find((c: any) => c.j === classId);
      const grid = (d.time?.grids || []).find((g: any) => g.id === cls?.grid) || (d.time?.grids || [])[0];
      const s0 = grid?.slots?.[0];
      if (s0 && s0.length >= 2) {
        const [h0, m0] = String(s0[0]).split(":").map(Number);
        const [h1, m1] = String(s0[1]).split(":").map(Number);
        const diff = (h1 * 60 + m1) - (h0 * 60 + m0);
        if (diff > 0) return diff;
      }
      return 90;
    };

    const addSubjectAndService = async () => {
      if (!newSubject.name.trim()) {
        onToast("Champ obligatoire : saisissez l'intitulé du module.");
        return;
      }
      if (!newSubject.classId) {
        onToast("Champ obligatoire : sélectionnez une classe.");
        return;
      }
      if (!newService.teacher) {
        onToast("Champ obligatoire : sélectionnez explicitement un enseignant (aucun défaut silencieux).");
        return;
      }
      const alignedDur = newService.duration_min > 0 ? newService.duration_min : getGridSlotMinutes(newSubject.classId);
      const next = structuredClone(d);
      const j = newSubject.classId;
      const mCode = newSubject.m.trim() || `M_${Date.now().toString().slice(-4)}`;
      if (!next.subjects.some((s: any) => s.m === mCode)) {
        next.subjects.push({ m: mCode, name: newSubject.name.trim(), classes: [j], coef: Number(newSubject.coef) || 1 });
      }
      const clampedH = Math.max(1, Math.min(40, Math.round(Number(newService.H) || 1)));
      next.services.push({
        id: `SV_${mCode}_${Date.now().toString().slice(-3)}`,
        j, k: "*", l: "*", m: mCode, n: [newService.teacher], kind: newService.kind,
        H: clampedH, duration_min: Math.max(15, Math.min(720, alignedDur)),
        room_types: [newService.room_type], equipment: {}, same_room: newService.same_room,
      });
      setNewSubject({ m: "", name: "", classId: "", coef: 1 });
      setNewService({ ...newService, teacher: "", duration_min: 0 });
      await saveData(next, "Module et service ajoutés.");
    };

    const editService = async (sid: string, field: string, value: any) => {
      const next = structuredClone(d);
      const sv = next.services.find((s: any) => s.id === sid);
      if (!sv) return;
      if (field === "H") {
        const hv = Number(value);
        if (!Number.isFinite(hv) || hv < 1 || hv > 40) {
          onToast("H doit être compris entre 1 et 40 séances/semaine.");
          return;
        }
        sv.H = Math.round(hv);
      } else {
        sv[field] = value;
      }
      await saveData(next, "Service mis à jour.");
    };

    const editSubjectField = async (mCode: string, field: string, value: any) => {
      const next = structuredClone(d);
      const sb = next.subjects.find((s: any) => s.m === mCode);
      if (sb) { sb[field] = value; await saveData(next, "Module mis à jour."); }
    };

    const deleteService = async (sid: string) => {
      const next = structuredClone(d);
      next.services = next.services.filter((s: any) => s.id !== sid);
      await saveData(next, "Service supprimé.");
    };

    return (
      <div style={{ display: "flex", flexDirection: "column", gap: 14 }}>
        <div style={{ display: "flex", justifyContent: "space-between", alignItems: "center", gap: 10, flexWrap: "wrap" }}>
          <div>
            <h2><BookOpen size={18} style={{ verticalAlign: "-3px" }} /> Modules & Services pédagogiques ({services.length}) — éditables (§6.6–6.7)</h2>
            <div style={{ color: "var(--ink-muted)" }}>Modifiez classe, section/TP, type, module, coef, enseignant(s), salle, H/sem, durée et contrainte Même salle (H-31).</div>
          </div>
          <input type="text" placeholder="Filtrer classe, module ou prof..." value={serviceSearch} onChange={(e) => setServiceSearch(e.target.value)} style={{ width: 260 }} />
        </div>

        <div className="card" style={{ display: "flex", gap: 8, flexWrap: "wrap", alignItems: "flex-end" }}>
          <label><div style={{ fontSize: 11, color: "var(--ink-muted)" }}>Intitulé module</div><input type="text" placeholder="Nouveau module" value={newSubject.name} onChange={(e) => setNewSubject({ ...newSubject, name: e.target.value })} style={{ width: 150 }} /></label>
          <label><div style={{ fontSize: 11, color: "var(--ink-muted)" }}>Coef</div><input type="number" step="0.5" value={newSubject.coef} onChange={(e) => setNewSubject({ ...newSubject, coef: Number(e.target.value) })} style={{ width: 55 }} /></label>
          <label><div style={{ fontSize: 11, color: "var(--ink-muted)" }}>Classe *</div>
            <select
              value={newSubject.classId}
              onChange={(e) => {
                const j = e.target.value;
                setNewSubject({ ...newSubject, classId: j });
                if (j) setNewService({ ...newService, duration_min: getGridSlotMinutes(j) });
              }}
            >
              <option value="">— Choisir classe —</option>
              {(d.classes || []).map((c: any) => <option key={c.j} value={c.j}>{c.j}</option>)}
            </select>
          </label>
          <label><div style={{ fontSize: 11, color: "var(--ink-muted)" }}>Enseignant *</div>
            <select value={newService.teacher} onChange={(e) => setNewService({ ...newService, teacher: e.target.value })}>
              <option value="">— Choisir enseignant —</option>
              {(d.teachers || []).map((t: any) => <option key={t.id} value={t.id}>{t.name}</option>)}
            </select>
          </label>
          <label><div style={{ fontSize: 11, color: "var(--ink-muted)" }}>Type</div><select value={newService.kind} onChange={(e) => setNewService({ ...newService, kind: e.target.value })}><option value="CM">CM</option><option value="TD">TD</option><option value="TP">TP</option></select></label>
          <label><div style={{ fontSize: 11, color: "var(--ink-muted)" }}>Salle</div><select value={newService.room_type} onChange={(e) => setNewService({ ...newService, room_type: e.target.value })}><option value="lecture">Cours</option><option value="amphi">Amphi</option><option value="computer">Info</option><option value="lab">Labo</option></select></label>
          <label><div style={{ fontSize: 11, color: "var(--ink-muted)" }}>H/sem</div><input type="number" min={1} max={40} value={newService.H} onChange={(e) => setNewService({ ...newService, H: Math.max(1, Math.min(40, Number(e.target.value) || 1)) })} style={{ width: 55 }} /></label>
          <label><div style={{ fontSize: 11, color: "var(--ink-muted)" }}>Min (grille)</div><input type="number" min={15} max={720} step={15} placeholder="Auto grille" value={newService.duration_min || ""} onChange={(e) => setNewService({ ...newService, duration_min: Number(e.target.value) })} style={{ width: 72 }} /></label>
          <label style={{ display: "flex", alignItems: "center", gap: 4, fontSize: 11, paddingBottom: 6 }}>
            <input type="checkbox" checked={newService.same_room} onChange={(e) => setNewService({ ...newService, same_room: e.target.checked })} /> Même salle
          </label>
          <button className="btn btn-primary" onClick={addSubjectAndService}><Plus size={14} /> Ajouter</button>
        </div>

        <div className="card" style={{ maxHeight: 560, overflow: "auto" }}>
          <table>
            <thead>
              <tr>
                <th>Classe</th>
                <th>Sec <HelpTip text="Section d'enseignement (* = toute la promotion, ou numéro 1, 2...)." /></th>
                <th>TP <HelpTip text="Groupe de Travaux Pratiques (* = toute la section, ou G1, G2...)." /></th>
                <th>Type</th>
                <th>Module</th>
                <th>Coef <HelpTip text="Coefficient académique du module (sert à pondérer les préférences et rapports)." /></th>
                <th>Enseignant(s) <HelpTip text="Codes enseignants séparés par virgule. Un badge ★ #N indique le rang du module dans ses préférences." /></th>
                <th>Salle requise</th>
                <th>H <HelpTip text="Nombre d'occurrences (séances) par semaine pour ce service." /></th>
                <th>Min <HelpTip text="Durée d'une séance en minutes (ex : 225 min = 3h45 pour le Cycle Ingénieur incluant 15 min de pause)." /></th>
                <th>Même salle <HelpTip text="Contrainte H-31 : oblige toutes les occurrences de ce service (ou de la classe) à rester dans la même salle." /></th>
                <th></th>
              </tr>
            </thead>
            <tbody>
              {filtered.map((s: any) => {
                const sb = subjObjMap[s.m];
                const prefRanks = (s.n || []).map((tid: string) => {
                  const tObj = (d.teachers || []).find((t: any) => t.id === tid);
                  const r = (tObj?.preferred_subjects || []).indexOf(s.m);
                  return r >= 0 ? `${tid}:★#${r + 1}` : null;
                }).filter(Boolean);
                return (
                  <tr key={s.id}>
                    <td>
                      <select value={s.j} onChange={(e) => editService(s.id, "j", e.target.value)}>
                        {(d.classes || []).map((c: any) => <option key={c.j} value={c.j}>{c.j}</option>)}
                      </select>
                    </td>
                    <td><input type="text" defaultValue={s.k} onBlur={(e) => e.target.value !== s.k && editService(s.id, "k", e.target.value || "*")} style={{ width: 38 }} title="Section (* = toutes)" /></td>
                    <td><input type="text" defaultValue={s.l} onBlur={(e) => e.target.value !== s.l && editService(s.id, "l", e.target.value || "*")} style={{ width: 42 }} title="Groupe TP (* = toute section)" /></td>
                    <td>
                      <select value={s.kind} onChange={(e) => editService(s.id, "kind", e.target.value)}>
                        <option value="CM">CM</option><option value="TD">TD</option><option value="TP">TP</option>
                      </select>
                    </td>
                    <td><input type="text" defaultValue={sb?.name || s.m} onBlur={(e) => e.target.value.trim() && e.target.value !== (sb?.name || s.m) && editSubjectField(s.m, "name", e.target.value.trim())} style={{ width: 175 }} /></td>
                    <td><input type="number" step="0.5" defaultValue={sb?.coef ?? 1} onBlur={(e) => Number(e.target.value) !== (sb?.coef ?? 1) && editSubjectField(s.m, "coef", Number(e.target.value))} style={{ width: 48 }} /></td>
                    <td>
                      <div style={{ display: "flex", flexDirection: "column", gap: 2 }}>
                        <input
                          type="text"
                          className="mono"
                          style={{ width: 125, fontSize: 11 }}
                          defaultValue={(s.n || []).join(",")}
                          title="IDs enseignants séparés par virgule (co-enseignement)"
                          onBlur={(e) => {
                            const arr = e.target.value.split(",").map((x) => x.trim()).filter(Boolean);
                            if (arr.join(",") !== (s.n || []).join(",")) editService(s.id, "n", arr);
                          }}
                        />
                        {prefRanks.length > 0 && (
                          <span style={{ fontSize: 10, color: "var(--warning)", fontWeight: 700 }}>{prefRanks.join(" · ")}</span>
                        )}
                      </div>
                    </td>
                    <td><input type="text" defaultValue={(s.room_types || []).join(",")} onBlur={(e) => editService(s.id, "room_types", e.target.value.split(",").map((x) => x.trim()).filter(Boolean))} style={{ width: 100 }} /></td>
                    <td><input type="number" min={1} max={40} defaultValue={s.H} onBlur={(e) => Number(e.target.value) !== s.H && editService(s.id, "H", Number(e.target.value))} style={{ width: 46 }} /></td>
                    <td><input type="number" min={30} step={15} defaultValue={s.duration_min} onBlur={(e) => Number(e.target.value) !== s.duration_min && editService(s.id, "duration_min", Number(e.target.value))} style={{ width: 56 }} /></td>
                    <td style={{ textAlign: "center" }}><input type="checkbox" checked={!!s.same_room} onChange={(e) => editService(s.id, "same_room", e.target.checked)} title="H-31 : garder la même salle toute l'année" /></td>
                    <td><button className="btn" style={{ padding: "2px 6px" }} onClick={() => deleteService(s.id)}><Trash2 size={12} /></button></td>
                  </tr>
                );
              })}
            </tbody>
          </table>
        </div>
      </div>
    );
  }

  // Exams Data view (§6.9-6.11) with full inline editing, pagination, periods & session editor, and AJAC enrollment manager
  const exams = d.exams || [];
  const students = d.students || [];
  const enrollments = d.enrollments || [];
  const session = d.exam_sessions?.[0];
  const periods: any[] = session?.periods || [];

  const filteredStudents = students.filter((st: any) => {
    if (!stuSearch.trim()) return true;
    const q = stuSearch.toLowerCase();
    return st.id.toLowerCase().includes(q) || (st.name || "").toLowerCase().includes(q) || (st.class_id || "").toLowerCase().includes(q) || (st.status || "").toLowerCase().includes(q);
  });
  const pageSize = 40;
  const maxPage = Math.max(0, Math.ceil(filteredStudents.length / pageSize) - 1);
  const pageStudents = filteredStudents.slice(stuPage * pageSize, (stuPage + 1) * pageSize);

  const addPeriod = async () => {
    const next = structuredClone(d);
    next.exam_sessions = next.exam_sessions?.length ? next.exam_sessions : [{
      id: "NORM_2027", name: "Session Normale", type: "normale",
      start_date: newPeriod.date, end_date: newPeriod.date,
      exam_capacity_ratio: 0.5, invig_ratio: 25, invig_min_per_room: 2, retake_delay_days: 7, periods: []
    }];
    next.exam_sessions[0].periods.push({
      id: `EX_${Date.now().toString().slice(-4)}`,
      date: newPeriod.date, start: newPeriod.start, end: newPeriod.end,
    });
    await saveData(next, "Période d'examen ajoutée.");
  };

  const deletePeriod = async (pid: string) => {
    const next = structuredClone(d);
    if (!next.exam_sessions?.length) return;
    next.exam_sessions[0].periods = next.exam_sessions[0].periods.filter((p: any) => p.id !== pid);
    await saveData(next, "Période supprimée.");
  };

  const editSessionField = async (field: string, val: any) => {
    const next = structuredClone(d);
    if (!next.exam_sessions?.length) return;
    next.exam_sessions[0][field] = val;
    await saveData(next, "Session d'examens mise à jour.");
  };

  const addExam = async () => {
    if (!newExam.name.trim()) return;
    const next = structuredClone(d);
    const exId = newExam.id.trim() || `EX_${Date.now().toString().slice(-4)}`;
    next.exams = next.exams || [];
    next.exams.push({
      id: exId, m: exId, name: newExam.name.trim(),
      j: newExam.j || next.classes?.[0]?.j || "",
      kind: "written", duration_min: Number(newExam.duration_min) || 90,
      room_types: ["exam", "amphi", "lecture"], divisible: true, passages: Number(newExam.passages) || 1,
      coef: Number(newExam.coef) || 1, responsible: newExam.responsible || null, shared_group_id: null,
    });
    setNewExam({ id: "", name: "", j: "", duration_min: 90, coef: 1, passages: 1, responsible: "" });
    await saveData(next, "Épreuve ajoutée.");
  };

  const editExam = async (eid: string, field: string, value: any) => {
    const next = structuredClone(d);
    const ex = next.exams.find((x: any) => x.id === eid);
    if (!ex) return;
    ex[field] = value;
    await saveData(next, "Épreuve mise à jour.");
  };

  const deleteExam = async (eid: string) => {
    const next = structuredClone(d);
    next.exams = next.exams.filter((x: any) => x.id !== eid);
    next.enrollments = (next.enrollments || []).filter((e: any) => e.item !== eid);
    await saveData(next, "Épreuve supprimée.");
  };

  const editStudent = async (sid: string, field: string, value: any) => {
    const next = structuredClone(d);
    const st = next.students.find((x: any) => x.id === sid);
    if (!st) return;
    st[field] = value;
    await saveData(next, `Étudiant ${sid} mis à jour.`);
  };

  const addStudent = async () => {
    if (!newStudent.id.trim()) return;
    const next = structuredClone(d);
    next.students = next.students || [];
    next.students.push({
      id: newStudent.id.trim(), name: newStudent.name.trim() || newStudent.id.trim(),
      class_id: newStudent.class_id || next.classes?.[0]?.j || "",
      section_id: "1", tp_group_id: "G1",
      status: newStudent.status, adjustment_factor: Number(newStudent.adjustment_factor) || 1.0, pmr: newStudent.pmr,
    });
    setNewStudent({ id: "", name: "", class_id: "", status: "normal", adjustment_factor: 1.0, pmr: false });
    await saveData(next, "Étudiant ajouté.");
  };

  const addEnrollment = async () => {
    const stu = enrStudent || students[0]?.id;
    const ex = enrExam || exams[0]?.id;
    if (!stu || !ex) return;
    const next = structuredClone(d);
    next.enrollments = next.enrollments || [];
    if (!next.enrollments.some((e: any) => e.student === stu && e.item === ex)) {
      next.enrollments.push({ student: stu, item: ex, session: session?.id || "NORM_2027", sits_exam: true, passage: 1 });
      await saveData(next, `Inscription ajoutée : ${stu} → ${ex}`);
    }
  };

  return (
    <div style={{ display: "flex", flexDirection: "column", gap: 16 }}>
      <div className="card">
        <div style={{ display: "flex", justifyContent: "space-between", alignItems: "center", flexWrap: "wrap", gap: 10 }}>
          <h3>Session d'examens (§6.9) : {session?.name || "Nouvelle session"} ({periods.length} périodes)</h3>
          {session && (
            <div style={{ display: "flex", gap: 10, alignItems: "center", flexWrap: "wrap", fontSize: 12 }}>
              <label>Type
                <select value={session.type || "normale"} onChange={(e) => editSessionField("type", e.target.value)} style={{ marginLeft: 4 }}>
                  <option value="normale">Normale</option><option value="rattrapage">Rattrapage</option>
                </select>
              </label>
              <label>Début
                <input type="text" defaultValue={session.start_date || ""} onBlur={(e) => editSessionField("start_date", e.target.value)} style={{ width: 95, marginLeft: 4 }} />
              </label>
              <label>Fin
                <input type="text" defaultValue={session.end_date || ""} onBlur={(e) => editSessionField("end_date", e.target.value)} style={{ width: 95, marginLeft: 4 }} />
              </label>
              <label>Ratio places κ <HelpTip text="Coefficient d'espacement en examen (ex: 0.5 = 1 place occupée sur 2)." />
                <input type="number" step="0.1" min="0.2" max="1" defaultValue={session.exam_capacity_ratio ?? 0.5} onBlur={(e) => editSessionField("exam_capacity_ratio", Number(e.target.value))} style={{ width: 58, marginLeft: 4 }} />
              </label>
              <label>Surv. 1/ <HelpTip text="Ratio d'encadrement : 1 surveillant supplémentaire requis par tranche de N candidats dans une salle (EH-08)." />
                <input type="number" defaultValue={session.invig_ratio || 25} onBlur={(e) => editSessionField("invig_ratio", Number(e.target.value))} style={{ width: 52, marginLeft: 4 }} />
              </label>
              <label>Min/salle <HelpTip text="Nombre minimal absolu de surveillants requis dans chaque salle d'examen ouverte (EH-08)." />
                <input type="number" defaultValue={session.invig_min_per_room || 2} onBlur={(e) => editSessionField("invig_min_per_room", Number(e.target.value))} style={{ width: 48, marginLeft: 4 }} />
              </label>
            </div>
          )}
        </div>
        <div style={{ display: "flex", gap: 8, flexWrap: "wrap", alignItems: "center", marginTop: 10 }}>
          <strong>Ajouter période :</strong>
          <input type="text" value={newPeriod.date} onChange={(e) => setNewPeriod({ ...newPeriod, date: e.target.value })} style={{ width: 110 }} />
          <input type="text" value={newPeriod.start} onChange={(e) => setNewPeriod({ ...newPeriod, start: e.target.value })} style={{ width: 70 }} />
          <input type="text" value={newPeriod.end} onChange={(e) => setNewPeriod({ ...newPeriod, end: e.target.value })} style={{ width: 70 }} />
          <button className="btn btn-exam" onClick={addPeriod}><Plus size={14} /> Ajouter période</button>
        </div>
        <div style={{ display: "flex", gap: 6, flexWrap: "wrap", marginTop: 10, maxHeight: 110, overflow: "auto" }}>
          {periods.map((p: any) => (
            <span key={p.id} className="pill pill-exam mono" style={{ gap: 6 }}>
              {p.date} {p.start}–{p.end}
              <button style={{ border: 0, background: "transparent", cursor: "pointer", color: "var(--error)" }} onClick={() => deletePeriod(p.id)}>×</button>
            </span>
          ))}
        </div>
      </div>

      <div className="card" style={{ display: "flex", gap: 8, flexWrap: "wrap", alignItems: "flex-end" }}>
        <label><div style={{ fontSize: 11, color: "var(--ink-muted)" }}>Intitulé épreuve</div><input type="text" placeholder="Nouvelle épreuve" value={newExam.name} onChange={(e) => setNewExam({ ...newExam, name: e.target.value })} style={{ width: 170 }} /></label>
        <label><div style={{ fontSize: 11, color: "var(--ink-muted)" }}>Classe</div><select value={newExam.j || d.classes?.[0]?.j || ""} onChange={(e) => setNewExam({ ...newExam, j: e.target.value })}>{(d.classes || []).map((c: any) => <option key={c.j} value={c.j}>{c.j}</option>)}</select></label>
        <label><div style={{ fontSize: 11, color: "var(--ink-muted)" }}>Responsable</div><select value={newExam.responsible} onChange={(e) => setNewExam({ ...newExam, responsible: e.target.value })}><option value="">Auto</option>{(d.teachers || []).map((t: any) => <option key={t.id} value={t.id}>{t.name}</option>)}</select></label>
        <label><div style={{ fontSize: 11, color: "var(--ink-muted)" }}>Durée (min)</div><input type="number" value={newExam.duration_min} onChange={(e) => setNewExam({ ...newExam, duration_min: Number(e.target.value) })} style={{ width: 70 }} /></label>
        <label><div style={{ fontSize: 11, color: "var(--ink-muted)" }}>Passages</div><input type="number" min={1} value={newExam.passages} onChange={(e) => setNewExam({ ...newExam, passages: Number(e.target.value) })} style={{ width: 60 }} /></label>
        <button className="btn btn-exam" onClick={addExam}><Plus size={14} /> Ajouter épreuve</button>
      </div>

      <div className="grid-2">
        <div className="card" style={{ maxHeight: 540, overflow: "auto" }}>
          <h3 style={{ marginBottom: 8 }}>Épreuves ({exams.length}) — éditables (§6.10)</h3>
          <table>
            <thead>
              <tr>
                <th>Épreuve</th>
                <th>Classe</th>
                <th>Resp. <HelpTip text="Enseignant responsable de l'épreuve (doit surveiller la salle principale — contrainte EH-07)." /></th>
                <th>Min <HelpTip text="Durée nominale de l'épreuve en minutes (avant majoration tiers-temps)." /></th>
                <th>Pass. <HelpTip text="Nombre de passages / vagues distincts (utile pour les épreuves orales ou en labo)." /></th>
                <th>Div. <HelpTip text="Divisible : autorise à répartir les candidats d'une même épreuve sur plusieurs salles simultanément (EH-12)." /></th>
                <th>Coef <HelpTip text="Coefficient de l'épreuve (influence la priorité et l'espacement entre examens d'un étudiant)." /></th>
                <th></th>
              </tr>
            </thead>
            <tbody>
              {exams.map((ex: any) => (
                <tr key={ex.id}>
                  <td><input type="text" defaultValue={ex.name || ex.m} onBlur={(e) => editExam(ex.id, "name", e.target.value)} style={{ width: 135 }} /></td>
                  <td>
                    <select value={ex.j} onChange={(e) => editExam(ex.id, "j", e.target.value)}>
                      {(d.classes || []).map((c: any) => <option key={c.j} value={c.j}>{c.j}</option>)}
                    </select>
                  </td>
                  <td>
                    <select value={ex.responsible || ""} onChange={(e) => editExam(ex.id, "responsible", e.target.value || null)} style={{ maxWidth: 105 }}>
                      <option value="">—</option>
                      {(d.teachers || []).map((t: any) => <option key={t.id} value={t.id}>{t.name}</option>)}
                    </select>
                  </td>
                  <td><input type="number" defaultValue={ex.duration_min} onBlur={(e) => editExam(ex.id, "duration_min", Number(e.target.value))} style={{ width: 54 }} /></td>
                  <td><input type="number" min={1} defaultValue={ex.passages || 1} onBlur={(e) => editExam(ex.id, "passages", Number(e.target.value))} style={{ width: 44 }} /></td>
                  <td><input type="checkbox" checked={ex.divisible !== false} onChange={(e) => editExam(ex.id, "divisible", e.target.checked)} title="Divisible multi-salles" /></td>
                  <td><input type="number" step="0.5" defaultValue={ex.coef} onBlur={(e) => editExam(ex.id, "coef", Number(e.target.value))} style={{ width: 46 }} /></td>
                  <td><button className="btn" style={{ padding: "2px 6px" }} onClick={() => deleteExam(ex.id)}><Trash2 size={12} /></button></td>
                </tr>
              ))}
            </tbody>
          </table>
        </div>

        <div className="card" style={{ maxHeight: 540, overflow: "auto" }}>
          <div style={{ display: "flex", justifyContent: "space-between", alignItems: "center", gap: 8, marginBottom: 8, flexWrap: "wrap" }}>
            <h3>Étudiants ({filteredStudents.length} / {students.length}) · {enrollments.length} inscr. (§6.11)</h3>
            <input type="text" placeholder="Rechercher matricule, classe, AJAC..." value={stuSearch} onChange={(e) => { setStuSearch(e.target.value); setStuPage(0); }} style={{ width: 190 }} />
          </div>

          <div style={{ display: "flex", gap: 6, flexWrap: "wrap", marginBottom: 10 }}>
            <input type="text" placeholder="Matricule" value={newStudent.id} onChange={(e) => setNewStudent({ ...newStudent, id: e.target.value })} style={{ width: 85 }} />
            <input type="text" placeholder="Nom" value={newStudent.name} onChange={(e) => setNewStudent({ ...newStudent, name: e.target.value })} style={{ width: 95 }} />
            <select value={newStudent.class_id || d.classes?.[0]?.j || ""} onChange={(e) => setNewStudent({ ...newStudent, class_id: e.target.value })}>
              {(d.classes || []).map((c: any) => <option key={c.j} value={c.j}>{c.j}</option>)}
            </select>
            <label style={{ display: "flex", alignItems: "center", gap: 4, fontSize: 12 }}>
              <input type="checkbox" checked={newStudent.pmr} onChange={(e) => setNewStudent({ ...newStudent, pmr: e.target.checked })} /> PMR
            </label>
            <button className="btn btn-exam" onClick={addStudent}><Plus size={14} /></button>
          </div>

          <div style={{ display: "flex", gap: 6, flexWrap: "wrap", marginBottom: 10, padding: 8, borderRadius: 8, background: "var(--surface)" }}>
            <select value={enrStudent || students[0]?.id || ""} onChange={(e) => setEnrStudent(e.target.value)} style={{ width: 135 }}>
              {students.map((s: any) => <option key={s.id} value={s.id}>{s.id} ({s.class_id})</option>)}
            </select>
            <select value={enrExam || exams[0]?.id || ""} onChange={(e) => setEnrExam(e.target.value)} style={{ flex: 1, minWidth: 140 }}>
              {exams.map((ex: any) => <option key={ex.id} value={ex.id}>{ex.j} — {ex.name}</option>)}
            </select>
            <button className="btn btn-exam" onClick={addEnrollment} style={{ fontSize: 12 }}>+ Inscrire</button>
          </div>

          <table>
            <thead>
              <tr>
                <th>Matricule</th>
                <th>Classe</th>
                <th>Statut <HelpTip text="Normal : inscrit uniquement à sa promo. AJAC : inscrit à N et à des modules de N-1 (prévention des conflits EH-02)." /></th>
                <th>1/3 temps <HelpTip text="Tiers-temps (+33 % de durée : ex. une épreuve de 120 min devient 160 min, donc requiert une période ≥ 160 min — contraintes EH-03/T-15)." /></th>
                <th>PMR <HelpTip text="Personne à Mobilité Réduite : impose une salle d'examen accessible PMR (rampe/ascenseur — contrainte H-22)." /></th>
              </tr>
            </thead>
            <tbody>
              {pageStudents.map((st: any) => (
                <tr key={st.id}>
                  <td className="mono">{st.id}</td>
                  <td>{st.class_id}</td>
                  <td>
                    <select value={st.status || "normal"} onChange={(e) => editStudent(st.id, "status", e.target.value)}>
                      <option value="normal">Normal</option>
                      <option value="AJAC">AJAC</option>
                    </select>
                  </td>
                  <td>
                    <input
                      type="checkbox"
                      checked={st.adjustment_factor > 1.01}
                      onChange={(e) => editStudent(st.id, "adjustment_factor", e.target.checked ? 1.333333 : 1.0)}
                    />
                  </td>
                  <td>
                    <input type="checkbox" checked={!!st.pmr} onChange={(e) => editStudent(st.id, "pmr", e.target.checked)} />
                  </td>
                </tr>
              ))}
            </tbody>
          </table>

          {maxPage > 0 && (
            <div style={{ display: "flex", justifyContent: "space-between", alignItems: "center", marginTop: 10 }}>
              <button className="btn" disabled={stuPage === 0} onClick={() => setStuPage((p) => p - 1)}>← Précédent</button>
              <span className="mono" style={{ fontSize: 12 }}>Page {stuPage + 1} / {maxPage + 1}</span>
              <button className="btn" disabled={stuPage >= maxPage} onClick={() => setStuPage((p) => p + 1)}>Suivant →</button>
            </div>
          )}
        </div>
      </div>
    </div>
  );
};
