import React, { useEffect, useState } from "react";
import { CalendarClock, Cpu, ShieldCheck, GraduationCap, FileSpreadsheet, ArrowRight, Sparkles } from "lucide-react";
import { PlannexLogo } from "./PlannexLogo";

interface Props {
  apiReady: boolean;
  hasError?: boolean;
  onDone: () => void;
}

const ROLE_HIGHLIGHTS = [
  {
    icon: CalendarClock,
    tag: "Emplois du temps multi-cycles",
    detail: "Grilles 1h30 & 3h45 · Blocs CM / TD / TP sans conflits",
    color: "#3B5BDB",
    bg: "rgba(59, 91, 219, 0.11)",
  },
  {
    icon: GraduationCap,
    tag: "Sessions d'examens & AJAC",
    detail: "Invariant étudiant EH-02 garanti · Zéro chevauchement inter-niveaux",
    color: "#7048E8",
    bg: "rgba(112, 72, 232, 0.11)",
  },
  {
    icon: Cpu,
    tag: "Moteur combinatoire C11",
    detail: "Recuit simulé, LAHC & DSATUR à haute performance",
    color: "#0284C7",
    bg: "rgba(2, 132, 199, 0.11)",
  },
  {
    icon: ShieldCheck,
    tag: "Vérification formelle & PMR",
    detail: "Double contrôle indépendant · Salles accessibles & +33 % tiers-temps",
    color: "#0CA678",
    bg: "rgba(12, 166, 120, 0.11)",
  },
  {
    icon: FileSpreadsheet,
    tag: "Exports matriciels prêts",
    detail: "PDF institutionnel, Excel 12 onglets, iCalendar (.ics) & lot ZIP",
    color: "#D97706",
    bg: "rgba(217, 119, 6, 0.11)",
  },
];

const SIDEBAR_SKELETON = [
  { group: true, w: "42%" },
  { group: false, w: "72%", active: true },
  { group: true, w: "38%" },
  { group: false, w: "78%" },
  { group: false, w: "68%" },
  { group: false, w: "62%" },
  { group: false, w: "74%" },
  { group: false, w: "80%" },
  { group: false, w: "70%" },
  { group: true, w: "52%" },
  { group: false, w: "58%" },
  { group: false, w: "66%" },
  { group: false, w: "82%" },
  { group: false, w: "71%" },
];

export const LaunchScreen: React.FC<Props> = ({ apiReady, hasError = false, onDone }) => {
  const [minElapsed, setMinElapsed] = useState(false);
  const [exiting, setExiting] = useState(false);
  const [activeIdx, setActiveIdx] = useState(0);
  const [progress, setProgress] = useState(12);

  useEffect(() => {
    const timers = [
      window.setTimeout(() => { setActiveIdx(0); setProgress(22); }, 400),
      window.setTimeout(() => { setActiveIdx(1); setProgress(40); }, 1500),
      window.setTimeout(() => { setActiveIdx(2); setProgress(58); }, 2650),
      window.setTimeout(() => { setActiveIdx(3); setProgress(76); }, 3800),
      window.setTimeout(() => { setActiveIdx(4); setProgress(92); }, 4950),
      window.setTimeout(() => setMinElapsed(true), 6000),
    ];
    return () => timers.forEach((id) => window.clearTimeout(id));
  }, []);

  useEffect(() => {
    if ((minElapsed && apiReady) || hasError) {
      setProgress(100);
      const tFade = window.setTimeout(() => setExiting(true), hasError ? 200 : 480);
      const tDone = window.setTimeout(() => onDone(), hasError ? 720 : 1120);
      return () => {
        window.clearTimeout(tFade);
        window.clearTimeout(tDone);
      };
    }
  }, [minElapsed, apiReady, hasError, onDone]);

  const handleSkip = () => {
    if (exiting) return;
    setProgress(100);
    setExiting(true);
    window.setTimeout(onDone, 520);
  };

  const activeRole = ROLE_HIGHLIGHTS[activeIdx];
  const ActiveIcon = activeRole.icon;

  return (
    <div className={`sk-launch-overlay ${exiting ? "sk-launch-exit" : ""}`} role="status" aria-live="polite">
      {/* Topbar skeleton matching Plannex topbar */}
      <header className="sk-topbar">
        <div style={{ display: "flex", alignItems: "center", gap: 14 }}>
          <div className="sk-bone sk-delay-0" style={{ width: 32, height: 32, borderRadius: 9 }} />
          <div style={{ display: "flex", alignItems: "center", gap: 10 }}>
            <PlannexLogo size={32} />
            <span style={{ fontFamily: '"Barlow Condensed", sans-serif', fontSize: 20, fontWeight: 700 }}>
              Plannex
            </span>
          </div>
          <div className="sk-pill-group">
            <div className="sk-bone sk-delay-1" style={{ width: 112, height: 26, borderRadius: 999 }} />
            <div className="sk-bone sk-delay-2" style={{ width: 82, height: 26, borderRadius: 999 }} />
          </div>
          <div className="sk-pill-group">
            <div className="sk-bone sk-delay-2" style={{ width: 92, height: 26, borderRadius: 999 }} />
            <div className="sk-bone sk-delay-3" style={{ width: 92, height: 26, borderRadius: 999 }} />
          </div>
        </div>
        <div style={{ display: "flex", alignItems: "center", gap: 10 }}>
          <div className="sk-bone sk-delay-2" style={{ width: 220, height: 32, borderRadius: 10 }} />
          <div className="sk-bone sk-delay-3" style={{ width: 72, height: 32, borderRadius: 10 }} />
          <div className="sk-bone sk-delay-3" style={{ width: 32, height: 32, borderRadius: 10 }} />
        </div>
      </header>

      <div className="sk-shell">
        {/* Sidebar skeleton mirroring Plannex navigation */}
        <aside className="sk-sidebar" aria-hidden="true">
          {SIDEBAR_SKELETON.map((item, i) =>
            item.group ? (
              <div
                key={i}
                className="sk-bone"
                style={{ width: item.w, height: 10, borderRadius: 5, marginTop: i === 0 ? 4 : 12, marginLeft: 10 }}
              />
            ) : (
              <div key={i} className={`sk-nav-row ${item.active ? "is-active" : ""}`}>
                <div className="sk-bone sk-delay-0" style={{ width: 16, height: 16, borderRadius: 5, flexShrink: 0 }} />
                <div
                  className={`sk-bone sk-delay-${(i % 3) + 1}`}
                  style={{ width: item.w, height: 12, borderRadius: 6 }}
                />
              </div>
            ),
          )}
        </aside>

        {/* Main Workspace Skeleton mirroring DashboardView + Plannex Status Banner */}
        <main className="sk-main">
          {/* Role & Progress Showcase Banner integrated smoothly into the Dashboard layout */}
          <section className="sk-hero-banner">
            <div className="sk-hero-left">
              <div className="sk-hero-badge">
                <Sparkles size={12} /> ORDONNANCEMENT ACADÉMIQUE · MOTEUR C11
              </div>
              <div className="sk-hero-role" key={activeRole.tag}>
                <div className="sk-role-icon" style={{ background: activeRole.bg, color: activeRole.color }}>
                  <ActiveIcon size={20} />
                </div>
                <div>
                  <div className="sk-role-title">{activeRole.tag}</div>
                  <div className="sk-role-sub">{activeRole.detail}</div>
                </div>
              </div>
            </div>

            <div className="sk-hero-right">
              <div className="sk-hero-dots">
                {ROLE_HIGHLIGHTS.map((r, idx) => (
                  <button
                    key={r.tag}
                    type="button"
                    aria-label={r.tag}
                    className={`sk-dot ${idx === activeIdx ? "is-active" : ""}`}
                    style={idx === activeIdx ? { background: r.color, width: 22 } : undefined}
                    onClick={() => setActiveIdx(idx)}
                  />
                ))}
              </div>

              <div className="sk-prog-box">
                <div className="sk-prog-meta">
                  <span>
                    {progress >= 100
                      ? "Interface prête"
                      : !apiReady && progress >= 90
                        ? "Synchronisation avec le serveur Plannex..."
                        : "Chargement du tableau de bord & des données..."}
                  </span>
                  <span className="mono">{progress}%</span>
                </div>
                <div className="sk-prog-track">
                  <div className="sk-prog-fill" style={{ width: `${progress}%` }} />
                </div>
              </div>

              {apiReady && (
                <button type="button" className="sk-skip-btn" onClick={handleSkip}>
                  Ouvrir directement <ArrowRight size={13} />
                </button>
              )}
            </div>
          </section>

          {/* 4 KPI Cards Skeleton */}
          <div className="grid-4">
            {[0, 1, 2, 3].map((idx) => (
              <div key={idx} className="kpi-card" style={{ minHeight: 132 }}>
                <div className="sk-bone sk-delay-1" style={{ width: "52%", height: 12, borderRadius: 6 }} />
                <div
                  className={`sk-bone sk-delay-${idx}`}
                  style={{ position: "absolute", top: 14, right: 14, width: 36, height: 36, borderRadius: 10 }}
                />
                <div className={`sk-bone sk-delay-${idx}`} style={{ width: "36%", height: 30, borderRadius: 8, marginTop: 4 }} />
                <div style={{ display: "flex", gap: 6, flexWrap: "wrap", marginTop: 6 }}>
                  <div className={`sk-bone sk-delay-${(idx + 1) % 4}`} style={{ width: 64, height: 20, borderRadius: 999 }} />
                  <div className={`sk-bone sk-delay-${(idx + 2) % 4}`} style={{ width: 54, height: 20, borderRadius: 999 }} />
                </div>
              </div>
            ))}
          </div>

          {/* Completeness Rings Card Skeleton */}
          <div className="card">
            <div style={{ display: "flex", justifyContent: "space-between", alignItems: "center", marginBottom: 14 }}>
              <div className="sk-bone sk-delay-0" style={{ width: 280, height: 18, borderRadius: 7 }} />
              <div className="sk-bone sk-delay-2" style={{ width: 210, height: 34, borderRadius: 10 }} />
            </div>
            <div className="grid-4">
              {[0, 1, 2, 3].map((idx) => (
                <div
                  key={idx}
                  style={{
                    display: "flex",
                    alignItems: "center",
                    gap: 12,
                    padding: 10,
                    borderRadius: 12,
                    background: "var(--surface)",
                  }}
                >
                  <div className={`sk-ring-bone sk-bone sk-delay-${idx}`} />
                  <div style={{ flex: 1, display: "flex", flexDirection: "column", gap: 8 }}>
                    <div className={`sk-bone sk-delay-${idx}`} style={{ width: "78%", height: 13, borderRadius: 6 }} />
                    <div className={`sk-bone sk-delay-${(idx + 1) % 4}`} style={{ width: "58%", height: 11, borderRadius: 5 }} />
                  </div>
                </div>
              ))}
            </div>
          </div>

          {/* 3 Analytics Cards Skeleton */}
          <div className="grid-3">
            {/* Donut Card */}
            <div className="card" style={{ display: "flex", flexDirection: "column", gap: 14 }}>
              <div style={{ display: "flex", justifyContent: "space-between", alignItems: "center" }}>
                <div className="sk-bone sk-delay-0" style={{ width: 150, height: 16, borderRadius: 6 }} />
                <div className="sk-bone sk-delay-1" style={{ width: 58, height: 22, borderRadius: 999 }} />
              </div>
              <div style={{ display: "flex", alignItems: "center", gap: 16 }}>
                <div className="sk-donut-bone sk-bone sk-delay-1" />
                <div style={{ flex: 1, display: "flex", flexDirection: "column", gap: 9 }}>
                  {["88%", "76%", "82%", "70%"].map((w, i) => (
                    <div key={i} className={`sk-bone sk-delay-${i}`} style={{ width: w, height: 12, borderRadius: 6 }} />
                  ))}
                </div>
              </div>
            </div>

            {/* Bars Card 1 */}
            <div className="card" style={{ display: "flex", flexDirection: "column", gap: 12 }}>
              <div style={{ display: "flex", justifyContent: "space-between", alignItems: "center" }}>
                <div className="sk-bone sk-delay-1" style={{ width: 165, height: 16, borderRadius: 6 }} />
                <div className="sk-bone sk-delay-2" style={{ width: 88, height: 22, borderRadius: 999 }} />
              </div>
              {["92%", "82%", "64%", "58%"].map((w, i) => (
                <div key={i} style={{ display: "flex", flexDirection: "column", gap: 5 }}>
                  <div style={{ display: "flex", justifyContent: "space-between" }}>
                    <div className={`sk-bone sk-delay-${i}`} style={{ width: 92, height: 11, borderRadius: 5 }} />
                    <div className={`sk-bone sk-delay-${i}`} style={{ width: 30, height: 11, borderRadius: 5 }} />
                  </div>
                  <div className={`sk-bone sk-delay-${(i + 1) % 4}`} style={{ width: w, height: 8, borderRadius: 999 }} />
                </div>
              ))}
            </div>

            {/* Bars Card 2 */}
            <div className="card" style={{ display: "flex", flexDirection: "column", gap: 12 }}>
              <div style={{ display: "flex", justifyContent: "space-between", alignItems: "center" }}>
                <div className="sk-bone sk-delay-2" style={{ width: 175, height: 16, borderRadius: 6 }} />
                <div className="sk-bone sk-delay-3" style={{ width: 60, height: 14, borderRadius: 5 }} />
              </div>
              {["84%", "28%", "44%", "70%"].map((w, i) => (
                <div key={i} style={{ display: "flex", flexDirection: "column", gap: 5 }}>
                  <div style={{ display: "flex", justifyContent: "space-between" }}>
                    <div className={`sk-bone sk-delay-${(i + 1) % 4}`} style={{ width: 110, height: 11, borderRadius: 5 }} />
                    <div className={`sk-bone sk-delay-${(i + 1) % 4}`} style={{ width: 48, height: 11, borderRadius: 5 }} />
                  </div>
                  <div className={`sk-bone sk-delay-${(i + 2) % 4}`} style={{ width: w, height: 8, borderRadius: 999 }} />
                </div>
              ))}
            </div>
          </div>
        </main>
      </div>
    </div>
  );
};
