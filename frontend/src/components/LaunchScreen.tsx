import React, { useEffect, useState } from "react";
import { CalendarClock, Cpu, ShieldCheck, GraduationCap, FileSpreadsheet, ArrowRight } from "lucide-react";
import { PlannexLogo } from "./PlannexLogo";

interface Props {
  apiReady: boolean;
  hasError?: boolean;
  onDone: () => void;
}

const KEY_PILLARS = [
  {
    icon: CalendarClock,
    title: "Emplois du temps",
    sub: "Multi-grilles · CM / TD / TP",
    color: "#3B5BDB",
    bg: "rgba(59, 91, 219, 0.10)",
  },
  {
    icon: GraduationCap,
    title: "Examens & AJAC",
    sub: "Zéro chevauchement étudiant",
    color: "#7048E8",
    bg: "rgba(112, 72, 232, 0.10)",
  },
  {
    icon: Cpu,
    title: "Moteur C11 rapide",
    sub: "Recuit simulé · LAHC · DSATUR",
    color: "#0284C7",
    bg: "rgba(2, 132, 199, 0.10)",
  },
  {
    icon: ShieldCheck,
    title: "Vérification formelle",
    sub: "Contrôle indépendant · PMR & +33 %",
    color: "#0CA678",
    bg: "rgba(12, 166, 120, 0.10)",
  },
  {
    icon: FileSpreadsheet,
    title: "Exports matriciels",
    sub: "PDF · Excel · iCalendar · ZIP",
    color: "#D97706",
    bg: "rgba(217, 119, 6, 0.10)",
  },
];

const STATUS_MESSAGES = [
  "Initialisation de l'espace académique...",
  "Chargement des grilles horaires & contraintes...",
  "Préparation du moteur combinatoire C11...",
  "Prêt pour la planification.",
];

export const LaunchScreen: React.FC<Props> = ({ apiReady, hasError = false, onDone }) => {
  const [minElapsed, setMinElapsed] = useState(false);
  const [exiting, setExiting] = useState(false);
  const [activeIdx, setActiveIdx] = useState(0);
  const [progress, setProgress] = useState(14);

  useEffect(() => {
    const t1 = window.setTimeout(() => setProgress(42), 240);
    const t2 = window.setTimeout(() => { setActiveIdx(1); setProgress(66); }, 560);
    const t3 = window.setTimeout(() => { setActiveIdx(2); setProgress(84); }, 920);
    const t4 = window.setTimeout(() => { setActiveIdx(3); setProgress(92); }, 1280);
    const tMin = window.setTimeout(() => setMinElapsed(true), 1650);
    return () => {
      window.clearTimeout(t1);
      window.clearTimeout(t2);
      window.clearTimeout(t3);
      window.clearTimeout(t4);
      window.clearTimeout(tMin);
    };
  }, []);

  useEffect(() => {
    const cycle = window.setInterval(() => {
      setActiveIdx((i) => (i + 1) % KEY_PILLARS.length);
    }, 620);
    return () => window.clearInterval(cycle);
  }, []);

  useEffect(() => {
    if ((minElapsed && apiReady) || hasError) {
      setProgress(100);
      const tFade = window.setTimeout(() => setExiting(true), hasError ? 150 : 240);
      const tDone = window.setTimeout(() => onDone(), hasError ? 520 : 620);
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
    window.setTimeout(onDone, 320);
  };

  const statusText = progress >= 100
    ? STATUS_MESSAGES[3]
    : (!apiReady && progress >= 90)
      ? "Connexion à l'API & chargement des données..."
      : STATUS_MESSAGES[Math.min(2, Math.floor(progress / 35))];

  return (
    <div className={`launch-overlay ${exiting ? "launch-exit" : ""}`} role="status" aria-live="polite">
      {/* Subtle architectural grid backdrop */}
      <svg className="launch-grid-bg" viewBox="0 0 1200 800" preserveAspectRatio="xMidYMid slice" aria-hidden="true">
        <defs>
          <pattern id="plxSplashGrid" width="48" height="48" patternUnits="userSpaceOnUse">
            <path d="M 48 0 L 0 0 0 48" fill="none" stroke="currentColor" strokeWidth="0.7" opacity="0.10" />
          </pattern>
          <radialGradient id="plxSplashFade" cx="50%" cy="46%" r="55%">
            <stop offset="0%" stopColor="white" stopOpacity="1" />
            <stop offset="100%" stopColor="white" stopOpacity="0" />
          </radialGradient>
          <mask id="plxSplashMask">
            <rect width="1200" height="800" fill="url(#plxSplashFade)" />
          </mask>
        </defs>
        <rect width="1200" height="800" fill="url(#plxSplashGrid)" mask="url(#plxSplashMask)" />
      </svg>

      <div className="launch-orb launch-orb-1" aria-hidden="true" />
      <div className="launch-orb launch-orb-2" aria-hidden="true" />

      <div className="launch-card">
        {/* Orbiting SVG rings around Plannex logo */}
        <div className="launch-emblem">
          <svg className="launch-orbit-svg" viewBox="0 0 140 140" aria-hidden="true">
            <circle
              cx="70"
              cy="70"
              r="58"
              fill="none"
              stroke="rgba(59, 91, 219, 0.22)"
              strokeWidth="1.5"
              strokeDasharray="10 8"
              className="launch-spin-cw"
            />
            <circle
              cx="70"
              cy="70"
              r="46"
              fill="none"
              stroke="rgba(112, 72, 232, 0.25)"
              strokeWidth="1.5"
              strokeDasharray="24 14"
              className="launch-spin-ccw"
            />
          </svg>
          <div className="launch-logo-wrap">
            <PlannexLogo size={62} />
          </div>
        </div>

        <div className="launch-head">
          <span className="launch-badge">PLATEFORME D'ORDONNANCEMENT ACADÉMIQUE</span>
          <h1 className="launch-title">Plannex</h1>
          <p className="launch-subtitle">
            Planification intelligente des emplois du temps, sessions d'examens et ressources universitaires
          </p>
        </div>

        {/* Animated role & capabilities keywords */}
        <div className="launch-pillars">
          {KEY_PILLARS.map((item, idx) => {
            const Icon = item.icon;
            const isActive = idx === activeIdx;
            return (
              <div
                key={item.title}
                className={`launch-pillar ${isActive ? "is-active" : ""}`}
                style={{
                  animationDelay: `${120 + idx * 90}ms`,
                  borderColor: isActive ? item.color : undefined,
                }}
              >
                <div className="launch-pillar-icon" style={{ background: item.bg, color: item.color }}>
                  <Icon size={16} />
                </div>
                <div style={{ textAlign: "left" }}>
                  <div className="launch-pillar-title">{item.title}</div>
                  <div className="launch-pillar-sub">{item.sub}</div>
                </div>
              </div>
            );
          })}
        </div>

        {/* Smooth loading progress */}
        <div className="launch-progress-wrap">
          <div className="launch-progress-meta">
            <span>{statusText}</span>
            <span className="mono">{progress}%</span>
          </div>
          <div className="launch-progress-track">
            <div className="launch-progress-fill" style={{ width: `${progress}%` }} />
          </div>
        </div>

        {apiReady && (
          <button type="button" className="launch-skip" onClick={handleSkip}>
            Accéder à l'espace de travail <ArrowRight size={13} />
          </button>
        )}
      </div>
    </div>
  );
};
