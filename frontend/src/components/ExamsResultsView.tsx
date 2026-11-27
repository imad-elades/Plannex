import React, { useEffect, useState } from "react";
import { ShieldCheck, Users, Calendar, Share2, Move } from "lucide-react";
import { ProjectFull } from "../types";
import { api } from "../api";

interface Props {
  project: ProjectFull;
  onRefresh: () => Promise<void>;
  onToast: (msg: string) => void;
}

export const ExamsResultsView: React.FC<Props> = ({ project, onRefresh, onToast }) => {
  const sc = project.scenarios[0];
  const exSolutions = (sc?.solutions || []).filter((s) => s.problem === "exams");
  const activeSol = exSolutions[0];
  const [subTab, setSubTab] = useState<"calendar" | "graph" | "seating" | "invig">("calendar");
  const [graph, setGraph] = useState<{ nodes: any[]; edges: any[] } | null>(null);
  const [graphFiliere, setGraphFiliere] = useState<string>("all");
  const [ajacOnly, setAjacOnly] = useState<boolean>(false);
  const [movingIdx, setMovingIdx] = useState<number | null>(null);
  const [moveOpts, setMoveOpts] = useState<any[]>([]);
  const [selectedEvent, setSelectedEvent] = useState<string>("");
  const [hoveredGraphNode, setHoveredGraphNode] = useState<string | null>(null);

  const d = project.data;
  const exMap = Object.fromEntries((d.exams || []).map((e: any) => [e.id, e]));
  const teachMap = Object.fromEntries((d.teachers || []).map((t: any) => [t.id, t.name]));

  useEffect(() => {
    api.get(`/api/projects/${project.id}/exam-conflicts`).then(setGraph).catch(() => {});
  }, [project.id]);

  const startMove = async (idx: number) => {
    if (!activeSol) return;
    setMovingIdx(idx);
    try {
      const res = await api.post(`/api/solutions/${activeSol.id}/move-options`, { item_index: idx });
      setMoveOpts(res.options || []);
      onToast("Les périodes rouges créeraient un conflit EH-02 (interdit).");
    } catch (e: any) {
      onToast(e.message);
      setMovingIdx(null);
    }
  };

  const applyMove = async (periodId: string) => {
    if (movingIdx === null || !activeSol) return;
    try {
      await api.post(`/api/solutions/${activeSol.id}/apply-move`, { item_index: movingIdx, period: periodId });
      setMovingIdx(null);
      setMoveOpts([]);
      await onRefresh();
      onToast("Épreuve déplacée et vérifiée (0 conflit EH-02).");
    } catch (e: any) {
      onToast(e.message);
    }
  };

  const events: any[] = activeSol?.solution?.events || [];
  const seating: any[] = activeSol?.solution?.seating || [];
  const periods: any[] = d.exam_sessions?.[0]?.periods || [];
  const dates = Array.from(new Set([
    ...periods.map((p: any) => p.date),
    ...events.map((ev: any) => ev.period?.date),
  ].filter(Boolean))).sort() as string[];
  const periodSlots = Array.from(
    new Map(
      [
        ...periods.map((p: any) => ({ start: p.start, end: p.end })),
        ...events.map((ev: any) => ({ start: ev.period?.start, end: ev.period?.end })),
      ]
        .filter((s) => s.start && s.end)
        .map((s) => [`${s.start}-${s.end}`, s])
    ).values()
  ).sort((a, b) => a.start.localeCompare(b.start) || a.end.localeCompare(b.end));
  const filieres = Array.from(new Set((d.classes || []).map((c: any) => c.filiere))).filter(Boolean) as string[];

  return (
    <div style={{ display: "flex", flexDirection: "column", gap: 14 }}>
      <div className="card" style={{ padding: "12px 16px", display: "flex", justifyContent: "space-between", alignItems: "center", flexWrap: "wrap", gap: 10 }}>
        <div className="mode-switch">
          <button className={subTab === "calendar" ? "active-ex" : ""} onClick={() => setSubTab("calendar")}><Calendar size={13} /> Calendrier session</button>
          <button className={subTab === "graph" ? "active-ex" : ""} onClick={() => setSubTab("graph")}><Share2 size={13} /> Graphe de conflits (AJAC)</button>
          <button className={subTab === "seating" ? "active-ex" : ""} onClick={() => setSubTab("seating")}><Users size={13} /> Salles & Émargement</button>
          <button className={subTab === "invig" ? "active-ex" : ""} onClick={() => setSubTab("invig")}>Surveillances</button>
        </div>
        {activeSol && (
          <div style={{ display: "flex", gap: 8, alignItems: "center" }}>
            <span className="pill pill-ok"><ShieldCheck size={13} /> EH-02 : {activeSol.locked_violations} conflit</span>
            <span className="pill pill-exam">Souple : {activeSol.soft_cost.toFixed(1)}</span>
          </div>
        )}
      </div>

      {!activeSol && subTab !== "graph" && (
        <div className="card">
          <h3>Aucun planning d'examens généré</h3>
          <p style={{ color: "var(--ink-muted)" }}>Passez par l'onglet <strong>Génération C11</strong> en mode Examens pour calculer le planning, la répartition en salles et les surveillances.</p>
        </div>
      )}

      {subTab === "calendar" && activeSol && (
        <div className="card" style={{ overflowX: "auto" }}>
          {movingIdx !== null && (
            <div style={{ marginBottom: 12, padding: 10, borderRadius: 10, background: "var(--surface)", display: "flex", gap: 6, flexWrap: "wrap", alignItems: "center" }}>
              <strong>Déplacer {events[movingIdx]?.event} vers :</strong>
              {moveOpts.map((o) => (
                <button
                  key={o.period}
                  disabled={o.status === "red"}
                  onClick={() => applyMove(o.period)}
                  title={o.reason}
                  className="btn"
                  style={{
                    fontSize: 11,
                    padding: "4px 8px",
                    borderColor: o.status === "green" ? "var(--success)" : o.status === "orange" ? "#d97706" : "var(--error)",
                    color: o.status === "green" ? "var(--success)" : o.status === "orange" ? "#d97706" : "var(--error)",
                    opacity: o.status === "red" ? 0.45 : 1,
                  }}
                >
                  {o.date.slice(5)} {o.start}
                </button>
              ))}
              <button className="btn btn-danger" onClick={() => { setMovingIdx(null); setMoveOpts([]); }}>Fermer</button>
            </div>
          )}

          <table>
            <thead>
              <tr>
                <th>Date</th>
                {periodSlots.map((slot) => (
                  <th key={`${slot.start}-${slot.end}`}>{slot.start}–{slot.end}</th>
                ))}
              </tr>
            </thead>
            <tbody>
              {dates.map((dt) => (
                <tr key={dt}>
                  <td className="mono" style={{ fontWeight: 700, verticalAlign: "top" }}>{dt}</td>
                  {periodSlots.map((slot) => {
                    const evs = events
                      .map((ev, idx) => ({ ev, idx }))
                      .filter(({ ev }) => ev.period?.date === dt && ev.period?.start === slot.start && ev.period?.end === slot.end);
                    return (
                      <td key={`${slot.start}-${slot.end}`} style={{ verticalAlign: "top", minWidth: 220 }}>
                        {evs.map(({ ev, idx }) => (
                          <div key={ev.event} style={{ padding: "6px 8px", marginBottom: 6, borderRadius: 8, background: "var(--exam-soft)", borderLeft: "3px solid var(--exam)" }}>
                            <div style={{ display: "flex", justifyContent: "space-between", alignItems: "center" }}>
                              <strong style={{ fontSize: 12 }}>{exMap[ev.exam]?.name?.slice(0, 30) || ev.event}</strong>
                              <button onClick={() => startMove(idx)} style={{ border: 0, background: "transparent", color: "var(--exam)", cursor: "pointer" }} title="Déplacer">
                                <Move size={13} />
                              </button>
                            </div>
                            <div className="mono" style={{ fontSize: 11, color: "var(--ink-muted)" }}>
                              {exMap[ev.exam]?.j} · Salles: {(ev.rooms || []).map((r: any) => `${r.i}(${r.count})`).join(", ")}
                            </div>
                          </div>
                        ))}
                      </td>
                    );
                  })}
                </tr>
              ))}
            </tbody>
          </table>
        </div>
      )}

      {subTab === "graph" && graph && (
        <div className="card">
          <div style={{ display: "flex", justifyContent: "space-between", alignItems: "center", flexWrap: "wrap", gap: 10, marginBottom: 10 }}>
            <div>
              <h3>Graphe de conflits des épreuves (inscriptions réelles & AJAC)</h3>
              <div style={{ color: "var(--ink-muted)", fontSize: 13 }}>
                Les arêtes <span style={{ color: "var(--error)", fontWeight: 700 }}>roses</span> relient des épreuves de niveaux différents partagées par des étudiants AJAC.
              </div>
            </div>
            <div style={{ display: "flex", gap: 8, alignItems: "center" }}>
              <select value={graphFiliere} onChange={(e) => setGraphFiliere(e.target.value)}>
                <option value="all">Toutes les filières</option>
                {filieres.map((f) => <option key={f} value={f}>{f}</option>)}
              </select>
              <label style={{ display: "flex", alignItems: "center", gap: 5, fontSize: 12 }}>
                <input type="checkbox" checked={ajacOnly} onChange={(e) => setAjacOnly(e.target.checked)} />
                Conflits AJAC uniquement
              </label>
            </div>
          </div>

          <svg viewBox="0 0 880 500" style={{ width: "100%", height: 500, background: "var(--surface)", borderRadius: 12, border: "1px solid var(--border)" }}>
            <defs>
              <radialGradient id="nodeGrad" cx="35%" cy="35%" r="65%">
                <stop offset="0%" stopColor="#9775FA" />
                <stop offset="100%" stopColor="#5F3DC4" />
              </radialGradient>
            </defs>
            {(() => {
              let nodes = graph.nodes.filter((n) => graphFiliere === "all" || n.j.startsWith(graphFiliere));
              let edges = graph.edges;
              if (ajacOnly) {
                edges = edges.filter((e) => e.is_ajac);
                const touched = new Set(edges.flatMap((e) => [e.source, e.target]));
                nodes = nodes.filter((n) => touched.has(n.id));
              }
              const subset = nodes.slice(0, 32);
              const pos: Record<string, { x: number; y: number }> = {};
              subset.forEach((n, i) => {
                const ang = (i / Math.max(1, subset.length)) * Math.PI * 2;
                pos[n.id] = { x: 440 + Math.cos(ang) * 340, y: 250 + Math.sin(ang) * 195 };
              });
              const ajacEdges = edges.filter((e) => pos[e.source] && pos[e.target] && e.is_ajac);
              const normEdges = edges.filter((e) => pos[e.source] && pos[e.target] && !e.is_ajac).slice(0, 140);
              const isEdgeActive = (e: any) => !hoveredGraphNode || e.source === hoveredGraphNode || e.target === hoveredGraphNode;
              const activeNeighbors = hoveredGraphNode
                ? new Set(edges.filter((e) => e.source === hoveredGraphNode || e.target === hoveredGraphNode).flatMap((e) => [e.source, e.target]))
                : null;
              return (
                <>
                  {normEdges.map((e, i) => (
                    <line
                      key={`n-${i}`}
                      x1={pos[e.source].x} y1={pos[e.source].y} x2={pos[e.target].x} y2={pos[e.target].y}
                      stroke={hoveredGraphNode && isEdgeActive(e) ? "var(--primary)" : "var(--border)"}
                      strokeWidth={hoveredGraphNode && isEdgeActive(e) ? "1.8" : "1"}
                      opacity={isEdgeActive(e) ? 0.85 : 0.14}
                      style={{ transition: "opacity 160ms ease, stroke-width 160ms ease" }}
                    >
                      <title>{e.weight} étudiants en commun</title>
                    </line>
                  ))}
                  {ajacEdges.map((e, i) => (
                    <line
                      key={`a-${i}`}
                      x1={pos[e.source].x} y1={pos[e.source].y} x2={pos[e.target].x} y2={pos[e.target].y}
                      stroke="var(--error)"
                      strokeWidth={hoveredGraphNode && isEdgeActive(e) ? "3.6" : "2.6"}
                      opacity={isEdgeActive(e) ? 0.95 : 0.18}
                      style={{ transition: "opacity 160ms ease, stroke-width 160ms ease" }}
                    >
                      <title>Conflit AJAC : {e.weight} étudiant(s) commun(s)</title>
                    </line>
                  ))}
                  {subset.map((n) => {
                    const isFocused = hoveredGraphNode === n.id || (activeNeighbors?.has(n.id) ?? true);
                    return (
                      <g
                        key={n.id}
                        style={{ cursor: "pointer", transition: "opacity 160ms ease" }}
                        opacity={isFocused ? 1 : 0.25}
                        onMouseEnter={() => setHoveredGraphNode(n.id)}
                        onMouseLeave={() => setHoveredGraphNode(null)}
                      >
                        <circle
                          cx={pos[n.id].x}
                          cy={pos[n.id].y}
                          r={hoveredGraphNode === n.id ? 12 : 9}
                          fill="url(#nodeGrad)"
                          stroke="#fff"
                          strokeWidth="1.5"
                          style={{ transition: "r 140ms ease" }}
                        >
                          <title>{`${n.label} (${n.j}) — ${n.count} inscrits`}</title>
                        </circle>
                        <text x={pos[n.id].x} y={pos[n.id].y - 13} textAnchor="middle" fontSize="9.5" fontWeight={hoveredGraphNode === n.id ? "700" : "500"} fill="var(--ink)">
                          {`${n.label.slice(0, 14)} (${n.j})`}
                        </text>
                      </g>
                    );
                  })}
                </>
              );
            })()}
          </svg>
        </div>
      )}

      {subTab === "seating" && activeSol && (
        <div className="card">
          <div style={{ display: "flex", justifyContent: "space-between", alignItems: "center", marginBottom: 12 }}>
            <h3>Répartition nominative en salle (dérivée de seating)</h3>
            <select value={selectedEvent || events[0]?.event || ""} onChange={(e) => setSelectedEvent(e.target.value)}>
              {events.map((ev) => <option key={ev.event} value={ev.event}>{ev.event} — {exMap[ev.exam]?.name}</option>)}
            </select>
          </div>
          <table>
            <thead><tr><th>Événement</th><th>Salle</th><th>Place</th><th>Étudiant</th></tr></thead>
            <tbody>
              {seating
                .filter((s) => s.event === (selectedEvent || events[0]?.event))
                .map((s, i) => (
                  <tr key={i}>
                    <td className="mono">{s.event}</td>
                    <td className="mono" style={{ fontWeight: 700 }}>{s.i}</td>
                    <td className="mono">#{s.seat}</td>
                    <td className="mono">{s.student}</td>
                  </tr>
                ))}
            </tbody>
          </table>
        </div>
      )}

      {subTab === "invig" && activeSol && (
        <div className="card" style={{ maxHeight: 560, overflow: "auto" }}>
          <h3 style={{ marginBottom: 10 }}>Planning des surveillances</h3>
          <table>
            <thead><tr><th>Date</th><th>Horaire</th><th>Salle</th><th>Épreuve</th><th>Surveillants</th></tr></thead>
            <tbody>
              {events.flatMap((ev) =>
                (ev.rooms || []).map((rm: any, idx: number) => (
                  <tr key={`${ev.event}-${rm.i}-${idx}`}>
                    <td className="mono">{ev.period.date}</td>
                    <td className="mono">{ev.period.start}–{ev.period.end}</td>
                    <td className="mono" style={{ fontWeight: 700 }}>{rm.i} ({rm.count} ét.)</td>
                    <td>{exMap[ev.exam]?.name || ev.event}</td>
                    <td>{(rm.invigilators || []).map((tid: string) => teachMap[tid] || tid).join(", ")}</td>
                  </tr>
                ))
              )}
            </tbody>
          </table>
        </div>
      )}
    </div>
  );
};
