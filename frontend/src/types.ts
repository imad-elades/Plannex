export type ProblemMode = "timetable" | "exams";

export interface ConstraintDef {
  id: string;
  name_fr: string;
  name_en: string;
  category: string;
  default_mode: "off" | "hard" | "soft";
  default_weight: number | null;
  locked: boolean;
  domain: "timetable" | "exams";
  params: Record<string, any>;
  formula: string;
  description: string;
}

export interface ConstraintInstance {
  type: string;
  mode: "off" | "hard" | "soft";
  weight?: number | null;
  params?: Record<string, any>;
  scope?: any;
  locked?: boolean;
}

export interface SolutionRecord {
  id: string;
  problem: ProblemMode;
  outcome: string;
  valid: boolean;
  optimal: boolean;
  stop_reason: string;
  hard_violations: number;
  locked_violations: number;
  soft_cost: number;
  seed: number;
  elapsed_s: number;
  origin: string;
  verified_ok: boolean;
  created_at: string;
  solution: any;
  report: any;
}

export interface Scenario {
  id: string;
  name: string;
  problem_mode: ProblemMode;
  constraints: ConstraintInstance[];
  params: Record<string, any>;
  solutions: SolutionRecord[];
}

export interface ProjectFull {
  id: string;
  name: string;
  institution: string;
  year: string;
  period_name: string;
  is_demo: boolean;
  data: any;
  scenarios: Scenario[];
}
