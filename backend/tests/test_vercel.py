"""Verify Vercel serverless entrypoint, DB config modes, /api/health, and /solve-sync."""
from __future__ import annotations

import os
import sys
from pathlib import Path
from unittest.mock import patch

from fastapi.testclient import TestClient

ROOT = Path(__file__).resolve().parent.parent.parent
sys.path.insert(0, str(ROOT))
sys.path.insert(0, str(ROOT / "backend"))

import database  # noqa: E402
from main import app  # noqa: E402


def test_database_url_and_serverless_modes() -> None:
    with patch.dict(os.environ, {"DATABASE_URL": "postgres://user:pass@db.example.com/plannex"}, clear=False):
        url, mode, kwargs, path = database._configure_database()
        assert url == "postgresql://user:pass@db.example.com/plannex"
        assert mode == "postgresql"
        assert kwargs == {}
        assert path is None

    with patch.dict(os.environ, {"VERCEL": "1", "DATABASE_URL": "", "POSTGRES_URL": ""}, clear=False):
        orig_serverless = database.IS_SERVERLESS
        try:
            database.IS_SERVERLESS = True
            url, mode, kwargs, path = database._configure_database()
            assert mode == "sqlite-ephemeral"
            assert url.startswith("sqlite:///")
            assert path is not None and path.name == "plannex_app.db"
        finally:
            database.IS_SERVERLESS = orig_serverless


def test_vercel_entrypoint_and_sync_solve() -> None:
    import api.index as vercel_api  # noqa: E402

    assert vercel_api.app is not None
    client = TestClient(app)

    h = client.get("/api/health")
    assert h.status_code == 200
    hj = h.json()
    assert hj["ok"] is True
    assert "serverless" in hj
    assert hj["engine_available"] is True
    assert hj["db_mode"] in ("sqlite-local", "sqlite-ephemeral", "postgresql", "custom")

    projs = client.get("/api/projects").json()
    assert any(p["id"] == "demo_polytech_atlas" for p in projs)
    full_proj = client.get("/api/projects/demo_polytech_atlas").json()
    sc_id = full_proj["scenarios"][0]["id"]

    res = client.post(
        "/api/projects/demo_polytech_atlas/solve-sync",
        json={
            "scenario_id": sc_id,
            "problem": "timetable",
            "time_limit_s": 2.0,
            "max_iterations": 250,
            "seed": 42,
            "metaheuristic": "sa",
        },
    )
    assert res.status_code == 200, res.text
    body = res.json()
    assert body["exit_code"] == 0
    assert body["solution_id"]
    assert body["solution"]["status"]["valid"] is True
    assert isinstance(body["progress"], list)
    assert body["python_verify"]["valid"] is True


if __name__ == "__main__":
    test_database_url_and_serverless_modes()
    test_vercel_entrypoint_and_sync_solve()
    print("[PASS] Vercel serverless config, /api/health, and /solve-sync verified")
