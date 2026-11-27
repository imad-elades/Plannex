from __future__ import annotations
import json
import os
import subprocess
import tempfile
from pathlib import Path
from typing import Any, Callable, Dict, Optional, Tuple

ROOT_DIR = Path(__file__).resolve().parent.parent


def find_planc_binary() -> Path:
    env_bin = os.environ.get("PLANC_BIN", "").strip()
    candidates = []
    if env_bin:
        candidates.append(Path(env_bin))
    candidates.extend([
        ROOT_DIR / "engine" / "build" / "Release" / "planc.exe",
        ROOT_DIR / "engine" / "build" / "Debug" / "planc.exe",
        ROOT_DIR / "engine" / "build" / "planc.exe",
        ROOT_DIR / "engine" / "build" / "Release" / "planc",
        ROOT_DIR / "engine" / "build" / "planc",
        Path("/tmp/planc"),
    ])
    for p in candidates:
        if p.exists():
            return p
    raise FileNotFoundError("Moteur C planc introuvable. Compilez engine/ avec CMake ou gcc.")


def engine_available() -> bool:
    try:
        find_planc_binary()
        return True
    except FileNotFoundError:
        return False


def run_validate(instance: Dict[str, Any]) -> Tuple[int, Dict[str, Any]]:
    planc = find_planc_binary()
    with tempfile.TemporaryDirectory() as td:
        in_p = Path(td) / "instance.json"
        out_p = Path(td) / "report.json"
        in_p.write_text(json.dumps(instance, ensure_ascii=False), encoding="utf-8")
        proc = subprocess.run([str(planc), "validate", "--in", str(in_p), "--out", str(out_p)],
                              capture_output=True, text=True, encoding="utf-8")
        rep = json.loads(out_p.read_text(encoding="utf-8")) if out_p.exists() else {"valid": False, "messages": [{"level": "error", "message": proc.stderr}]}
        return proc.returncode, rep


def run_solve(
    instance: Dict[str, Any],
    time_limit_s: float = 10.0,
    seed: int = 42,
    relaxed: bool = False,
    metaheuristic: str = "sa",
    warm_solution: Optional[Dict[str, Any]] = None,
    on_progress: Optional[Callable[[Dict[str, Any]], None]] = None,
    max_iterations: Optional[int] = None,
) -> Tuple[int, Optional[Dict[str, Any]], Optional[Dict[str, Any]]]:
    planc = find_planc_binary()
    with tempfile.TemporaryDirectory() as td:
        in_p = Path(td) / "instance.json"
        out_p = Path(td) / "solution.json"
        in_p.write_text(json.dumps(instance, ensure_ascii=False), encoding="utf-8")

        cmd = [
            str(planc), "solve",
            "--in", str(in_p),
            "--out", str(out_p),
            "--time", str(time_limit_s),
            "--seed", str(seed),
            "--threads", "1",
            "--meta", metaheuristic,
            "--progress", "jsonl",
        ]
        if max_iterations is not None and int(max_iterations) > 0:
            cmd.extend(["--max-iter", str(int(max_iterations))])
        if relaxed:
            cmd.append("--relaxed")
        if warm_solution is not None:
            warm_p = Path(td) / "warm.json"
            warm_p.write_text(json.dumps(warm_solution, ensure_ascii=False), encoding="utf-8")
            cmd.extend(["--warm", str(warm_p)])

        proc = subprocess.Popen(cmd, stdout=subprocess.DEVNULL, stderr=subprocess.PIPE, text=True, encoding="utf-8")
        assert proc.stderr is not None
        for line in proc.stderr:
            line = line.strip()
            if not line:
                continue
            try:
                ev = json.loads(line)
                if ev.get("type") == "progress" and on_progress:
                    on_progress(ev)
            except Exception:
                pass
        rc = proc.wait()

        sol = None
        rep = None
        if out_p.exists():
            raw = json.loads(out_p.read_text(encoding="utf-8"))
            if "outcome" in raw and "x" not in raw and "events" not in raw:
                rep = raw
            else:
                sol = raw
                # Mandatory independent planc verify pass (§4.2)
                v_out = Path(td) / "verify.json"
                v_proc = subprocess.run(
                    [str(planc), "verify", "--in", str(in_p), "--solution", str(out_p), "--out", str(v_out)],
                    capture_output=True, text=True, encoding="utf-8",
                )
                if v_out.exists():
                    rep = json.loads(v_out.read_text(encoding="utf-8"))
                    sol["status"]["verified"] = {
                        "by": "planc verify",
                        "ok": rep.get("valid", False) and rep.get("engine_agrees", False),
                        "locked_violations": rep.get("locked_violations", 0),
                    }
                    if v_proc.returncode != 0:
                        sol["status"]["valid"] = False
        return rc, sol, rep


def run_evaluate(instance: Dict[str, Any], solution: Dict[str, Any]) -> Tuple[int, Dict[str, Any]]:
    planc = find_planc_binary()
    with tempfile.TemporaryDirectory() as td:
        in_p = Path(td) / "instance.json"
        sol_p = Path(td) / "solution.json"
        out_p = Path(td) / "eval.json"
        in_p.write_text(json.dumps(instance, ensure_ascii=False), encoding="utf-8")
        sol_p.write_text(json.dumps(solution, ensure_ascii=False), encoding="utf-8")
        proc = subprocess.run([str(planc), "evaluate", "--in", str(in_p), "--solution", str(sol_p), "--out", str(out_p)],
                              capture_output=True, text=True, encoding="utf-8")
        rep = json.loads(out_p.read_text(encoding="utf-8")) if out_p.exists() else {"valid": False}
        return proc.returncode, rep


def run_verify(instance: Dict[str, Any], solution: Dict[str, Any]) -> Tuple[int, Dict[str, Any]]:
    planc = find_planc_binary()
    with tempfile.TemporaryDirectory() as td:
        in_p = Path(td) / "instance.json"
        sol_p = Path(td) / "solution.json"
        out_p = Path(td) / "verify.json"
        in_p.write_text(json.dumps(instance, ensure_ascii=False), encoding="utf-8")
        sol_p.write_text(json.dumps(solution, ensure_ascii=False), encoding="utf-8")
        proc = subprocess.run([str(planc), "verify", "--in", str(in_p), "--solution", str(sol_p), "--out", str(out_p)],
                              capture_output=True, text=True, encoding="utf-8")
        rep = json.loads(out_p.read_text(encoding="utf-8")) if out_p.exists() else {"valid": False}
        return proc.returncode, rep


def run_rpc_session(
    instance: Dict[str, Any],
    solution: Optional[Dict[str, Any]],
    method: str,
    params: Dict[str, Any],
) -> Dict[str, Any]:
    """Run a JSON-RPC 2.0 request via planc serve."""
    planc = find_planc_binary()
    proc = subprocess.Popen([str(planc), "serve"], stdin=subprocess.PIPE, stdout=subprocess.PIPE, stderr=subprocess.PIPE, text=True, encoding="utf-8")
    assert proc.stdin and proc.stdout
    reqs: list[Dict[str, Any]] = [
        {"jsonrpc": "2.0", "id": 1, "method": "load", "params": instance},
    ]
    if solution is not None:
        reqs.append({"jsonrpc": "2.0", "id": 10, "method": "load_solution", "params": solution})
    reqs.append({"jsonrpc": "2.0", "id": 2, "method": method, "params": params})
    reqs.append({"jsonrpc": "2.0", "id": 3, "method": "shutdown", "params": {}})
    payload = "\n".join(json.dumps(r, ensure_ascii=False) for r in reqs) + "\n"
    stdout, _ = proc.communicate(payload, timeout=30)
    lines = [json.loads(l) for l in stdout.splitlines() if l.strip()]
    for res in lines:
        if res.get("id") == 2:
            return res
    return {"error": {"code": -32000, "message": "No response from planc serve"}}


def run_move_options(instance: Dict[str, Any], solution: Dict[str, Any], item_index: int) -> Dict[str, Any]:
    return run_rpc_session(instance, solution, "move_options", {"item_index": int(item_index)})


def run_apply_move(instance: Dict[str, Any], solution: Dict[str, Any], move_payload: Dict[str, Any]) -> Dict[str, Any]:
    return run_rpc_session(instance, solution, "apply_move", move_payload)
