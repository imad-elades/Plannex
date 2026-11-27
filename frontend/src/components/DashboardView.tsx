import React, { useMemo, useState } from "react";
import {
  CheckCircle2, AlertTriangle, Play, RotateCcw, Sparkles, FileSpreadsheet,
  PlusCircle, Upload, Trash2, Users, Building2, BookOpen, GraduationCap
} from "lucide-react";
import { ProjectFull, ProblemMode } from "../types";
import { api } from "../api";

const CHART_PALETTE = [
  "#3B5BDB", "#0CA678", "#7048E8", "#0284C7", "#D97706", "#E0315A", "#059669", "#9333EA",
];

interface Props {
  project: ProjectFull;
  mode: ProblemMode;
  onNavigate: (tab: string) => void;
  onRefresh: (targetId?: string) => Promise<void>;
  onToast: (msg: string) => void;
}

function Ring({ pct, label, count, color }: { pct: number; label: string; count: string; color: string }) {
  const r = 26;
  const c = 2 * Math.PI * r;
  const offset = c - (Math.min(100, Math.max(0, pct)) / 100) * c;
  return (
    <div style={{ display: "flex", alignItems: "center", gap: 12, padding: "10px 12px", border: "1px solid var(--border)", borderRadius: 12, background: "var(--card)" }}>
      <svg className="ring-svg" width="64" height="64" viewBox="0 0 64 64">
        <circle cx="32" cy="32" r={r} fill="none" stroke="var(--surface)" strokeWidth="6.5" />
        <circle
          className="ring-progress"
          cx="32"
          cy="32"
          r={r}
          fill="none"
          stroke={color}
          strokeWidth="6.5"
          strokeDasharray={c}
          strokeDashoffset={offset}
          strokeLinecap="round"
          transform="rotate(-90 32 32)"
        />
        <text x="32" y="36" textAnchor="middle" fontSize="13" fontWeight="700" fill="var(--ink)">
          {pct}%
        </text>
      </svg>
      <div>
        <div style={{ fontWeight: 700, fontSize: 14 }}>{label}</div>
        <div style={{ color: "var(--ink-muted)", fontSize: 12 }}>{count}</div>
      </div>
    </div>
  );
}

export const DashboardView: React.FC<Props> = ({ project, mode, onNavigate, onRefresh, onToast }) => {
  const [diag, setDiag] = useState<any>(null);
  const [busy, setBusy] = useState(false);
  const [wizardOpen, setWizardOpen] = useState(false);
  const [hoveredFil, setHoveredFil] = useState<string | null>(null);
  const [newName, setNewName] = useState("Mon Établissement — 2026-2027");
  const [newInst, setNewInst] = useState("Faculté / École d'Ingénieurs");

  const d = project.data;
  const sc = project.scenarios[0];
  const latestSol = sc?.solutions.find((s) => s.problem === mode && s.origin === "generated");
  const officialSol = sc?.solutions.find((s) => s.origin === "imported");

  const stats = useMemo(() => {
    const classes: any[] = d.classes || [];
    const rooms: any[] = d.rooms || [];
    const teachers: any[] = d.teachers || [];
    const subjects: any[] = d.subjects || [];
    const services: any[] = d.services || [];
    const students: any[] = d.students || [];

    const totalStudents = classes.reduce((acc, c) => acc + (Number(c.size) || 0), 0);
    const activePromos = classes.filter((c) => !c.in_internship).length;
    const pfePromos = classes.filter((c) => c.in_internship).length;

    const ajacCount = students.filter((s) => s.status === "AJAC").length;
    const tiersCount = students.filter((s) => (s.adjustment_factor || 1) > 1.01).length;
    const pmrStuCount = students.filter((s) => s.pmr).length;

    const activeRooms = rooms.filter((r) => r.active !== false);
    const totalCourseSeats = activeRooms.reduce((acc, r) => acc + (Number(r.capacity) || 0), 0);
    const totalExamSeats = activeRooms.reduce((acc, r) => acc + (Number(r.exam_capacity) || 0), 0);
    const pmrRooms = activeRooms.filter((r) => r.accessible_pmr !== false).length;

    const totalWeeklyHours = Math.round(
      services.reduce((acc, s) => acc + ((Number(s.H) || 0) * (Number(s.duration_min) || 0)) / 60, 0)
    );
    const permTeachers = teachers.filter((t) => t.status !== "vacataire").length;
    const vacTeachers = teachers.filter((t) => t.status === "vacataire").length;

    // Distribution by Filière
    const filMap: Record<string, { label: string; count: number; promos: number }> = {};
    classes.forEach((c) => {
      const fKey = (c.filiere || String(c.j).split("_")[0] || "Autre").trim();
      if (!filMap[fKey]) filMap[fKey] = { label: fKey, count: 0, promos: 0 };
      filMap[fKey].count += Number(c.size) || 0;
      filMap[fKey].promos += 1;
    });
    const byFiliere = Object.values(filMap)
      .sort((a, b) => b.count - a.count)
      .map((item, idx) => ({
        ...item,
        pct: totalStudents > 0 ? (item.count / totalStudents) * 100 : 0,
        color: CHART_PALETTE[idx % CHART_PALETTE.length],
      }));

    // Sorted promotions
    const byClass = [...classes].sort((a, b) => (Number(b.size) || 0) - (Number(a.size) || 0));
    const maxClassSize = Math.max(1, ...byClass.map((c) => Number(c.size) || 0));

    // Room categories + service kind mix
    const roomCategories = [
      { label: "Cours (lecture)", count: activeRooms.filter((r) => (r.types || []).includes("lecture")).length, color: "#3B5BDB" },
      { label: "Amphithéâtres", count: activeRooms.filter((r) => (r.types || []).includes("amphi")).length, color: "#7048E8" },
      { label: "Salles Info", count: activeRooms.filter((r) => (r.types || []).includes("computer")).length, color: "#0CA678" },
      { label: "Laboratoires TP", count: activeRooms.filter((r) => (r.types || []).some((t: string) => t.startsWith("lab"))).length, color: "#D97706" },
    ];
    const maxRoomCat = Math.max(1, ...roomCategories.map((x) => x.count));

    const kindHours = ["CM", "TD", "TP"].map((k, idx) => {
      const hrs = Math.round(
        services
          .filter((s) => s.kind === k)
          .reduce((acc, s) => acc + ((Number(s.H) || 0) * (Number(s.duration_min) || 0)) / 60, 0)
      );
      return { kind: k, hours: hrs, color: CHART_PALETTE[idx] };
    });
    const maxKindH = Math.max(1, ...kindHours.map((x) => x.hours));

    return {
      totalStudents, activePromos, pfePromos, classesCount: classes.length,
      ajacCount, tiersCount, pmrStuCount,
      activeRoomsCount: activeRooms.length, totalRoomsCount: rooms.length,
      totalCourseSeats, totalExamSeats, pmrRooms,
      subjectsCount: subjects.length, servicesCount: services.length, totalWeeklyHours,
      teachersCount: teachers.length, permTeachers, vacTeachers,
      byFiliere, byClass, maxClassSize, roomCategories, maxRoomCat, kindHours, maxKindH,
    };
  }, [d]);

  const runDiagnostic = async () => {
    setBusy(true);
    try {
      const res = await api.post(`/api/projects/${project.id}/validate?problem=${mode}&scenario_id=${sc.id}`);
      setDiag(res.report);
      onToast(res.report.valid ? "Diagnostic OK : données prêtes pour la génération." : "Problèmes détectés dans les données.");
    } catch (e: any) {
      onToast(e.message);
    } finally {
      setBusy(false);
    }
  };

  const evaluateOfficial = async () => {
    setBusy(true);
    try {
      const res = await api.post(`/api/projects/${project.id}/evaluate-official`);
      await onRefresh();
      onToast(`EDT officiel évalué : ${res.evaluate.hard_violations} dures, ${res.evaluate.soft_cost.toFixed(1)} souple.`);
    } catch (e: any) {
      onToast(e.message);
    } finally {
      setBusy(false);
    }
  };

  const resetDemo = async (kind: "full" | "empty" = "all" as any) => {
    const label = kind === "empty" ? "la Démo Vide (Gabarit Vierge)" : "les projets de démonstration Plannex";
    if (!window.confirm(`Réinitialiser ${label} ? Les modifications locales des démos seront remises à zéro.`)) return;
    setBusy(true);
    try {
      const res = await api.post<any>(`/api/projects/demo/reset?kind=${kind}`);
      await onRefresh(res?.id);
      setDiag(null);
      onToast(kind === "empty" ? "Démo Vide réinitialisée." : "Démos Plannex réinitialisées (Complète + Vide).");
    } catch (e: any) {
      onToast(e.message);
    } finally {
      setBusy(false);
    }
  };

  const createProject = async () => {
    try {
      const res = await api.post<any>("/api/projects", { name: newName, institution: newInst, year: "2026-2027" });
      setWizardOpen(false);
      await onRefresh(res?.id);
      onToast("Nouveau projet créé.");
    } catch (e: any) {
      onToast(e.message);
    }
  };

  const importPlanFile = async (e: React.ChangeEvent<HTMLInputElement>) => {
    const file = e.target.files?.[0];
    if (!file) return;
    try {
      const parsed = JSON.parse(await file.text());
      const res = await api.post<any>("/api/projects/import-plan", parsed);
      await onRefresh(res?.id);
      onToast(`Projet « ${parsed.name || file.name} » importé.`);
    } catch (err: any) {
      onToast("Fichier .plan invalide : " + err.message);
    }
  };

  return (
    <div style={{ display: "flex", flexDirection: "column", gap: 18 }}>
      <div style={{ display: "flex", justifyContent: "space-between", alignItems: "flex-end", flexWrap: "wrap", gap: 12 }}>
        <div>
          <div style={{ fontSize: 12, fontWeight: 700, color: mode === "exams" ? "var(--exam)" : "var(--primary)", letterSpacing: "0.08em" }}>
            TABLEAU DE BORD · {mode === "exams" ? "SESSION D'EXAMENS" : "EMPLOIS DU TEMPS"}
          </div>
          <h1 style={{ fontSize: 30 }}>{project.name}</h1>
          <div style={{ color: "var(--ink-muted)" }}>
            {d.meta?.institution} · {d.meta?.period} · Moteur C11 <span className="mono">planc 0.1.0</span>
          </div>
          {(d.classes || []).some((c: any) => c.in_internship) && (
            <div className="pill pill-ok" style={{ marginTop: 6 }}>
              Stage PFE actif : {(d.classes || []).filter((c: any) => c.in_internship).map((c: any) => c.j).join(", ")} — salles libérées pour les autres promotions !
            </div>
          )}
        </div>
        <div style={{ display: "flex", gap: 8, flexWrap: "wrap" }}>
          <button className="btn" onClick={() => setWizardOpen(true)}>
            <PlusCircle size={15} /> Nouveau projet
          </button>
          <label className="btn" style={{ cursor: "pointer" }}>
            <Upload size={15} /> Importer .plan
            <input type="file" accept=".plan,.json" hidden onChange={importPlanFile} />
          </label>
          <button className="btn" onClick={() => resetDemo("full")} disabled={busy} title="Réinitialiser la démo synthétique complète">
            <RotateCcw size={15} /> Démo complète
          </button>
          <button className="btn" onClick={() => resetDemo("empty")} disabled={busy} title="Ouvrir ou réinitialiser la démo vide">
            <RotateCcw size={15} /> Démo vide
          </button>
          {!project.is_demo && (
            <button
              className="btn"
              onClick={async () => {
                if (!window.confirm(`Supprimer définitivement le projet « ${project.name} » ?`)) return;
                try {
                  const r = await fetch(`/api/projects/${project.id}`, { method: "DELETE" });
                  if (!r.ok) {
                    const msg = await r.text();
                    return onToast(msg || "Impossible de supprimer ce projet.");
                  }
                  await onRefresh();
                  onToast("Projet supprimé.");
                } catch (err: any) {
                  onToast(err?.message || "Erreur lors de la suppression du projet.");
                }
              }}
            >
              <Trash2 size={15} /> Supprimer ce projet
            </button>
          )}
          {d.official_edt_reference && mode === "timetable" && (
            <button className="btn" onClick={evaluateOfficial} disabled={busy}>
              <FileSpreadsheet size={15} /> Évaluer EDT officiel
            </button>
          )}
          <button className={mode === "exams" ? "btn btn-exam" : "btn btn-primary"} onClick={() => onNavigate("generate")}>
            <Play size={15} /> Générer maintenant
          </button>
        </div>
      </div>

      {/* Executive KPI Strip */}
      <div className="grid-4">
        <div className="card kpi-card anim-stagger-1">
          <div className="kpi-icon" style={{ background: "rgba(47,111,235,.12)", color: "var(--primary)" }}>
            <Users size={18} />
          </div>
          <div style={{ paddingRight: 44 }}>
            <div style={{ fontSize: 12, color: "var(--ink-muted)", fontWeight: 600 }}>Effectif Étudiants</div>
            <div style={{ fontSize: 28, fontWeight: 800, lineHeight: 1.15, marginTop: 4 }}>{stats.totalStudents}</div>
          </div>
          <div style={{ display: "flex", gap: 6, flexWrap: "wrap", marginTop: 4 }}>
            <span className="pill pill-info">{stats.classesCount} promos</span>
            {stats.ajacCount > 0 && <span className="pill pill-warn">{stats.ajacCount} AJAC</span>}
            {stats.tiersCount > 0 && <span className="pill pill-exam">{stats.tiersCount} 1/3 tps</span>}
          </div>
        </div>

        <div className="card kpi-card anim-stagger-2">
          <div className="kpi-icon" style={{ background: "rgba(14,159,138,.12)", color: "var(--success)" }}>
            <Building2 size={18} />
          </div>
          <div style={{ paddingRight: 44 }}>
            <div style={{ fontSize: 12, color: "var(--ink-muted)", fontWeight: 600 }}>Salles & Capacité</div>
            <div style={{ fontSize: 28, fontWeight: 800, lineHeight: 1.15, marginTop: 4 }}>
              {stats.activeRoomsCount}<span style={{ fontSize: 14, color: "var(--ink-muted)", fontWeight: 600 }}> / {stats.totalRoomsCount}</span>
            </div>
          </div>
          <div style={{ fontSize: 12, color: "var(--ink-muted)", marginTop: 4 }}>
            <strong>{stats.totalCourseSeats}</strong> places cours · <strong>{stats.totalExamSeats}</strong> exam · {stats.pmrRooms} PMR
          </div>
        </div>

        <div className="card kpi-card anim-stagger-3">
          <div className="kpi-icon" style={{ background: "rgba(122,77,232,.12)", color: "var(--exam)" }}>
            <BookOpen size={18} />
          </div>
          <div style={{ paddingRight: 44 }}>
            <div style={{ fontSize: 12, color: "var(--ink-muted)", fontWeight: 600 }}>Modules & Charge</div>
            <div style={{ fontSize: 28, fontWeight: 800, lineHeight: 1.15, marginTop: 4 }}>{stats.subjectsCount}</div>
          </div>
          <div style={{ fontSize: 12, color: "var(--ink-muted)", marginTop: 4 }}>
            <strong>{stats.servicesCount}</strong> services · <strong>{stats.totalWeeklyHours} h</strong>/semaine
          </div>
        </div>

        <div className="card kpi-card anim-stagger-4">
          <div className="kpi-icon" style={{ background: "rgba(217,119,6,.12)", color: "var(--warning)" }}>
            <GraduationCap size={18} />
          </div>
          <div style={{ paddingRight: 44 }}>
            <div style={{ fontSize: 12, color: "var(--ink-muted)", fontWeight: 600 }}>Corps Enseignant</div>
            <div style={{ fontSize: 28, fontWeight: 800, lineHeight: 1.15, marginTop: 4 }}>{stats.teachersCount}</div>
          </div>
          <div style={{ fontSize: 12, color: "var(--ink-muted)", marginTop: 4 }}>
            <strong>{stats.permTeachers}</strong> permanents · <strong>{stats.vacTeachers}</strong> vacataires
          </div>
        </div>
      </div>

      {/* Completeness Rings (FR-004) */}
      <div className="card">
        <div style={{ display: "flex", justifyContent: "space-between", alignItems: "center", marginBottom: 12 }}>
          <h3>Complétude des données de l'établissement</h3>
          <button className="btn" onClick={runDiagnostic} disabled={busy}>
            <Sparkles size={15} /> Lancer le diagnostic C11 (planc validate)
          </button>
        </div>
        <div className="grid-4">
          <Ring
            pct={Math.round(((d.rooms?.length ? 50 : 0) + (d.buildings?.length ? 50 : 0)))}
            label="Salles & Blocs"
            count={`${d.rooms?.filter((r: any) => r.active !== false).length || 0} actives (${d.buildings?.length || 0} blocs)`}
            color="var(--primary)"
          />
          <Ring
            pct={Math.round((d.classes?.length ? 60 : 0) + (d.time?.grids?.length ? 25 : 0) + (d.cohorts?.length ? 15 : (d.classes?.length ? 15 : 0)))}
            label="Formations & AJAC"
            count={`${d.classes?.length || 0} classes · ${d.cohorts?.length || 0} cohortes`}
            color="var(--success)"
          />
          <Ring
            pct={Math.round((d.teachers?.length ? 70 : 0) + (d.teachers?.some((t: any) => t.availability) ? 30 : 0))}
            label="Enseignants"
            count={`${d.teachers?.length || 0} profils & dispos`}
            color="var(--warning)"
          />
          <Ring
            pct={
              mode === "exams"
                ? Math.round((d.exams?.length ? 40 : 0) + (d.students?.length ? 30 : 0) + (d.enrollments?.length ? 30 : 0))
                : Math.round((d.subjects?.length ? 50 : 0) + (d.services?.length ? 50 : 0))
            }
            label={mode === "exams" ? "Épreuves & Inscrits" : "Modules & Services"}
            count={mode === "exams" ? `${d.exams?.length || 0} épreuves · ${d.enrollments?.length || 0} inscr.` : `${d.subjects?.length || 0} modules · ${d.services?.length || 0} services`}
            color="var(--exam)"
          />
        </div>
      </div>

      {/* Interactive Analytics & Distributions */}
      <div className="grid-3">
        {/* Filière SVG Donut */}
        <div className="card anim-stagger-1">
          <div style={{ display: "flex", justifyContent: "space-between", alignItems: "center", marginBottom: 12 }}>
            <h3>Répartition par Filière</h3>
            <span className="pill pill-info">{stats.byFiliere.length} filières</span>
          </div>
          {stats.byFiliere.length > 0 ? (() => {
            const R = 48;
            const C = 2 * Math.PI * R;
            let accLen = 0;
            const focused = hoveredFil ? stats.byFiliere.find((x) => x.label === hoveredFil) : null;
            return (
              <div style={{ display: "flex", gap: 16, alignItems: "center", flexWrap: "wrap" }}>
                <svg width="132" height="132" viewBox="0 0 132 132" style={{ flexShrink: 0 }}>
                  <circle cx="66" cy="66" r={R} fill="none" stroke="var(--surface)" strokeWidth="16" />
                  {stats.byFiliere.map((f) => {
                    const segLen = (f.pct / 100) * C;
                    const dashOffset = -accLen;
                    accLen += segLen;
                    const isHover = hoveredFil === f.label;
                    const dimmed = hoveredFil !== null && !isHover;
                    return (
                      <circle
                        key={f.label}
                        className="donut-seg"
                        cx="66"
                        cy="66"
                        r={R}
                        fill="none"
                        stroke={f.color}
                        strokeWidth={isHover ? 20 : 16}
                        opacity={dimmed ? 0.35 : 1}
                        strokeDasharray={`${Math.max(0, segLen - 1.5)} ${C}`}
                        strokeDashoffset={dashOffset}
                        transform="rotate(-90 66 66)"
                        onMouseEnter={() => setHoveredFil(f.label)}
                        onMouseLeave={() => setHoveredFil(null)}
                      >
                        <title>{`${f.label} : ${f.count} étudiants (${f.pct.toFixed(1)} %)`}</title>
                      </circle>
                    );
                  })}
                  <text x="66" y="63" textAnchor="middle" fontSize="18" fontWeight="800" fill="var(--ink)">
                    {focused ? focused.count : stats.totalStudents}
                  </text>
                  <text x="66" y="79" textAnchor="middle" fontSize="10" fill="var(--ink-muted)">
                    {focused ? focused.label : "étudiants"}
                  </text>
                </svg>
                <div style={{ flex: 1, minWidth: 140, display: "flex", flexDirection: "column", gap: 6 }}>
                  {stats.byFiliere.map((f) => (
                    <div
                      key={f.label}
                      onMouseEnter={() => setHoveredFil(f.label)}
                      onMouseLeave={() => setHoveredFil(null)}
                      style={{
                        display: "flex", justifyContent: "space-between", alignItems: "center", fontSize: 12,
                        cursor: "pointer", padding: "2px 6px", borderRadius: 6,
                        background: hoveredFil === f.label ? "var(--surface)" : "transparent",
                      }}
                    >
                      <span style={{ display: "flex", alignItems: "center", gap: 6, fontWeight: 600 }}>
                        <span style={{ width: 9, height: 9, borderRadius: 3, background: f.color, display: "inline-block" }} />
                        {f.label}
                      </span>
                      <span className="mono" style={{ color: "var(--ink-muted)" }}>
                        <strong>{f.count}</strong> ({f.pct.toFixed(0)}%)
                      </span>
                    </div>
                  ))}
                </div>
              </div>
            );
          })() : (
            <div style={{ color: "var(--ink-muted)", fontSize: 12 }}>Aucune filière renseignée.</div>
          )}
        </div>

        {/* Promotions Horizontal Bars */}
        <div className="card anim-stagger-2">
          <div style={{ display: "flex", justifyContent: "space-between", alignItems: "center", marginBottom: 12 }}>
            <h3>Effectifs par Promotion</h3>
            <span className="pill pill-ok">{stats.activePromos} actives · {stats.pfePromos} PFE</span>
          </div>
          <div style={{ display: "flex", flexDirection: "column", gap: 8, maxHeight: 225, overflowY: "auto", paddingRight: 4 }}>
            {stats.byClass.map((c: any) => {
              const pct = Math.round(((Number(c.size) || 0) / stats.maxClassSize) * 100);
              return (
                <div key={c.j}>
                  <div style={{ display: "flex", justifyContent: "space-between", alignItems: "center", fontSize: 12, marginBottom: 3 }}>
                    <span style={{ display: "flex", alignItems: "center", gap: 5, fontWeight: 600 }}>
                      {c.j}
                      {c.dedicated_room && <span className="mono" style={{ fontSize: 10, color: "var(--primary)" }}>[{c.dedicated_room}]</span>}
                      {c.in_internship && <span className="pill pill-ok" style={{ fontSize: 10, padding: "0 6px" }}>PFE</span>}
                    </span>
                    <span className="mono" style={{ fontWeight: 700 }}>{c.size}</span>
                  </div>
                  <div className="bar-track">
                    <div
                      className="bar-fill"
                      style={{
                        width: `${pct}%`,
                        background: c.in_internship ? "var(--success)" : "var(--primary)",
                      }}
                    />
                  </div>
                </div>
              );
            })}
          </div>
        </div>

        {/* Rooms & Workload Mix */}
        <div className="card anim-stagger-3">
          <div style={{ display: "flex", justifyContent: "space-between", alignItems: "center", marginBottom: 12 }}>
            <h3>Salles & Charge Hebdomadaire</h3>
            <span className="mono" style={{ fontSize: 11, color: "var(--ink-muted)" }}>{stats.totalWeeklyHours} h/sem</span>
          </div>
          <div style={{ display: "flex", flexDirection: "column", gap: 8 }}>
            {stats.roomCategories.map((rc) => (
              <div key={rc.label}>
                <div style={{ display: "flex", justifyContent: "space-between", fontSize: 12, marginBottom: 3 }}>
                  <span style={{ fontWeight: 600 }}>{rc.label}</span>
                  <span className="mono">{rc.count} salles</span>
                </div>
                <div className="bar-track">
                  <div className="bar-fill" style={{ width: `${Math.round((rc.count / stats.maxRoomCat) * 100)}%`, background: rc.color }} />
                </div>
              </div>
            ))}
          </div>
          <div style={{ borderTop: "1px solid var(--border)", marginTop: 12, paddingTop: 10 }}>
            <div style={{ fontSize: 11, fontWeight: 700, color: "var(--ink-muted)", marginBottom: 6 }}>Volume horaire par type d'enseignement</div>
            <div style={{ display: "grid", gridTemplateColumns: "repeat(3, 1fr)", gap: 8 }}>
              {stats.kindHours.map((kh) => (
                <div key={kh.kind} style={{ padding: "6px 8px", borderRadius: 8, background: "var(--surface)", textAlign: "center" }}>
                  <div style={{ fontSize: 11, fontWeight: 700, color: kh.color }}>{kh.kind}</div>
                  <div className="mono" style={{ fontSize: 14, fontWeight: 800 }}>{kh.hours} h</div>
                </div>
              ))}
            </div>
          </div>
        </div>
      </div>

      {/* Diagnostic output */}
      {diag && (
        <div
          className="card"
          style={{
            borderLeft: `4px solid ${
              diag.valid
                ? (diag.outcome === "VALIDATED_WITH_WARNINGS" ? "var(--warning)" : "var(--success)")
                : "var(--error)"
            }`,
          }}
        >
          <div style={{ display: "flex", alignItems: "center", gap: 8, marginBottom: 6 }}>
            {diag.valid && diag.outcome !== "VALIDATED_WITH_WARNINGS" ? (
              <CheckCircle2 color="var(--success)" size={18} />
            ) : (
              <AlertTriangle color={diag.valid ? "var(--warning)" : "var(--error)"} size={18} />
            )}
            <strong>
              {diag.valid
                ? (diag.outcome === "VALIDATED_WITH_WARNINGS"
                    ? "Pré-contrôle réussi avec avertissement(s) :"
                    : "Pré-contrôle réussi : aucune impossibilité détectée.")
                : diag.messages?.some((m: any) => m.code === "EVENT_DOES_NOT_FIT_PERIOD")
                ? "Erreur de durée d'épreuve (+33 % tiers-temps supérieur aux périodes disponibles) :"
                : diag.hard_violations === 0
                ? "Erreur de validation du schéma / des références :"
                : `Infaisabilité prouvée (${diag.hard_violations} contrainte(s) bloquante(s)) :`}
            </strong>
          </div>
          {diag.messages?.length > 0 && (
            <ul style={{ margin: "6px 0 0 18px", padding: 0 }}>
              {diag.messages.map((m: any, i: number) => (
                <li key={i} style={{ marginBottom: 4 }}>
                  <span className="mono" style={{ fontSize: 11, fontWeight: 700 }}>[{m.code}]</span> {m.message}
                </li>
              ))}
            </ul>
          )}
        </div>
      )}

      {/* Latest solutions & official comparison */}
      <div className="grid-2">
        <div className="card">
          <h3 style={{ marginBottom: 10 }}>Dernière solution générée ({mode === "exams" ? "Examens" : "EDT"})</h3>
          {latestSol ? (
            <div style={{ display: "flex", flexDirection: "column", gap: 10 }}>
              <div style={{ display: "flex", gap: 8, alignItems: "center", flexWrap: "wrap" }}>
                <span className={`pill ${latestSol.valid ? "pill-ok" : "pill-err"}`}>
                  {latestSol.valid ? "✓ Valide · planc verify OK" : `⚠ ${latestSol.outcome}`}
                </span>
                <span className="pill pill-info">Dures : {latestSol.hard_violations}</span>
                <span className="pill pill-warn">Souple : {latestSol.soft_cost.toFixed(1)}</span>
                <span className="mono" style={{ fontSize: 12, color: "var(--ink-muted)" }}>
                  {latestSol.elapsed_s.toFixed(2)}s · graine {latestSol.seed}
                </span>
              </div>
              <div style={{ display: "flex", gap: 8 }}>
                <button className="btn btn-primary" onClick={() => onNavigate("results")}>
                  Voir & ajuster la grille
                </button>
                <button className="btn" onClick={() => onNavigate("reports")}>
                  Rapports & Exports
                </button>
              </div>
            </div>
          ) : (
            <div style={{ color: "var(--ink-muted)" }}>
              Aucune solution générée pour ce mode. Cliquez sur <strong>Générer maintenant</strong> pour lancer le moteur C11.
            </div>
          )}
        </div>

        {mode === "timetable" ? (
          <div className="card">
            <h3 style={{ marginBottom: 10 }}>Référence : EDT de base (comparatif)</h3>
            {officialSol ? (
              <div style={{ display: "flex", flexDirection: "column", gap: 10 }}>
                <div style={{ display: "flex", gap: 8, flexWrap: "wrap" }}>
                  <span className="pill pill-err">Dures : {officialSol.hard_violations}</span>
                  <span className="pill pill-warn">Souple : {officialSol.soft_cost.toFixed(1)}</span>
                </div>
                {latestSol && (
                  <div style={{ fontSize: 13 }}>
                    Gain de notre moteur :{" "}
                    <strong style={{ color: "var(--success)" }}>
                      {officialSol.hard_violations - latestSol.hard_violations} violations dures en moins
                    </strong>{" "}
                    et{" "}
                    <strong style={{ color: "var(--success)" }}>
                      {(officialSol.soft_cost - latestSol.soft_cost).toFixed(1)} pts de pénalité souple gagnés
                    </strong>.
                  </div>
                )}
              </div>
            ) : (
              <div style={{ color: "var(--ink-muted)" }}>
                Cliquez sur <strong>Évaluer EDT officiel</strong> pour mesurer l'EDT officiel extrait d'Excel avec les mêmes contraintes.
              </div>
            )}
          </div>
        ) : (
          <div className="card">
            <h3 style={{ marginBottom: 10 }}>Session d'examens & Invariant EH-02</h3>
            <div style={{ color: "var(--ink-muted)", fontSize: 13 }}>
              <strong>{d.exam_sessions?.[0]?.name || "Session"}</strong> · {d.exam_sessions?.[0]?.periods?.length || 0} périodes ·{" "}
              {d.exams?.length || 0} épreuves · {d.students?.length || 0} étudiants ({d.enrollments?.length || 0} inscriptions réelles).
              <div style={{ marginTop: 8 }}>
                {latestSol ? (
                  <span className={`pill ${latestSol.verified_ok && latestSol.locked_violations === 0 ? "pill-ok" : "pill-err"}`}>
                    {latestSol.verified_ok && latestSol.locked_violations === 0
                      ? `EH-02 Vérifiée : 0 chevauchement (${latestSol.hard_violations} dures)`
                      : `Attention : ${latestSol.locked_violations || 0} EH-02, ${latestSol.hard_violations} dures`}
                  </span>
                ) : (
                  <span className="pill pill-info">EH-02 Verrouillée · Aucun planning d'examens généré</span>
                )}
              </div>
            </div>
          </div>
        )}
      </div>

      {wizardOpen && (
        <div className="modal-backdrop" onClick={() => setWizardOpen(false)}>
          <div className="modal" onClick={(e) => e.stopPropagation()}>
            <h2 style={{ marginBottom: 12 }}>Assistant · Nouveau projet</h2>
            <div style={{ display: "flex", flexDirection: "column", gap: 10 }}>
              <label>
                <div>Nom du projet</div>
                <input type="text" style={{ width: "100%" }} value={newName} onChange={(e) => setNewName(e.target.value)} />
              </label>
              <label>
                <div>Établissement</div>
                <input type="text" style={{ width: "100%" }} value={newInst} onChange={(e) => setNewInst(e.target.value)} />
              </label>
              <div style={{ display: "flex", justifyContent: "flex-end", gap: 8, marginTop: 10 }}>
                <button className="btn" onClick={() => setWizardOpen(false)}>Annuler</button>
                <button className="btn btn-primary" onClick={createProject}>Créer le projet</button>
              </div>
            </div>
          </div>
        </div>
      )}
    </div>
  );
};
