import React, { useEffect, useState } from "react";
import {
  LayoutDashboard, Calendar, Building, Building2, Layers, Users, BookOpen,
  Sliders, Play, Table2, BarChart3, Search, Moon, Sun, GraduationCap,
  PanelLeftClose, PanelLeftOpen
} from "lucide-react";
import { api } from "./api";
import { ProblemMode, ProjectFull } from "./types";
import { DashboardView } from "./components/DashboardView";
import { DataViews } from "./components/DataViews";
import { ConstraintsView } from "./components/ConstraintsView";
import { GenerateView } from "./components/GenerateView";
import { TimetableResultsView } from "./components/TimetableResultsView";
import { ExamsResultsView } from "./components/ExamsResultsView";
import { ReportsExportsView } from "./components/ReportsExportsView";
import { PlannexLogo } from "./components/PlannexLogo";
import { LaunchScreen } from "./components/LaunchScreen";

export const App: React.FC = () => {
  const [projects, setProjects] = useState<any[]>([]);
  const [activeId, setActiveId] = useState<string>("");
  const [project, setProject] = useState<ProjectFull | null>(null);
  const [mode, setMode] = useState<ProblemMode>("timetable");
  const [tab, setTab] = useState<string>("dashboard");
  const [dark, setDark] = useState(false);
  const [sidebarOpen, setSidebarOpen] = useState(true);
  const [toast, setToast] = useState<string>("");
  const [cmdOpen, setCmdOpen] = useState(false);
  const [cmdQuery, setCmdQuery] = useState("");
  const [showLaunch, setShowLaunch] = useState(true);
  const [initialError, setInitialError] = useState(false);

  const showToast = (msg: string) => {
    setToast(msg);
    setTimeout(() => setToast(""), 3500);
  };

  const loadListAndProject = async (targetId?: string) => {
    const list = await api.get<any[]>("/api/projects");
    setProjects(list);
    if (list.length === 0) {
      setActiveId("");
      setProject(null);
      return;
    }
    const candidate = targetId || activeId;
    const id = (candidate && list.some((p) => p.id === candidate)) ? candidate : list[0].id;
    setActiveId(id);
    const full = await api.get<ProjectFull>(`/api/projects/${id}`);
    setProject(full);
  };

  useEffect(() => {
    loadListAndProject().catch((e) => {
      setInitialError(true);
      showToast(e.message);
    });
  }, []);

  useEffect(() => {
    document.documentElement.setAttribute("data-theme", dark ? "dark" : "light");
  }, [dark]);

  useEffect(() => {
    const onKey = (e: KeyboardEvent) => {
      if ((e.ctrlKey || e.metaKey) && e.key.toLowerCase() === "k") {
        e.preventDefault();
        setCmdOpen((v) => !v);
      }
      if ((e.ctrlKey || e.metaKey) && e.key.toLowerCase() === "b") {
        e.preventDefault();
        setSidebarOpen((v) => !v);
      }
      if (e.key === "Escape") {
        setCmdOpen(false);
      }
    };
    window.addEventListener("keydown", onKey);
    return () => window.removeEventListener("keydown", onKey);
  }, []);

  const navItems = [
    { group: "GÉNÉRAL", items: [{ id: "dashboard", label: "Tableau de bord", icon: <LayoutDashboard size={16} /> }] },
    {
      group: "DONNÉES",
      items: [
        { id: "institution", label: "Établissement & Logo", icon: <Building size={16} /> },
        { id: "calendar", label: "Calendrier & Grilles", icon: <Calendar size={16} /> },
        { id: "rooms", label: "Salles & Blocs", icon: <Building2 size={16} /> },
        { id: "formations", label: "Formations & AJAC", icon: <Layers size={16} /> },
        { id: "teachers", label: "Enseignants & Dispos", icon: <Users size={16} /> },
        { id: "services", label: mode === "exams" ? "Épreuves & Inscrits" : "Modules & Services", icon: <BookOpen size={16} /> },
      ],
    },
    {
      group: "OPTIMISATION",
      items: [
        { id: "constraints", label: "Contraintes", icon: <Sliders size={16} /> },
        { id: "generate", label: "Génération C11", icon: <Play size={16} /> },
        { id: "results", label: mode === "exams" ? "Examens & Graphe" : "Résultats & Ajustement", icon: <Table2 size={16} /> },
        { id: "reports", label: "Rapports & Exports", icon: <BarChart3 size={16} /> },
      ],
    },
  ];

  // Global search entries (Ctrl+K)
  const searchResults = (() => {
    if (!project || !cmdQuery.trim()) return [];
    const q = cmdQuery.toLowerCase();
    const out: { label: string; sub: string; tab: string }[] = [];
    for (const t of project.data.teachers || []) {
      if (t.name.toLowerCase().includes(q)) out.push({ label: t.name, sub: "Enseignant", tab: "teachers" });
    }
    for (const r of project.data.rooms || []) {
      if (r.id.toLowerCase().includes(q)) out.push({ label: r.id, sub: `Salle (${r.capacity} pl.)`, tab: "rooms" });
    }
    for (const c of project.data.classes || []) {
      if (c.j.toLowerCase().includes(q)) out.push({ label: c.j, sub: "Classe / Promotion", tab: "formations" });
    }
    return out.slice(0, 10);
  })();

  return (
    <div>
      {showLaunch && (
        <LaunchScreen
          apiReady={Boolean(project)}
          hasError={initialError}
          onDone={() => setShowLaunch(false)}
        />
      )}
      {/* Topbar (§12.3) */}
      <header className="topbar">
        <div style={{ display: "flex", alignItems: "center", gap: 14 }}>
          <button
            className="btn"
            onClick={() => setSidebarOpen((v) => !v)}
            title={sidebarOpen ? "Masquer le menu latéral (Ctrl+B)" : "Afficher le menu latéral (Ctrl+B)"}
            aria-label="Basculer le menu latéral"
            style={{ padding: "6px 8px" }}
          >
            {sidebarOpen ? <PanelLeftClose size={17} /> : <PanelLeftOpen size={17} />}
          </button>

          <div className="brand">
            {project?.data?.meta?.logo ? (
              <img
                src={project.data.meta.logo}
                alt="Logo établissement"
                style={{ width: 32, height: 32, objectFit: "contain", borderRadius: 8, background: "#fff", border: "1px solid var(--border)", padding: 2 }}
              />
            ) : (
              <PlannexLogo size={32} />
            )}
            <span style={{ letterSpacing: "-0.01em" }}>
              {project?.data?.meta?.sigle ? (
                <>Plannex <span style={{ color: "var(--ink-muted)", fontWeight: 500 }}>· {project.data.meta.sigle}</span></>
              ) : "Plannex"}
            </span>
          </div>

          <div className="mode-switch">
            <button className={mode === "timetable" ? "active-tt" : ""} onClick={() => setMode("timetable")}>
              Emplois du temps
            </button>
            <button className={mode === "exams" ? "active-ex" : ""} onClick={() => setMode("exams")}>
              <GraduationCap size={13} style={{ verticalAlign: "-2px" }} /> Examens
            </button>
          </div>

          {project && (
            <div className="mode-switch" title="Basculer entre Semestre Impair (S1/S3/S5) et Semestre Pair (S2/S4/S6 avec S6 en Stage PFE)">
              {(["impair", "pair"] as const).map((par) => {
                const cur = project.data?.meta?.semester_parity || "impair";
                return (
                  <button
                    key={par}
                    className={cur === par ? "active-tt" : ""}
                    onClick={async () => {
                      if (cur === par) return;
                      try {
                        const res = await api.post(`/api/projects/${project.id}/switch-semester`, { parity: par });
                        await loadListAndProject(project.id);
                        const pfe = res.s6_pfe_classes?.length || 0;
                        showToast(par === "pair"
                          ? `Semestre Pair activé (${pfe} promos S6 en stage PFE — salles libérées !).`
                          : "Semestre Impair (S1/S3/S5) activé.");
                      } catch (err: any) {
                        showToast(`✕ Erreur changement de semestre : ${err.message}`);
                      }
                    }}
                  >
                    {par === "impair" ? "Impair (S1·S3·S5)" : "Pair (S2·S4·S6 PFE)"}
                  </button>
                );
              })}
            </div>
          )}
        </div>

        <div style={{ display: "flex", alignItems: "center", gap: 10 }}>
          <select value={activeId} onChange={(e) => loadListAndProject(e.target.value)}>
            {projects.map((p) => (
              <option key={p.id} value={p.id}>
                {p.name}
              </option>
            ))}
          </select>

          <button className="btn" onClick={() => setCmdOpen(true)} title="Recherche globale (Ctrl+K)">
            <Search size={14} /> <span className="mono" style={{ fontSize: 11 }}>Ctrl+K</span>
          </button>

          <button className="btn" onClick={() => setDark((d) => !d)} title="Thème clair / sombre">
            {dark ? <Sun size={15} /> : <Moon size={15} />}
          </button>
        </div>
      </header>

      <div className={sidebarOpen ? "shell" : "shell sidebar-hidden"}>
        <aside className="sidebar" aria-hidden={!sidebarOpen}>
          {navItems.map((grp) => (
            <React.Fragment key={grp.group}>
              <div className="nav-section">{grp.group}</div>
              {grp.items.map((item) => {
                const isActive = tab === item.id;
                const cls = isActive ? (mode === "exams" ? "nav-btn active-exam" : "nav-btn active") : "nav-btn";
                return (
                  <button key={item.id} className={cls} onClick={() => setTab(item.id)}>
                    {item.icon}
                    <span>{item.label}</span>
                  </button>
                );
              })}
            </React.Fragment>
          ))}
        </aside>

        <main className="main">
          {!project ? (
            <div className="card">Chargement du projet...</div>
          ) : tab === "dashboard" ? (
            <DashboardView project={project} mode={mode} onNavigate={setTab} onRefresh={loadListAndProject} onToast={showToast} />
          ) : ["institution", "calendar", "rooms", "formations", "teachers", "services"].includes(tab) ? (
            <DataViews section={tab === "services" && mode === "exams" ? "exams_data" : tab} project={project} onRefresh={() => loadListAndProject(project.id)} onToast={showToast} />
          ) : tab === "constraints" ? (
            <ConstraintsView project={project} mode={mode} onRefresh={() => loadListAndProject(project.id)} onToast={showToast} />
          ) : tab === "generate" ? (
            <GenerateView project={project} mode={mode} onRefresh={() => loadListAndProject(project.id)} onNavigate={setTab} onToast={showToast} />
          ) : tab === "results" ? (
            mode === "exams" ? (
              <ExamsResultsView project={project} onRefresh={() => loadListAndProject(project.id)} onToast={showToast} />
            ) : (
              <TimetableResultsView project={project} onRefresh={() => loadListAndProject(project.id)} onToast={showToast} />
            )
          ) : (
            <ReportsExportsView project={project} mode={mode} />
          )}
        </main>
      </div>

      {toast && (
        <div
          style={{
            position: "fixed",
            bottom: 20,
            right: 20,
            background: "var(--ink)",
            color: "var(--card)",
            padding: "10px 16px",
            borderRadius: 10,
            boxShadow: "var(--shadow)",
            zIndex: 90,
            fontWeight: 600,
          }}
        >
          {toast}
        </div>
      )}

      {cmdOpen && (
        <div className="modal-backdrop" onClick={() => setCmdOpen(false)}>
          <div className="modal" onClick={(e) => e.stopPropagation()}>
            <h3 style={{ marginBottom: 10 }}>Recherche rapide (Ctrl+K)</h3>
            <input
              type="text"
              autoFocus
              placeholder="Rechercher un enseignant, une salle, une classe..."
              value={cmdQuery}
              onChange={(e) => setCmdQuery(e.target.value)}
              style={{ width: "100%", marginBottom: 12 }}
            />
            <div style={{ display: "flex", flexDirection: "column", gap: 6 }}>
              {searchResults.map((r, i) => (
                <button
                  key={i}
                  className="btn"
                  style={{ justifyContent: "space-between" }}
                  onClick={() => {
                    setTab(r.tab);
                    setCmdOpen(false);
                  }}
                >
                  <span>{r.label}</span>
                  <span className="pill pill-info">{r.sub}</span>
                </button>
              ))}
            </div>
          </div>
        </div>
      )}
    </div>
  );
};
