import React, { useState } from "react";
import { Download, Archive, EyeOff } from "lucide-react";
import { ProblemMode, ProjectFull } from "../types";
import { apiUrl } from "../api";

interface Props {
  project: ProjectFull;
  mode: ProblemMode;
}

export const ReportsExportsView: React.FC<Props> = ({ project, mode }) => {
  const [pseudo, setPseudo] = useState(false);
  const [filterClass, setFilterClass] = useState(project.data.classes?.[0]?.j || "");
  const [filterSection, setFilterSection] = useState("");
  const [filterTp, setFilterTp] = useState("");
  const [filterTeacher, setFilterTeacher] = useState(project.data.teachers?.[0]?.id || "");
  const sc = project.scenarios[0];
  const sol = sc?.solutions.find((s) => s.problem === mode && s.origin === "generated") || sc?.solutions.find((s) => s.problem === mode);

  const d = project.data;
  const selClassObj = (d.classes || []).find((c: any) => c.j === filterClass);
  const classSections: any[] = selClassObj?.sections || [];
  const hasMultipleSections = classSections.length > 1;
  const tpOptions: { sec: string; l: string; label: string }[] = [];
  classSections.forEach((sec: any) => {
    if (filterSection && String(sec.k) !== filterSection) return;
    (sec.tp_groups || []).forEach((g: any) => {
      tpOptions.push({
        sec: String(sec.k),
        l: g.l,
        label: hasMultipleSections && !filterSection ? `Sec.${sec.k} · ${g.l}` : g.l,
      });
    });
  });
  const selFiliere = selClassObj?.filiere || "";
  const fcObj = (d.filiere_coordinators || {})[selFiliere] || {};
  const activeCoordName = fcObj.name || d.meta?.coordinator_name || "Responsable pédagogique";
  const activeCoordTitle = fcObj.title || (selFiliere ? `${d.meta?.coordinator_title || "Coordinateur de la filière"} : ${selFiliere}` : d.meta?.coordinator_title || "");
  const activeCoordEmail = fcObj.email || d.meta?.coordinator_email || "";

  const subQuery = `${filterSection ? `&filter_section=${encodeURIComponent(filterSection)}` : ""}${filterTp ? `&filter_tp=${encodeURIComponent(filterTp)}` : ""}`;
  const scopeLabel = [filterClass, filterSection ? `Sec.${filterSection}` : "", filterTp].filter(Boolean).join(" · ");
  const x: any[] = sol?.problem === "timetable" ? (sol.solution?.x || []) : [];
  const rooms = (d.rooms || []).filter((r: any) => r.active !== false);

  const roomOcc = rooms.map((r: any) => {
    const cnt = x.filter((item) => item.i === r.id).length;
    return { id: r.id, cnt, pct: Math.min(100, Math.round((cnt / 24) * 100)) };
  });

  const teachLoad = (d.teachers || []).map((t: any, idx: number) => {
    const mins = x
      .filter((item) => (item.n || []).includes(t.id))
      .reduce((acc, item) => {
        const [sh, sm] = item.t.start.split(":").map(Number);
        const [eh, em] = item.t.end.split(":").map(Number);
        return acc + (eh * 60 + em - (sh * 60 + sm));
      }, 0);
    return { name: pseudo ? `Enseignant ${String(idx + 1).padStart(2, "0")}` : t.name, hours: +(mins / 60).toFixed(1), max: Math.round((t.max_week_min || 1080) / 60) };
  });

  return (
    <div style={{ display: "flex", flexDirection: "column", gap: 16 }}>
      <div className="card" style={{ display: "flex", justifyContent: "space-between", alignItems: "center", flexWrap: "wrap", gap: 12 }}>
        <div>
          <h2>Rapports & Exports documentaires (format matriciel)</h2>
          <div style={{ color: "var(--ink-muted)" }}>PDF et Excel structurés au format matriciel hebdomadaire, CSV, iCal (.ics), archive .plan et lot ZIP.</div>
        </div>
        <label style={{ display: "flex", alignItems: "center", gap: 8, padding: "8px 12px", borderRadius: 10, background: "var(--surface)", border: "1px solid var(--border)" }}>
          <input type="checkbox" checked={pseudo} onChange={(e) => setPseudo(e.target.checked)} />
          <EyeOff size={15} />
          <span><strong>Pseudonymisation à l'export</strong> (FR-094 · Loi 09-08)</span>
        </label>
      </div>

      <div className="card">
        <h3 style={{ marginBottom: 12 }}>Téléchargements ({mode === "exams" ? "Session d'examens" : "Emplois du temps"})</h3>
        {!sol ? (
          <div style={{ color: "var(--ink-muted)" }}>Générez d'abord une solution pour exporter les documents.</div>
        ) : mode === "timetable" ? (
          <div style={{ display: "flex", flexDirection: "column", gap: 12 }}>
            <div style={{ display: "flex", gap: 10, flexWrap: "wrap", alignItems: "center" }}>
              <select
                value={filterClass}
                onChange={(e) => {
                  setFilterClass(e.target.value);
                  setFilterSection("");
                  setFilterTp("");
                }}
              >
                {(d.classes || []).map((c: any) => <option key={c.j} value={c.j}>{c.j}</option>)}
              </select>
              {hasMultipleSections && (
                <select
                  value={filterSection}
                  onChange={(e) => {
                    setFilterSection(e.target.value);
                    setFilterTp("");
                  }}
                  aria-label="Section à exporter"
                >
                  <option value="">Toutes sections</option>
                  {classSections.map((sec: any) => (
                    <option key={sec.k} value={String(sec.k)}>Section {sec.k}</option>
                  ))}
                </select>
              )}
              {tpOptions.length > 0 && (
                <select
                  value={filterTp ? `${filterSection}::${filterTp}` : ""}
                  onChange={(e) => {
                    const val = e.target.value;
                    if (!val) {
                      setFilterTp("");
                      return;
                    }
                    const [secVal, tpVal] = val.split("::");
                    if (!filterSection && secVal) setFilterSection(secVal);
                    setFilterTp(tpVal || "");
                  }}
                  aria-label="Groupe TP à exporter"
                >
                  <option value="">Tous groupes TP</option>
                  {tpOptions.map((opt) => (
                    <option key={`${opt.sec}::${opt.l}`} value={`${opt.sec}::${opt.l}`}>
                      TP {opt.label}
                    </option>
                  ))}
                </select>
              )}
              <a className="btn btn-primary" href={apiUrl(`/api/solutions/${sol.id}/export/pdf?filter_class=${encodeURIComponent(filterClass)}${subQuery}&pseudo=${pseudo}`)}>
                <Download size={14} /> PDF ({scopeLabel})
              </a>
              <a className="btn" href={apiUrl(`/api/solutions/${sol.id}/export/pdf?pseudo=${pseudo}`)}>
                <Download size={14} /> PDF Global (toutes promos)
              </a>
              <a className="btn" href={apiUrl(`/api/solutions/${sol.id}/export/xlsx?${(filterSection || filterTp) ? `filter_class=${encodeURIComponent(filterClass)}${subQuery}&` : ""}pseudo=${pseudo}`)}>
                <Download size={14} /> Excel Tableaux (.xlsx)
              </a>
              <a className="btn" href={apiUrl(`/api/solutions/${sol.id}/export/csv?pseudo=${pseudo}`)}>
                <Download size={14} /> CSV
              </a>
              <a className="btn" href={apiUrl(`/api/solutions/${sol.id}/export/ics?filter_class=${encodeURIComponent(filterClass)}${subQuery}&pseudo=${pseudo}`)}>
                <Download size={14} /> iCalendar ({scopeLabel}) (.ics)
              </a>
              <a className="btn btn-success" href={apiUrl(`/api/solutions/${sol.id}/export/zip?pseudo=${pseudo}`)}>
                <Archive size={14} /> Tout exporter (.zip)
              </a>
              <a className="btn" href={apiUrl(`/api/projects/${project.id}/export-plan`)}>
                <Download size={14} /> Archive .plan
              </a>
            </div>
            <div style={{ fontSize: 12, color: "var(--ink-muted)", padding: "6px 10px", borderRadius: 8, background: "var(--surface)" }}>
              Signataire affiché sur les exports de <strong>{selFiliere || filterClass}</strong> :{" "}
              <strong>{activeCoordName}</strong> — {activeCoordTitle} ({activeCoordEmail})
            </div>
            <div style={{ display: "flex", gap: 10, flexWrap: "wrap", alignItems: "center", paddingTop: 10, borderTop: "1px solid var(--border)" }}>
              <span style={{ fontSize: 13, fontWeight: 600 }}>Export individuel enseignant :</span>
              <select value={filterTeacher} onChange={(e) => setFilterTeacher(e.target.value)}>
                {(d.teachers || []).map((t: any) => <option key={t.id} value={t.id}>{t.name}</option>)}
              </select>
              <a className="btn" href={apiUrl(`/api/solutions/${sol.id}/export/pdf?filter_teacher=${encodeURIComponent(filterTeacher)}&pseudo=${pseudo}`)}>
                <Download size={14} /> PDF Enseignant
              </a>
              <a className="btn" href={apiUrl(`/api/solutions/${sol.id}/export/ics?filter_teacher=${encodeURIComponent(filterTeacher)}&pseudo=${pseudo}`)}>
                <Download size={14} /> iCalendar Enseignant (.ics)
              </a>
            </div>
          </div>
        ) : (
          <div style={{ display: "flex", gap: 10, flexWrap: "wrap" }}>
            <a className="btn btn-exam" href={apiUrl(`/api/solutions/${sol.id}/export/pdf?doc_type=calendar&pseudo=${pseudo}`)}>
              <Download size={14} /> PDF Calendrier (format tableau)
            </a>
            <a className="btn" href={apiUrl(`/api/solutions/${sol.id}/export/xlsx?pseudo=${pseudo}`)}>
              <Download size={14} /> Excel Tableaux (.xlsx)
            </a>
            <a className="btn" href={apiUrl(`/api/solutions/${sol.id}/export/pdf?doc_type=convocations&pseudo=${pseudo}`)}>
              <Download size={14} /> PDF Convocations surveillants
            </a>
            <a className="btn" href={apiUrl(`/api/solutions/${sol.id}/export/pdf?doc_type=seating&pseudo=${pseudo}`)}>
              <Download size={14} /> PDF Listes d'émargement & Places
            </a>
            <a className="btn btn-success" href={apiUrl(`/api/solutions/${sol.id}/export/zip?pseudo=${pseudo}`)}>
              <Archive size={14} /> Lot complet Examens (.zip)
            </a>
          </div>
        )}
      </div>

      {sol && mode === "timetable" && (
        <div className="grid-2">
          <div className="card" style={{ maxHeight: 420, overflow: "auto" }}>
            <h3 style={{ marginBottom: 10 }}>Occupation des salles ({roomOcc.length})</h3>
            <div style={{ display: "flex", flexDirection: "column", gap: 6 }}>
              {roomOcc.map((r: any) => (
                <div key={r.id} style={{ display: "grid", gridTemplateColumns: "110px 1fr 48px", alignItems: "center", gap: 8 }}>
                  <span className="mono" style={{ fontSize: 12 }}>{r.id}</span>
                  <div style={{ height: 10, background: "var(--surface)", borderRadius: 99, overflow: "hidden" }}>
                    <div style={{ width: `${r.pct}%`, height: "100%", background: "var(--primary)" }} />
                  </div>
                  <span className="mono" style={{ fontSize: 11, textAlign: "right" }}>{r.pct}%</span>
                </div>
              ))}
            </div>
          </div>

          <div className="card" style={{ maxHeight: 420, overflow: "auto" }}>
            <h3 style={{ marginBottom: 10 }}>Charge hebdomadaire enseignants ({teachLoad.length})</h3>
            <div style={{ display: "flex", flexDirection: "column", gap: 6 }}>
              {teachLoad.map((t: any, idx: number) => (
                <div key={idx} style={{ display: "grid", gridTemplateColumns: "150px 1fr 56px", alignItems: "center", gap: 8 }}>
                  <span style={{ fontSize: 12, overflow: "hidden", textOverflow: "ellipsis", whiteSpace: "nowrap" }}>{t.name}</span>
                  <div style={{ height: 10, background: "var(--surface)", borderRadius: 99, overflow: "hidden" }}>
                    <div style={{ width: `${Math.min(100, (t.hours / t.max) * 100)}%`, height: "100%", background: "var(--success)" }} />
                  </div>
                  <span className="mono" style={{ fontSize: 11, textAlign: "right" }}>{t.hours}h</span>
                </div>
              ))}
            </div>
          </div>
        </div>
      )}
    </div>
  );
};
