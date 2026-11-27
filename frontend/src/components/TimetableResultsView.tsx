import React, { useMemo, useState } from "react";
import { Move, Lock, ArrowLeftRight, ShieldCheck, ChevronDown, ChevronUp, Clock } from "lucide-react";
import { ProjectFull } from "../types";
import { api } from "../api";

interface Props {
  project: ProjectFull;
  onRefresh: () => Promise<void>;
  onToast: (msg: string) => void;
}

const DAYS = ["MON", "TUE", "WED", "THU", "FRI", "SAT"];
const DAY_FR: Record<string, string> = { MON: "Lundi", TUE: "Mardi", WED: "Mercredi", THU: "Jeudi", FRI: "Vendredi", SAT: "Samedi" };

const PALETTE = [
  "#2F6FEB", "#0E9F8A", "#7A4DE8", "#D97706", "#DC2626",
  "#0284C7", "#059669", "#9333EA", "#B45309", "#E11D48",
  "#1D4ED8", "#0F766E",
];

function colorForSubject(code: string): string {
  let h = 0;
  for (let i = 0; i < code.length; i++) h = (h * 31 + code.charCodeAt(i)) >>> 0;
  return PALETTE[h % PALETTE.length];
}

function toMin(hhmm: string): number {
  const [h, m] = hhmm.split(":").map(Number);
  return h * 60 + m;
}

function computeDayLanes(entries: { item: any; idx: number }[]): { item: any; idx: number; lane: number; totalLanes: number }[] {
  const sorted = [...entries].sort((a, b) => toMin(a.item.t.start) - toMin(b.item.t.start));
  const laneEnds: number[] = [];
  const placed = sorted.map((e) => {
    const s0 = toMin(e.item.t.start);
    const e0 = toMin(e.item.t.end);
    let lane = laneEnds.findIndex((endMin) => endMin <= s0);
    if (lane < 0) {
      lane = laneEnds.length;
      laneEnds.push(e0);
    } else {
      laneEnds[lane] = e0;
    }
    return { ...e, lane, s0, e0 };
  });

  return placed.map((p) => {
    let maxConcurrent = 1;
    for (const o of placed) {
      if (p.s0 < o.e0 && o.s0 < p.e0) {
        maxConcurrent = Math.max(maxConcurrent, o.lane + 1, p.lane + 1);
      }
    }
    return { item: p.item, idx: p.idx, lane: p.lane, totalLanes: maxConcurrent };
  });
}

export const TimetableResultsView: React.FC<Props> = ({ project, onRefresh, onToast }) => {
  const sc = project.scenarios[0];
  const ttSolutions = (sc?.solutions || []).filter((s) => s.problem === "timetable");
  const [selectedSolId, setSelectedSolId] = useState<string>(ttSolutions[0]?.id || "");
  const activeSol = ttSolutions.find((s) => s.id === selectedSolId) || ttSolutions[0];
  const officialSol = ttSolutions.find((s) => s.origin === "imported");

  const [viewMode, setViewMode] = useState<"class" | "teacher" | "room" | "master">("class");
  const [filterVal, setFilterVal] = useState<string>(project.data.classes?.[0]?.j || "");
  const [filterSection, setFilterSection] = useState<string>("");
  const [filterTp, setFilterTp] = useState<string>("");
  const [slotFilter, setSlotFilter] = useState<string>("all");
  const [dayFilter, setDayFilter] = useState<string>("all");
  const [movingIdx, setMovingIdx] = useState<number | null>(null);
  const [moveOpts, setMoveOpts] = useState<any[]>([]);
  const [pickedSlotOpts, setPickedSlotOpts] = useState<{ day: string; start: string; opts: any[] } | null>(null);
  const [compareOpen, setCompareOpen] = useState(false);
  const [showQualityDetail, setShowQualityDetail] = useState(false);

  const d = project.data;
  const subjNames = useMemo(() => Object.fromEntries((d.subjects || []).map((s: any) => [s.m, s.name])), [d.subjects]);
  const teachNames = useMemo(() => Object.fromEntries((d.teachers || []).map((t: any) => [t.id, t.name])), [d.teachers]);
  const uniqueSlots = useMemo(() => {
    const s = new Set<string>();
    (activeSol?.solution?.x || []).forEach((item: any) => {
      if (item.t?.start && item.t?.end) s.add(`${item.t.start}-${item.t.end}`);
    });
    return Array.from(s).sort();
  }, [activeSol]);

  if (!activeSol) {
    return (
      <div className="card">
        <h3>Aucun emploi du temps généré</h3>
        <p style={{ color: "var(--ink-muted)" }}>Rendez-vous dans l'onglet <strong>Génération C11</strong> ou évaluez l'EDT officiel depuis le tableau de bord.</p>
      </div>
    );
  }

  const allX: any[] = activeSol.solution?.x || [];
  const selectedClassObj = (d.classes || []).find((c: any) => c.j === filterVal);
  const classSections: any[] = selectedClassObj?.sections || [];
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
  const showSubGroupFilters = viewMode === "class" && (hasMultipleSections || tpOptions.length > 0);

  const matchesTimeFilter = (t: any) => {
    if (!t) return false;
    if (dayFilter !== "all" && t.day !== dayFilter) return false;
    if (slotFilter === "all") return true;
    const sMin = toMin(t.start || "00:00");
    if (slotFilter === "MORNING") return sMin < 13 * 60;
    if (slotFilter === "AFTERNOON") return sMin >= 13 * 60;
    return `${t.start}-${t.end}` === slotFilter;
  };

  const matchesSectionTp = (item: any) => {
    const secOk = !filterSection || !item.k || item.k === "*" || item.k === filterSection;
    const tpOk = !filterTp || !item.l || item.l === "*" || item.l === filterTp;
    return secOk && tpOk;
  };

  const filteredX = allX
    .map((item, idx) => ({ item, idx }))
    .filter(({ item }) => {
      if (!matchesTimeFilter(item.t)) return false;
      if (viewMode === "class") return item.j === filterVal && matchesSectionTp(item);
      if (viewMode === "teacher") return (item.n || []).includes(filterVal);
      if (viewMode === "room") return item.i === filterVal;
      return true;
    });

  const startMove = async (idx: number) => {
    setMovingIdx(idx);
    setPickedSlotOpts(null);
    try {
      const res = await api.post(`/api/solutions/${activeSol.id}/move-options`, { item_index: idx });
      setMoveOpts(res.options || []);
      onToast("Cliquez sur un créneau vert ou orange pour choisir la salle et déplacer.");
    } catch (e: any) {
      onToast(e.message);
      setMovingIdx(null);
    }
  };

  const applyMove = async (day: string, start: string, room: string) => {
    if (movingIdx === null) return;
    try {
      await api.post(`/api/solutions/${activeSol.id}/apply-move`, { item_index: movingIdx, day, start, room });
      setMovingIdx(null);
      setMoveOpts([]);
      setPickedSlotOpts(null);
      await onRefresh();
      onToast(`Séance déplacée vers ${DAY_FR[day] || day} ${start} (${room}) et revérifiée !`);
    } catch (e: any) {
      onToast(e.message);
    }
  };

  const lockSession = async (item: any) => {
    const next = structuredClone(d);
    next.locks = next.locks || [];
    next.locks.push({ service: item.service, occurrence: item.q || 1, day: item.t.day, start: item.t.start, room: item.i });
    await api.put(`/api/projects/${project.id}/data`, { data: next });
    await onRefresh();
    onToast(`Séance ${item.service} verrouillée sur ${item.t.day} ${item.t.start} (${item.i}).`);
  };

  const START_MIN = 8 * 60 + 30;
  const END_MIN = 18 * 60;

  return (
    <div style={{ display: "flex", flexDirection: "column", gap: 14 }}>
      {/* Toolbar */}
      <div className="card" style={{ padding: "12px 16px", display: "flex", justifyContent: "space-between", alignItems: "center", flexWrap: "wrap", gap: 10 }}>
        <div style={{ display: "flex", gap: 8, alignItems: "center", flexWrap: "wrap" }}>
          <select value={activeSol.id} onChange={(e) => setSelectedSolId(e.target.value)}>
            {ttSolutions.map((s) => (
              <option key={s.id} value={s.id}>
                {s.origin === "imported" ? "EDT Officiel" : `Généré (graine ${s.seed})`} — Dures:{s.hard_violations} · Souple:{s.soft_cost.toFixed(0)}
              </option>
            ))}
          </select>

          <div className="mode-switch">
            {(["class", "teacher", "room", "master"] as const).map((vm) => (
              <button
                key={vm}
                className={viewMode === vm ? "active-tt" : ""}
                onClick={() => {
                  setViewMode(vm);
                  setFilterSection("");
                  setFilterTp("");
                  if (vm === "class") setFilterVal(d.classes?.[0]?.j || "");
                  else if (vm === "teacher") setFilterVal(d.teachers?.[0]?.id || "");
                  else if (vm === "room") setFilterVal(d.rooms?.[0]?.id || "");
                }}
              >
                {vm === "class" ? "Par Promotion" : vm === "teacher" ? "Par Enseignant" : vm === "room" ? "Par Salle" : "Vue Maître"}
              </button>
            ))}
          </div>

          {viewMode === "class" && (
            <>
              <select
                value={filterVal}
                onChange={(e) => {
                  setFilterVal(e.target.value);
                  setFilterSection("");
                  setFilterTp("");
                }}
              >
                {(d.classes || []).map((c: any) => <option key={c.j} value={c.j}>{c.j} ({c.size} étud.){c.in_internship ? " [PFE]" : ""}</option>)}
              </select>
              {showSubGroupFilters && (
                <>
                  {hasMultipleSections && (
                    <select
                      value={filterSection}
                      onChange={(e) => {
                        setFilterSection(e.target.value);
                        setFilterTp("");
                      }}
                      aria-label="Filtrer par section"
                      title="Visualiser l'EDT d'une section précise (ou toute la promotion)"
                    >
                      <option value="">Toutes sections</option>
                      {classSections.map((sec: any) => (
                        <option key={sec.k} value={String(sec.k)}>Section {sec.k} ({sec.size})</option>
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
                      aria-label="Filtrer par groupe TP"
                      title="Visualiser l'EDT complet pour un groupe de TP"
                    >
                      <option value="">Tous groupes TP</option>
                      {tpOptions.map((opt) => (
                        <option key={`${opt.sec}::${opt.l}`} value={`${opt.sec}::${opt.l}`}>
                          TP {opt.label}
                        </option>
                      ))}
                    </select>
                  )}
                </>
              )}
            </>
          )}
          {viewMode === "teacher" && (
            <select value={filterVal} onChange={(e) => setFilterVal(e.target.value)}>
              {(d.teachers || []).map((t: any) => <option key={t.id} value={t.id}>{t.name}</option>)}
            </select>
          )}
          {viewMode === "room" && (
            <select value={filterVal} onChange={(e) => setFilterVal(e.target.value)}>
              {(d.rooms || []).filter((r: any) => r.active !== false).map((r: any) => <option key={r.id} value={r.id}>{r.id} ({r.capacity} pl.)</option>)}
            </select>
          )}

          {/* Créneau & Jour filters */}
          <div style={{ display: "flex", alignItems: "center", gap: 6, paddingLeft: 4 }}>
            <Clock size={14} color="var(--ink-muted)" />
            <select value={slotFilter} onChange={(e) => setSlotFilter(e.target.value)} aria-label="Filtrer par créneau horaire" title="Filtrer les séances par créneau horaire">
              <option value="all">Tous créneaux</option>
              <option value="MORNING">Matin (&lt; 13h)</option>
              <option value="AFTERNOON">Après-midi (≥ 13h)</option>
              {uniqueSlots.map((sl) => (
                <option key={sl} value={sl}>{sl}</option>
              ))}
            </select>
            <select value={dayFilter} onChange={(e) => setDayFilter(e.target.value)} aria-label="Filtrer par jour" title="Filtrer par jour">
              <option value="all">Tous jours</option>
              {DAYS.map((dy) => <option key={dy} value={dy}>{DAY_FR[dy]}</option>)}
            </select>
            {(slotFilter !== "all" || dayFilter !== "all") && (
              <button className="btn" style={{ padding: "4px 9px", fontSize: 11 }} onClick={() => { setSlotFilter("all"); setDayFilter("all"); }}>
                Réinit.
              </button>
            )}
          </div>
        </div>

        <div style={{ display: "flex", gap: 8, alignItems: "center" }}>
          {officialSol && activeSol.id !== officialSol.id && (
            <button className="btn" onClick={() => setCompareOpen(true)}>
              <ArrowLeftRight size={14} /> Comparer à l'EDT officiel
            </button>
          )}
          {movingIdx !== null && (
            <button className="btn btn-danger" onClick={() => { setMovingIdx(null); setMoveOpts([]); setPickedSlotOpts(null); }}>
              Annuler déplacement
            </button>
          )}
        </div>
      </div>

      {/* Compact Quality Summary Bar above the grid (avoids clipping Thu-Sat on 1280px) */}
      <div className="card" style={{ padding: "10px 16px" }}>
        <div style={{ display: "flex", justifyContent: "space-between", alignItems: "center", flexWrap: "wrap", gap: 10 }}>
          <div style={{ display: "flex", gap: 10, alignItems: "center", flexWrap: "wrap" }}>
            <span className={`pill ${activeSol.hard_violations === 0 ? "pill-ok" : "pill-err"}`}>
              Violations dures : {activeSol.hard_violations}
            </span>
            <span className="pill pill-warn">Score souple : {activeSol.soft_cost.toFixed(1)}</span>
            {activeSol.verified_ok && (
              <span className="pill pill-ok"><ShieldCheck size={13} /> Vérifié par planc verify</span>
            )}
          </div>
          <button className="btn" onClick={() => setShowQualityDetail((v) => !v)} style={{ padding: "4px 10px", fontSize: 12 }}>
            Détail par contrainte {showQualityDetail ? <ChevronUp size={14} /> : <ChevronDown size={14} />}
          </button>
        </div>
        {showQualityDetail && (
          <div style={{ display: "flex", flexWrap: "wrap", gap: 8, marginTop: 10, paddingTop: 10, borderTop: "1px solid var(--border)" }}>
            {Object.entries(activeSol.solution?.score?.by_constraint || {}).map(([cid, val]: [string, any]) => (
              <span key={cid} className="pill pill-info mono">
                {cid} : {Number(val).toFixed(1)}
              </span>
            ))}
          </div>
        )}
      </div>

      {/* Timetable Grid */}
      {viewMode !== "master" ? (
        <div className="card" style={{ padding: 14, overflowX: "auto" }}>
          <div style={{ display: "grid", gridTemplateColumns: "52px repeat(6, minmax(145px, 1fr))", gap: 6, minWidth: 940 }}>
            <div />
            {DAYS.map((day) => (
              <div key={day} style={{ textAlign: "center", fontWeight: 700, padding: "6px 0", borderBottom: "1px solid var(--border)" }}>
                {DAY_FR[day]}
              </div>
            ))}

            <div style={{ position: "relative", height: END_MIN - START_MIN }}>
              {["08:30", "10:15", "12:15", "14:00", "15:45", "17:45"].map((hm) => (
                <div key={hm} className="mono" style={{ position: "absolute", top: toMin(hm) - START_MIN, fontSize: 11, color: "var(--ink-muted)" }}>
                  {hm}
                </div>
              ))}
            </div>

            {DAYS.map((day) => {
              const dayItems = computeDayLanes(filteredX.filter(({ item }) => item.t.day === day));
              const dayOpts = movingIdx !== null ? moveOpts.filter((o) => o.day === day) : [];
              return (
                <div
                  key={day}
                  style={{
                    position: "relative",
                    height: END_MIN - START_MIN,
                    background: "var(--surface)",
                    borderRadius: 10,
                    border: "1px solid var(--border)",
                  }}
                >
                  <div style={{ position: "absolute", top: toMin("12:15") - START_MIN, height: 105, left: 0, right: 0, background: "rgba(0,0,0,0.03)", borderTop: "1px dashed var(--border)", borderBottom: "1px dashed var(--border)" }} />

                  {movingIdx !== null &&
                    Array.from(new Set(dayOpts.map((o) => o.start))).map((st) => {
                      const optsAt = dayOpts.filter((o) => o.start === st);
                      const validOpts = optsAt.filter((o) => o.status !== "red");
                      const bestGreen = optsAt.find((o) => o.status === "green");
                      const bestOrange = optsAt.find((o) => o.status === "orange");
                      const picked = bestGreen || bestOrange || optsAt[0];
                      if (!picked) return null;
                      const bg = picked.status === "green" ? "var(--success-bg)" : picked.status === "orange" ? "var(--warning-bg)" : "var(--error-bg)";
                      const bd = picked.status === "green" ? "var(--success)" : picked.status === "orange" ? "var(--warning)" : "var(--error)";
                      return (
                        <button
                          key={st}
                          disabled={picked.status === "red"}
                          onClick={() => {
                            if (validOpts.length === 1) applyMove(day, st, validOpts[0].room);
                            else setPickedSlotOpts({ day, start: st, opts: validOpts });
                          }}
                          title={picked.reason}
                          style={{
                            position: "absolute",
                            top: toMin(st) - START_MIN,
                            height: 85,
                            left: 4,
                            right: 4,
                            zIndex: 25,
                            borderRadius: 8,
                            border: `2px dashed ${bd}`,
                            background: bg,
                            color: bd,
                            fontWeight: 700,
                            cursor: picked.status === "red" ? "not-allowed" : "pointer",
                            fontSize: 11,
                          }}
                        >
                          {st} · {validOpts.length > 1 ? `${validOpts.length} salles libres` : picked.room}
                          <br />
                          {picked.status === "green" ? "Valide" : picked.status === "orange" ? `Δ +${picked.delta.toFixed(0)}` : "Conflit"}
                        </button>
                      );
                    })}

                  {dayItems.map(({ item, idx, lane, totalLanes }) => {
                    const top = toMin(item.t.start) - START_MIN;
                    const height = Math.max(46, toMin(item.t.end) - toMin(item.t.start) - 2);
                    const col = colorForSubject(item.m);
                    const widthPct = 100 / totalLanes;
                    const leftPct = lane * widthPct;
                    return (
                      <div
                        key={`${item.service}-${item.q}-${idx}`}
                        className={`pat-${item.kind || "CM"}`}
                        style={{
                          position: "absolute",
                          top,
                          height,
                          left: `calc(${leftPct}% + 2px)`,
                          width: `calc(${widthPct}% - 4px)`,
                          background: col,
                          color: "#fff",
                          borderRadius: 9,
                          padding: "5px 6px",
                          fontSize: 11,
                          overflow: "hidden",
                          boxShadow: "0 3px 8px rgba(0,0,0,0.12)",
                          display: "flex",
                          flexDirection: "column",
                          justifyContent: "space-between",
                          opacity: movingIdx !== null && movingIdx !== idx ? 0.3 : 1,
                          outline: movingIdx === idx ? "3px solid var(--highlight)" : undefined,
                        }}
                      >
                        <div style={{ minWidth: 0 }}>
                          <div style={{ fontWeight: 700, lineHeight: 1.15, whiteSpace: "nowrap", overflow: "hidden", textOverflow: "ellipsis" }}>
                            {subjNames[item.m] || item.m}
                          </div>
                          <div className="mono" style={{ fontSize: 10, opacity: 0.92, whiteSpace: "nowrap", overflow: "hidden", textOverflow: "ellipsis" }}>
                            {item.t.start}–{item.t.end} · {item.i}
                          </div>
                          <div style={{ fontSize: 10, opacity: 0.9, whiteSpace: "nowrap", overflow: "hidden", textOverflow: "ellipsis" }}>
                            {item.k !== "*" ? `S${item.k}` : ""}{item.l !== "*" ? ` ${item.l}` : ""} {(item.n || []).map((tid: string) => teachNames[tid] || tid).join(", ")}
                          </div>
                        </div>
                        {activeSol.origin !== "imported" && (
                          <div style={{ display: "flex", gap: 4 }}>
                            <button
                              onClick={() => startMove(idx)}
                              style={{ border: 0, background: "rgba(255,255,255,0.22)", color: "#fff", borderRadius: 5, padding: "2px 5px", fontSize: 10, cursor: "pointer" }}
                            >
                              <Move size={10} /> Déplacer
                            </button>
                            <button
                              onClick={() => lockSession(item)}
                              style={{ border: 0, background: "rgba(255,255,255,0.22)", color: "#fff", borderRadius: 5, padding: "2px 5px", fontSize: 10, cursor: "pointer" }}
                            >
                              <Lock size={10} />
                            </button>
                          </div>
                        )}
                      </div>
                    );
                  })}
                </div>
              );
            })}
          </div>
        </div>
      ) : (
        <div className="card" style={{ overflowX: "auto" }}>
          <table>
            <thead>
              <tr>
                <th>Classe</th>
                {DAYS.filter((dy) => dayFilter === "all" || dy === dayFilter).map((dy) => <th key={dy}>{DAY_FR[dy]}</th>)}
              </tr>
            </thead>
            <tbody>
              {(d.classes || []).map((c: any) => (
                <tr key={c.j}>
                  <td style={{ fontWeight: 700 }}>
                    {c.j}
                    {c.in_internship && <div className="pill pill-ok" style={{ marginTop: 4 }}>Stage PFE</div>}
                  </td>
                  {DAYS.filter((dy) => dayFilter === "all" || dy === dayFilter).map((dy) => {
                    const items = allX
                      .filter((x) => x.j === c.j && x.t.day === dy && matchesTimeFilter(x.t))
                      .sort((a, b) => a.t.start.localeCompare(b.t.start));
                    return (
                      <td key={dy} style={{ verticalAlign: "top", minWidth: 140 }}>
                        {items.map((x, k) => (
                          <div key={k} style={{ fontSize: 11, padding: "3px 6px", marginBottom: 3, borderRadius: 6, background: "var(--surface)", borderLeft: `3px solid ${colorForSubject(x.m)}` }}>
                            <span className="mono">{x.t.start}–{x.t.end}</span> · {(subjNames[x.m] || x.m).slice(0, 20)} ({x.i})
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

      {/* Room Picker Modal when multiple valid rooms exist at the chosen slot */}
      {pickedSlotOpts && (
        <div className="modal-backdrop" onClick={() => setPickedSlotOpts(null)}>
          <div className="modal" onClick={(e) => e.stopPropagation()}>
            <h3>Choisir la salle — {DAY_FR[pickedSlotOpts.day]} à {pickedSlotOpts.start}</h3>
            <div style={{ display: "flex", flexWrap: "wrap", gap: 8, marginTop: 14 }}>
              {pickedSlotOpts.opts.map((o) => (
                <button
                  key={o.room}
                  className="btn"
                  style={{
                    borderColor: o.status === "green" ? "var(--success)" : "var(--warning)",
                    background: o.status === "green" ? "var(--success-bg)" : "var(--warning-bg)",
                  }}
                  onClick={() => applyMove(pickedSlotOpts.day, pickedSlotOpts.start, o.room)}
                >
                  <strong>{o.room}</strong>
                  <span style={{ fontSize: 11 }}>
                    {o.status === "green" ? "Valide" : `Δ +${o.delta.toFixed(0)}`}
                  </span>
                </button>
              ))}
            </div>
            <div style={{ display: "flex", justifyContent: "flex-end", marginTop: 14 }}>
              <button className="btn" onClick={() => setPickedSlotOpts(null)}>Annuler</button>
            </div>
          </div>
        </div>
      )}

      {compareOpen && officialSol && (
        <div className="modal-backdrop" onClick={() => setCompareOpen(false)}>
          <div className="modal" onClick={(e) => e.stopPropagation()}>
            <h2>Comparaison : Solution générée vs EDT de référence</h2>
            <table style={{ marginTop: 12 }}>
              <thead><tr><th>Critère</th><th>EDT Officiel</th><th>Solution générée</th><th>Gain</th></tr></thead>
              <tbody>
                <tr>
                  <td>Violations dures</td>
                  <td className="mono" style={{ color: "var(--error)" }}>{officialSol.hard_violations}</td>
                  <td className="mono" style={{ color: "var(--success)" }}>{activeSol.hard_violations}</td>
                  <td className="mono" style={{ fontWeight: 700 }}>-{officialSol.hard_violations - activeSol.hard_violations}</td>
                </tr>
                <tr>
                  <td>Score souple</td>
                  <td className="mono">{officialSol.soft_cost.toFixed(1)}</td>
                  <td className="mono">{activeSol.soft_cost.toFixed(1)}</td>
                  <td className="mono" style={{ fontWeight: 700, color: "var(--success)" }}>
                    -{(officialSol.soft_cost - activeSol.soft_cost).toFixed(1)}
                  </td>
                </tr>
              </tbody>
            </table>
            <div style={{ display: "flex", justifyContent: "flex-end", marginTop: 16 }}>
              <button className="btn btn-primary" onClick={() => setCompareOpen(false)}>Fermer</button>
            </div>
          </div>
        </div>
      )}
    </div>
  );
};
