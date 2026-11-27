import React, { useEffect, useState } from "react";
import { Lock, HelpCircle, Sliders } from "lucide-react";
import { ConstraintDef, ConstraintInstance, ProblemMode, ProjectFull } from "../types";
import { api } from "../api";

interface Props {
  project: ProjectFull;
  mode: ProblemMode;
  onRefresh: () => Promise<void>;
  onToast: (msg: string) => void;
}

function formatMath(latex: string): string {
  return latex
    .replace(/\\sum/g, "∑")
    .replace(/\\le/g, "≤")
    .replace(/\\ge/g, "≥")
    .replace(/\\ne/g, "≠")
    .replace(/\\in/g, "∈")
    .replace(/\\notin/g, "∉")
    .replace(/\\forall/g, "∀")
    .replace(/\\exists/g, "∃")
    .replace(/\\mathcal\{U\}/g, "U")
    .replace(/\\mathcal\{R\}/g, "R")
    .replace(/\\mathrm\{([^}]+)\}/g, "$1")
    .replace(/\\text\{([^}]+)\}/g, "$1")
    .replace(/\\hat\{([^}]+)\}/g, "$1̂")
    .replace(/\\bar\{([^}]+)\}/g, "$1̄")
    .replace(/\\big\lvert|\\lvert|\\rvert/g, "|")
    .replace(/\\frac\{([^}]+)\}\{([^}]+)\}/g, "($1)/($2)")
    .replace(/\\lceil/g, "⌈")
    .replace(/\\rceil/g, "⌉")
    .replace(/\\varrho/g, "ϱ")
    .replace(/\\pi/g, "π")
    .replace(/\\mu/g, "μ")
    .replace(/\\phi|\\varphi/g, "φ")
    .replace(/\\psi/g, "ψ")
    .replace(/\\epsilon/g, "ε")
    .replace(/\\Theta/g, "Θ")
    .replace(/\\Xi/g, "Ξ")
    .replace(/\\eta/g, "η")
    .replace(/\\xi/g, "ξ")
    .replace(/\\delta/g, "δ")
    .replace(/\\max/g, "max")
    .replace(/\\min/g, "min")
    .replace(/\\quad|\\ /g, " ");
}

export const ConstraintsView: React.FC<Props> = ({ project, mode, onRefresh, onToast }) => {
  const [catalog, setCatalog] = useState<ConstraintDef[]>([]);
  const [profiles, setProfiles] = useState<Record<string, any>>({});
  const [search, setSearch] = useState("");
  const [filterMode, setFilterMode] = useState<"all" | "hard" | "soft" | "off">("all");
  const [explainDef, setExplainDef] = useState<ConstraintDef | null>(null);

  const sc = project.scenarios[0];
  const instances: ConstraintInstance[] = sc?.constraints || [];

  useEffect(() => {
    api.get("/api/constraints/catalog").then((res) => {
      setCatalog(res.constraints || []);
      setProfiles(res.profiles || {});
    });
  }, []);

  const updateConstraints = async (next: ConstraintInstance[], msg = "Contraintes enregistrées.") => {
    try {
      await api.put(`/api/scenarios/${sc.id}/constraints`, { constraints: next });
      await onRefresh();
      onToast(msg);
    } catch (e: any) {
      onToast(e.message);
    }
  };

  const applyProfile = async (key: string) => {
    try {
      const res = await api.post(`/api/scenarios/${sc.id}/apply-profile/${key}`);
      await onRefresh();
      onToast(`Profil « ${res.profile} » appliqué.`);
    } catch (e: any) {
      onToast(e.message);
    }
  };

  const domainDefs = catalog.filter((c) => c.domain === mode);
  const instMap = Object.fromEntries(instances.map((i) => [i.type, i]));

  const visible = domainDefs.filter((def) => {
    const inst = instMap[def.id] || { type: def.id, mode: def.default_mode };
    if (filterMode !== "all" && inst.mode !== filterMode) return false;
    if (search) {
      const q = search.toLowerCase();
      return def.id.toLowerCase().includes(q) || def.name_fr.toLowerCase().includes(q) || def.category.toLowerCase().includes(q);
    }
    return true;
  });

  const setItemMode = (id: string, nextMode: "off" | "hard" | "soft") => {
    const def = catalog.find((c) => c.id === id);
    if (def?.locked) return;
    const next = instances.map((i) => (i.type === id ? { ...i, mode: nextMode } : i));
    if (!next.some((i) => i.type === id)) {
      next.push({ type: id, mode: nextMode, weight: def?.default_weight ?? 5, params: def?.params || {} });
    }
    updateConstraints(next);
  };

  const setItemWeight = (id: string, weight: number) => {
    const def = catalog.find((c) => c.id === id);
    if (def?.locked) return;
    const next = instances.map((i) => (i.type === id ? { ...i, weight } : i));
    updateConstraints(next, `Poids de ${id} mis à jour (${weight}).`);
  };

  return (
    <div style={{ display: "flex", flexDirection: "column", gap: 16 }}>
      <div style={{ display: "flex", justifyContent: "space-between", alignItems: "flex-end", flexWrap: "wrap", gap: 12 }}>
        <div>
          <h2><Sliders size={18} /> Catalogue des contraintes ({mode === "exams" ? "Examens" : "Emplois du temps"})</h2>
          <div style={{ color: "var(--ink-muted)" }}>
            Réglez chaque contrainte (Off / Dure / Souple) et sa pondération. Les contraintes marquées <Lock size={12} /> sont verrouillées.
          </div>
        </div>
        <div style={{ display: "flex", gap: 6, flexWrap: "wrap" }}>
          {Object.entries(profiles)
            .filter(([key]) => mode === "timetable" || key !== "stability")
            .map(([key, p]) => (
              <button key={key} className="btn" onClick={() => applyProfile(key)}>
                Profil : {p.name}
              </button>
            ))}
        </div>
      </div>

      <div style={{ display: "flex", gap: 10, flexWrap: "wrap", alignItems: "center" }}>
        <input type="text" placeholder="Rechercher H-05, AJAC, trous..." value={search} onChange={(e) => setSearch(e.target.value)} style={{ width: 260 }} />
        {(["all", "hard", "soft", "off"] as const).map((m) => (
          <button key={m} className={`btn ${filterMode === m ? "btn-primary" : ""}`} onClick={() => setFilterMode(m)}>
            {m === "all" ? "Toutes" : m === "hard" ? "Dures" : m === "soft" ? "Souples" : "Désactivées"}
          </button>
        ))}
      </div>

      <div style={{ display: "flex", flexDirection: "column", gap: 10 }}>
        {visible.map((def) => {
          const inst = instMap[def.id] || { type: def.id, mode: def.default_mode, weight: def.default_weight };
          const isLocked = def.locked;
          return (
            <div
              key={def.id}
              className="card"
              style={{
                padding: "14px 18px",
                display: "flex",
                justifyContent: "space-between",
                alignItems: "center",
                gap: 16,
                flexWrap: "wrap",
                borderLeft: isLocked ? "4px solid var(--error)" : inst.mode === "hard" ? "4px solid var(--primary)" : inst.mode === "soft" ? "4px solid var(--warning)" : "4px solid var(--border)",
              }}
            >
              <div style={{ flex: 1, minWidth: 260 }}>
                <div style={{ display: "flex", alignItems: "center", gap: 8, flexWrap: "wrap" }}>
                  <span className="mono" style={{ fontWeight: 700, fontSize: 13 }}>{def.id}</span>
                  <strong>{def.name_fr}</strong>
                  <span className="pill pill-info">{def.category}</span>
                  {isLocked && (
                    <span className="pill pill-err">
                      <Lock size={12} /> VERROUILLÉE (invariant)
                    </span>
                  )}
                </div>
                <div style={{ fontSize: 13, color: "var(--ink-muted)", marginTop: 4 }}>{def.description}</div>
              </div>

              <div style={{ display: "flex", alignItems: "center", gap: 12, flexWrap: "wrap" }}>
                {isLocked ? (
                  <div className="pill pill-err" title="Ne peut jamais être désactivée ou assouplie">
                    Mode : Dure (fixe · lecture seule)
                  </div>
                ) : (
                  <>
                    <div className="mode-switch">
                      {(["off", "hard", "soft"] as const).map((m) => (
                        <button
                          key={m}
                          onClick={() => setItemMode(def.id, m)}
                          style={{
                            background: inst.mode === m ? (m === "hard" ? "var(--primary)" : m === "soft" ? "var(--warning)" : "var(--ink-muted)") : "transparent",
                            color: inst.mode === m ? "#fff" : "var(--ink-muted)",
                          }}
                        >
                          {m === "off" ? "Off" : m === "hard" ? "Dure" : "Souple"}
                        </button>
                      ))}
                    </div>
                    {inst.mode === "soft" && (
                      <label style={{ display: "flex", alignItems: "center", gap: 6 }}>
                        <span style={{ fontSize: 12, color: "var(--ink-muted)" }}>Poids</span>
                        <input
                          type="number"
                          min={1}
                          max={10000}
                          value={inst.weight ?? def.default_weight ?? 1}
                          onChange={(e) => setItemWeight(def.id, Number(e.target.value))}
                          style={{ width: 72 }}
                        />
                      </label>
                    )}
                  </>
                )}
                <button className="btn" onClick={() => setExplainDef(def)}>
                  <HelpCircle size={14} /> Comprendre
                </button>
              </div>
            </div>
          );
        })}
      </div>

      {explainDef && (
        <div className="modal-backdrop" onClick={() => setExplainDef(null)}>
          <div className="modal" onClick={(e) => e.stopPropagation()}>
            <div style={{ display: "flex", justifyContent: "space-between", alignItems: "center" }}>
              <h2>{explainDef.id} — {explainDef.name_fr}</h2>
              {explainDef.locked && <span className="pill pill-err"><Lock size={12} /> Verrouillée</span>}
            </div>
            <p style={{ marginTop: 10 }}>{explainDef.description}</p>
            <div style={{ background: "var(--surface)", padding: 14, borderRadius: 10, border: "1px solid var(--border)", marginTop: 12 }}>
              <div style={{ fontSize: 11, fontWeight: 700, color: "var(--ink-muted)", marginBottom: 4 }}>FORMULE MATHÉMATIQUE (§7 / §8)</div>
              <code style={{ fontSize: 14, fontWeight: 600 }}>
                {formatMath(explainDef.formula).split(/(_\{[^}]+\}|\^\{[^}]+\}|_[a-zA-Z0-9]+)/g).map((part, idx) => {
                  if (part.startsWith("_{") && part.endsWith("}")) return <sub key={idx}>{part.slice(2, -1)}</sub>;
                  if (part.startsWith("_")) return <sub key={idx}>{part.slice(1)}</sub>;
                  if (part.startsWith("^{") && part.endsWith("}")) return <sup key={idx}>{part.slice(2, -1)}</sup>;
                  return <React.Fragment key={idx}>{part}</React.Fragment>;
                })}
              </code>
            </div>
            <div style={{ display: "flex", justifyContent: "flex-end", marginTop: 16 }}>
              <button className="btn btn-primary" onClick={() => setExplainDef(null)}>Fermer</button>
            </div>
          </div>
        </div>
      )}
    </div>
  );
};
