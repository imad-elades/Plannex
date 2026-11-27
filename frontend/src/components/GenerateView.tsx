import React, { useEffect, useState } from "react";
import { Play, CheckCircle2, AlertTriangle, ShieldCheck } from "lucide-react";
import { ProblemMode, ProjectFull } from "../types";
import { api, apiUrl } from "../api";

interface Props {
  project: ProjectFull;
  mode: ProblemMode;
  onRefresh: () => Promise<void>;
  onNavigate: (tab: string) => void;
  onToast: (msg: string) => void;
}

interface ProgPoint {
  phase: string;
  elapsed: number;
  hard: number;
  soft: number;
  best: number;
  iter: number;
}

export const GenerateView: React.FC<Props> = ({ project, mode, onRefresh, onNavigate, onToast }) => {
  const [timeLimit, setTimeLimit] = useState(5);
  const [maxIterations, setMaxIterations] = useState(0);
  const [seed, setSeed] = useState(42);
  const [meta, setMeta] = useState<"sa" | "lahc">("sa");
  const [relaxed, setRelaxed] = useState(false);
  const [partialFiliere, setPartialFiliere] = useState("");
  const [warmSolId, setWarmSolId] = useState("");

  const [running, setRunning] = useState(false);
  const [points, setPoints] = useState<ProgPoint[]>([]);
  const [result, setResult] = useState<any>(null);
  const [health, setHealth] = useState<{ serverless?: boolean; engine_available?: boolean; db_mode?: string } | null>(null);

  useEffect(() => {
    api.get("/api/health").then((h) => {
      setHealth(h);
      if (h?.serverless && timeLimit > 5) setTimeLimit(3);
    }).catch(() => {});
  }, []);

  useEffect(() => {
    if (!running) {
      setPoints([]);
      setResult(null);
    }
  }, [mode]);

  const sc = project.scenarios[0];
  const filieres = Array.from(new Set((project.data.classes || []).map((c: any) => c.filiere))).filter(Boolean) as string[];
  const prevSolutions = (sc?.solutions || []).filter((s) => s.problem === mode);

  const startSolve = async () => {
    setRunning(true);
    setPoints([]);
    setResult(null);
    const body = {
      scenario_id: sc.id,
      problem: mode,
      time_limit_s: timeLimit,
      max_iterations: maxIterations > 0 ? maxIterations : null,
      seed,
      metaheuristic: meta,
      relaxed,
      partial_filiere: partialFiliere || null,
      warm_solution_id: warmSolId || null,
    };

    try {
      // Serverless deployments (Vercel) execute a single synchronous solve request instead of cross-instance SSE
      if (health?.serverless) {
        const d = await api.post(`/api/projects/${project.id}/solve-sync`, body);
        if (Array.isArray(d.progress)) setPoints(d.progress);
        setRunning(false);
        setResult(d);
        await onRefresh();
        if (d.solution?.status?.valid) {
          onToast("Solution valide générée et vérifiée par planc verify !");
        } else {
          onToast("Calcul terminé (voir statut détaillé).");
        }
        return;
      }

      const { job_id } = await api.post(`/api/projects/${project.id}/solve`, body);

      const es = new EventSource(apiUrl(`/api/solve/stream/${job_id}`));
      es.addEventListener("progress", (ev: any) => {
        const d = JSON.parse(ev.data);
        setPoints((prev) => [...prev, d]);
      });
      es.addEventListener("done", async (ev: any) => {
        const d = JSON.parse(ev.data);
        es.close();
        setRunning(false);
        setResult(d);
        await onRefresh();
        if (d.solution?.status?.valid) {
          onToast("Solution valide générée et vérifiée par planc verify !");
        } else {
          onToast("Calcul terminé (voir statut détaillé).");
        }
      });
      es.addEventListener("error", (ev: any) => {
        es.close();
        setRunning(false);
        try {
          const d = JSON.parse(ev.data);
          onToast(d.message || "Erreur pendant la résolution");
        } catch {
          onToast("Flux interrompu.");
        }
      });
    } catch (e: any) {
      setRunning(false);
      onToast(e.message);
    }
  };

  // Build SVG convergence polyline
  const last = points[points.length - 1];
  const maxBest = Math.max(1, ...points.map((p) => p.best || p.soft || 1));
  const minBest = Math.min(...points.map((p) => p.best || p.soft || 0), maxBest);
  const poly = points
    .map((p, idx) => {
      const x = points.length <= 1 ? 20 : 20 + (idx / (points.length - 1)) * 540;
      const y = 160 - (((p.best || p.soft) - minBest) / Math.max(1e-6, maxBest - minBest)) * 130;
      return `${x.toFixed(1)},${y.toFixed(1)}`;
    })
    .join(" ");

  return (
    <div className="grid-2" style={{ alignItems: "start" }}>
      <div className="card" style={{ display: "flex", flexDirection: "column", gap: 14 }}>
        <h2>Paramètres du moteur C11 (<span className="mono">planc</span>)</h2>

        <label>
          <div style={{ fontWeight: 600, marginBottom: 4 }}>Durée maximale (secondes, 0.1–600)</div>
          <input type="number" min={0.5} max={600} step={0.5} value={timeLimit} onChange={(e) => setTimeLimit(Number(e.target.value))} style={{ width: "100%" }} />
        </label>

        <label>
          <div style={{ fontWeight: 600, marginBottom: 4 }}>Itérations max déterministes (optionnel, 0 = budget temps)</div>
          <input type="number" min={0} max={10000000} value={maxIterations} onChange={(e) => setMaxIterations(Number(e.target.value))} style={{ width: "100%" }} />
        </label>

        <label>
          <div style={{ fontWeight: 600, marginBottom: 4 }}>Graine déterministe (<span className="mono">seed</span> &ge; 0)</div>
          <input type="number" min={0} value={seed} onChange={(e) => setSeed(Number(e.target.value))} style={{ width: "100%" }} />
        </label>

        <label>
          <div style={{ fontWeight: 600, marginBottom: 4 }}>Métaheuristique (§10.6)</div>
          <select value={meta} onChange={(e) => setMeta(e.target.value as any)} style={{ width: "100%" }}>
            <option value="sa">Recuit simulé (Simulated Annealing)</option>
            <option value="lahc">LAHC (Late Acceptance Hill Climbing)</option>
          </select>
        </label>

        {mode === "timetable" && (
          <>
            <label>
              <div style={{ fontWeight: 600, marginBottom: 4 }}>Génération partielle (FR-044, optionnel)</div>
              <select value={partialFiliere} onChange={(e) => setPartialFiliere(e.target.value)} style={{ width: "100%" }}>
                <option value="">Tout l'établissement</option>
                {filieres.map((f) => <option key={f} value={f}>Filière {f} uniquement</option>)}
              </select>
            </label>

            <label>
              <div style={{ fontWeight: 600, marginBottom: 4 }}>Démarrage à chaud / Réoptimisation (FR-045)</div>
              <select value={warmSolId} onChange={(e) => setWarmSolId(e.target.value)} style={{ width: "100%" }}>
                <option value="">À partir de zéro (construction gloutonne)</option>
                {prevSolutions.map((s) => (
                  <option key={s.id} value={s.id}>
                    {s.origin === "imported" ? "EDT Officiel" : `Solution ${s.id}`} (souple {s.soft_cost.toFixed(0)})
                  </option>
                ))}
              </select>
            </label>
          </>
        )}

        <label style={{ display: "flex", alignItems: "center", gap: 8, padding: 10, borderRadius: 10, background: "var(--surface)" }}>
          <input type="checkbox" checked={relaxed} onChange={(e) => setRelaxed(e.target.checked)} />
          <span>
            {mode === "exams"
              ? "Mode relâché diagnostique (EH-02 reste verrouillée et jamais violée)"
              : "Mode relâché diagnostique (autorise séances non placées pour diagnostic)"}
          </span>
        </label>

        {health?.serverless && (
          <div style={{ fontSize: 12, padding: "8px 10px", borderRadius: 10, background: "rgba(59, 91, 219, 0.08)", border: "1px solid rgba(59, 91, 219, 0.22)", color: "var(--ink)" }}>
            Mode <strong>Vercel Serverless</strong> détecté : résolution synchrone en une requête (<code>/solve-sync</code>).
            {health.db_mode === "sqlite-ephemeral" && " Base SQLite temporaire (/tmp) : configurez DATABASE_URL (PostgreSQL) sur Vercel pour la persistance durable."}
          </div>
        )}
        {health && health.engine_available === false && (
          <div style={{ fontSize: 12, padding: "8px 10px", borderRadius: 10, background: "rgba(224, 49, 90, 0.1)", border: "1px solid rgba(224, 49, 90, 0.3)", color: "var(--danger)" }}>
            Moteur C11 <code>planc</code> non compilé dans ce runtime serverless. Déployez le <code>Dockerfile</code> et définissez <code>VITE_API_BASE_URL</code> sur Vercel.
          </div>
        )}

        <button className={mode === "exams" ? "btn btn-exam" : "btn btn-primary"} onClick={startSolve} disabled={running || health?.engine_available === false} style={{ justifyContent: "center", padding: "11px 16px" }}>
          <Play size={16} /> {running ? "Optimisation en cours..." : `Lancer la génération (${mode === "exams" ? "Examens" : "EDT"})`}
        </button>
      </div>

      <div className="card" style={{ display: "flex", flexDirection: "column", gap: 14 }}>
        <div style={{ display: "flex", justifyContent: "space-between", alignItems: "center" }}>
          <h3>{health?.serverless ? "Courbe de convergence (planc)" : "Progression en direct (SSE)"}</h3>
          {last && <span className="pill pill-info mono">{last.phase} · {last.elapsed.toFixed(1)}s · {last.iter} itér.</span>}
        </div>

        <div style={{ background: "var(--surface)", borderRadius: 12, padding: 10, border: "1px solid var(--border)" }}>
          <svg viewBox="0 0 580 180" style={{ width: "100%", height: 180 }}>
            <defs>
              <linearGradient id="convGrad" x1="0" y1="0" x2="0" y2="1">
                <stop offset="0%" stopColor={mode === "exams" ? "var(--exam)" : "var(--primary)"} stopOpacity="0.28" />
                <stop offset="100%" stopColor={mode === "exams" ? "var(--exam)" : "var(--primary)"} stopOpacity="0.01" />
              </linearGradient>
            </defs>
            {[40, 80, 120].map((gy) => (
              <line key={gy} x1="20" y1={gy} x2="560" y2={gy} stroke="var(--border)" strokeDasharray="3 4" />
            ))}
            <line x1="20" y1="160" x2="560" y2="160" stroke="var(--border)" />
            <line x1="20" y1="20" x2="20" y2="160" stroke="var(--border)" />
            {points.length > 1 && (() => {
              const areaPts = `20,160 ${poly} 560,160`;
              const lastCoord = poly.split(" ").pop()?.split(",") || ["560", "160"];
              return (
                <>
                  <polygon fill="url(#convGrad)" points={areaPts} />
                  <polyline
                    fill="none"
                    stroke={mode === "exams" ? "var(--exam)" : "var(--primary)"}
                    strokeWidth="3"
                    strokeLinecap="round"
                    strokeLinejoin="round"
                    points={poly}
                  />
                  {running && (
                    <circle
                      className="pulse-beacon"
                      cx={lastCoord[0]}
                      cy={lastCoord[1]}
                      r="7"
                      fill={mode === "exams" ? "var(--exam)" : "var(--primary)"}
                    />
                  )}
                  <circle
                    cx={lastCoord[0]}
                    cy={lastCoord[1]}
                    r="4"
                    fill="#fff"
                    stroke={mode === "exams" ? "var(--exam)" : "var(--primary)"}
                    strokeWidth="2.5"
                  />
                </>
              );
            })()}
            <text x="28" y="24" fontSize="11" fontWeight="600" fill="var(--ink-muted)">
              {points.length > 0 ? `Meilleur coût souple : ${(last?.best ?? 0).toFixed(1)} | Dures : ${last?.hard ?? 0}` : "En attente de lancement..."}
            </text>
          </svg>
        </div>

        {result && (
          <div style={{ padding: 14, borderRadius: 12, border: "1px solid var(--border)", background: result.solution?.status?.valid ? "var(--success-bg)" : "var(--error-bg)" }}>
            <div style={{ display: "flex", alignItems: "center", gap: 8, marginBottom: 6 }}>
              {result.solution?.status?.valid ? <CheckCircle2 color="var(--success)" size={18} /> : <AlertTriangle color="var(--error)" size={18} />}
              <strong>
                {result.solution?.status?.outcome === "SOLVED_OPTIMAL"
                  ? "Valide, optimalité prouvée"
                  : result.solution?.status?.outcome === "SOLVED_FEASIBLE"
                  ? "Valide (faisable, qualité optimisée)"
                  : result.verify_report?.messages?.some((m: any) => m.code === "EVENT_DOES_NOT_FIT_PERIOD")
                  ? "Durée d'épreuve incompatible après majoration +33 % (tiers-temps)"
                  : result.verify_report?.outcome === "PROVEN_INFEASIBLE"
                  ? "Infaisabilité prouvée (certificat)"
                  : result.verify_report?.outcome === "INVALID"
                  ? "Données invalides / erreur de schéma (voir détail ci-dessous)"
                  : result.solution?.status?.outcome || "Aucune solution valide trouvée (ce n'est pas une preuve)"}
              </strong>
            </div>

            {result.solution && (
              <div style={{ display: "flex", gap: 8, flexWrap: "wrap", marginTop: 8 }}>
                <span className="pill pill-info">Dures : {result.solution.score.hard}</span>
                <span className="pill pill-warn">Souple : {result.solution.score.soft.toFixed(1)}</span>
                <span
                  className="pill pill-ok"
                  title={result.verify_report?.verification_scope || "Vérification C11 indépendante"}
                >
                  <ShieldCheck size={13} /> planc verify : {result.solution.status.verified?.ok ? "VERIFIED_OK" : "ÉCHEC"}
                </span>
                <span
                  className="pill pill-ok"
                  title={result.python_verify?.scope_note || "Vérification Python"}
                >
                  Vérif. Python : {result.python_verify?.valid ? "OK" : "ÉCHEC"}
                </span>
                {(result.verify_report?.verification_scope || result.python_verify?.scope_note) && (
                  <div style={{ width: "100%", fontSize: 11, color: "var(--ink-muted)" }}>
                    Périmètre vérifié : {result.verify_report?.verification_scope || result.python_verify?.scope_note}
                  </div>
                )}
              </div>
            )}

            {result.verify_report?.messages?.length > 0 && (
              <ul style={{ margin: "8px 0 0 18px", padding: 0, fontSize: 12 }}>
                {result.verify_report.messages.slice(0, 5).map((m: any, i: number) => (
                  <li key={i}>{m.message}</li>
                ))}
              </ul>
            )}

            {result.solution && (
              <div style={{ marginTop: 12 }}>
                <button className="btn btn-primary" onClick={() => onNavigate("results")}>
                  Ouvrir les résultats & ajustement interactif →
                </button>
              </div>
            )}
          </div>
        )}
      </div>
    </div>
  );
};
