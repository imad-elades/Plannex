from __future__ import annotations
import json
import os
import tempfile
from datetime import datetime, timezone
from pathlib import Path
from sqlalchemy import create_engine, Column, Integer, String, Text, Boolean, Float, DateTime, ForeignKey
from sqlalchemy.orm import declarative_base, sessionmaker, relationship

ROOT_DIR = Path(__file__).resolve().parent.parent
DATA_DIR = ROOT_DIR / "data"
IS_SERVERLESS = bool(os.environ.get("VERCEL") or os.environ.get("VERCEL_ENV") or os.environ.get("AWS_LAMBDA_FUNCTION_NAME"))


def _configure_database():
    raw_url = (os.environ.get("DATABASE_URL") or os.environ.get("POSTGRES_URL") or "").strip()
    if raw_url:
        if raw_url.startswith("postgres://"):
            raw_url = "postgresql://" + raw_url[len("postgres://"):]
        if raw_url.startswith("postgresql://"):
            return raw_url, "postgresql", {}, None
        kwargs = {"check_same_thread": False} if raw_url.startswith("sqlite:") else {}
        return raw_url, "custom", kwargs, None

    if IS_SERVERLESS:
        db_path = Path(tempfile.gettempdir()) / "plannex_app.db"
        return f"sqlite:///{db_path}", "sqlite-ephemeral", {"check_same_thread": False}, db_path

    DATA_DIR.mkdir(exist_ok=True)
    db_path = DATA_DIR / "plannex_app.db"
    return f"sqlite:///{db_path}", "sqlite-local", {"check_same_thread": False}, db_path


DB_URL, DB_MODE, _ENGINE_KWARGS, DB_PATH = _configure_database()
_POOL_KWARGS = {"pool_pre_ping": True} if DB_MODE == "postgresql" else {}

engine = create_engine(DB_URL, connect_args=_ENGINE_KWARGS, **_POOL_KWARGS)
SessionLocal = sessionmaker(autocommit=False, autoflush=False, bind=engine)
Base = declarative_base()


def utcnow() -> datetime:
    return datetime.now(timezone.utc)


class ProjectRow(Base):
    __tablename__ = "projects"
    id = Column(String(64), primary_key=True)
    name = Column(String(200), nullable=False)
    institution = Column(String(200), nullable=False, default="")
    year = Column(String(32), nullable=False, default="2026-2027")
    period_name = Column(String(64), nullable=False, default="S-impair")
    is_demo = Column(Boolean, default=False)
    data_json = Column(Text, nullable=False)
    created_at = Column(DateTime, default=utcnow)
    updated_at = Column(DateTime, default=utcnow, onupdate=utcnow)

    scenarios = relationship("ScenarioRow", back_populates="project", cascade="all, delete-orphan")


class ScenarioRow(Base):
    __tablename__ = "scenarios"
    id = Column(String(64), primary_key=True)
    project_id = Column(String(64), ForeignKey("projects.id"), nullable=False)
    name = Column(String(200), nullable=False)
    problem_mode = Column(String(32), default="timetable")
    constraints_json = Column(Text, nullable=False, default="[]")
    params_json = Column(Text, nullable=False, default="{}")
    created_at = Column(DateTime, default=utcnow)
    updated_at = Column(DateTime, default=utcnow, onupdate=utcnow)

    project = relationship("ProjectRow", back_populates="scenarios")
    solutions = relationship("SolutionRow", back_populates="scenario", cascade="all, delete-orphan")


class SolutionRow(Base):
    __tablename__ = "solutions"
    id = Column(String(64), primary_key=True)
    scenario_id = Column(String(64), ForeignKey("scenarios.id"), nullable=False)
    problem = Column(String(32), nullable=False)
    outcome = Column(String(64), nullable=False)
    valid = Column(Boolean, default=False)
    optimal = Column(Boolean, default=False)
    stop_reason = Column(String(64), default="")
    hard_violations = Column(Integer, default=0)
    locked_violations = Column(Integer, default=0)
    soft_cost = Column(Float, default=0.0)
    seed = Column(Integer, default=42)
    elapsed_s = Column(Float, default=0.0)
    origin = Column(String(32), default="generated")  # generated, imported, manual
    status_label = Column(String(32), default="draft")  # draft, retained, published
    verified_ok = Column(Boolean, default=False)
    solution_json = Column(Text, nullable=False)
    report_json = Column(Text, nullable=False, default="{}")
    created_at = Column(DateTime, default=utcnow)

    scenario = relationship("ScenarioRow", back_populates="solutions")


class AuditLogRow(Base):
    __tablename__ = "audit_logs"
    id = Column(Integer, primary_key=True, autoincrement=True)
    project_id = Column(String(64), nullable=False)
    action = Column(String(64), nullable=False)
    entity = Column(String(128), nullable=False)
    details = Column(Text, default="")
    created_at = Column(DateTime, default=utcnow)


def init_db() -> None:
    Base.metadata.create_all(bind=engine)


def get_db():
    db = SessionLocal()
    try:
        yield db
    finally:
        db.close()
