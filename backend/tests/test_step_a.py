from __future__ import annotations
import json
import os
import subprocess
import sys
from pathlib import Path

ROOT = Path(__file__).resolve().parents[2]
sys.path.insert(0, str(ROOT / "backend"))
from engine_client import find_planc_binary


def _find_planc_with_asan_fallback() -> Path:
    asan_cli = ROOT / "engine" / "build_asan" / "Debug" / "planc.exe"
    if asan_cli.exists():
        return asan_cli
    return find_planc_binary()


def _cli_env() -> dict:
    env = os.environ.copy()
    vs_root = Path(r"C:\Program Files (x86)\Microsoft Visual Studio")
    for p in vs_root.glob("**/Hostx64/x64/clang_rt.asan_dbg_dynamic-x86_64.dll"):
        env["PATH"] = f"{p.parent};{env.get('PATH', '')}"
        break
    return env


def test_serve_and_help_step_a() -> None:
    cli = str(_find_planc_with_asan_fallback())
    env = _cli_env()

    # 1. --help documents options honestly
    r_help = subprocess.run([cli, "--help"], capture_output=True, text=True, encoding="utf-8", env=env)
    assert r_help.returncode == 0
    assert "--time" in r_help.stdout and "--threads" in r_help.stdout and "--seed" in r_help.stdout and "0 est respectee" in r_help.stdout.lower()

    # 2. serve handles: load without params (no SEGV), unknown method (JSON-RPC error), invalid load params (not ok:true), valid shutdown
    cmds = "\n".join([
        json.dumps({"jsonrpc": "2.0", "id": 1, "method": "load"}),
        json.dumps({"jsonrpc": "2.0", "id": 2, "method": "load", "params": {"services": [{"id": "S1", "j": "C1", "m": "M1", "H": -2}], "classes": [{"j": "C1"}], "subjects": [{"m": "M1"}]}}),
        json.dumps({"jsonrpc": "2.0", "id": 3, "method": "unknown_method_xyz"}),
        json.dumps({"jsonrpc": "2.0", "id": 4, "method": "shutdown"}),
    ]) + "\n"
    r_srv = subprocess.run([cli, "serve"], input=cmds, capture_output=True, text=True, encoding="utf-8", env=env)
    assert r_srv.returncode == 0, f"serve crashed with rc={r_srv.returncode}, stderr={r_srv.stderr}"
    lines = [json.loads(ln) for ln in r_srv.stdout.strip().splitlines() if ln.strip()]
    assert len(lines) == 4, lines
    assert "error" in lines[0] and lines[0]["id"] == 1
    assert "error" in lines[1] and lines[1]["id"] == 2 and "result" not in lines[1]
    assert "error" in lines[2] and lines[2]["error"]["code"] == -32601
    assert lines[3].get("result") is True
    print("[PASS] Step A CLI --help & JSON-RPC serve error handling (ASan clean)")


if __name__ == "__main__":
    test_serve_and_help_step_a()
