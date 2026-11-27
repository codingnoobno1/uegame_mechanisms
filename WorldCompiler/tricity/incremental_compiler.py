"""Milestone 16 — Safe Incremental Geographical Compiler & Shared Atomic Unreal Execution Lock.

Guarantees:
  1. Shared atomic lock at `D:/uegame/UNREAL_EXCLUSIVE.lock` (100% compatible with Claude's
     `WorldCompiler/ows_arch/unreal_lock.ps1`!), enriched with `heartbeat_utc`, `milestone`,
     and `recovery_metadata`.
  2. Strict protection guardrails: REFUSES any write/delete targeting protected legacy maps,
     Claude's `ows_arch/` / `OpenWorldStreaming/` / `OWS_Phase3A/`, Sukhna stabilization or
     realism baselines, or `amityhorror.uproject`.
  3. Never deletes actors or files via global naming-prefix filters — safe deletion operates
     strictly on explicit manifest-tracked owned `(region_id, tile_id)` records.
  4. Deterministic input SHA-256 skip-unchanged ledger, dry-run mode, atomic rollback snapshots,
     resumable batch jobs, and per-tile progress logging.
"""
import hashlib
import json
import os
import shutil
import subprocess
import sys
import time
from datetime import datetime, timezone
from pathlib import Path

LOCK_PATH = Path(r"D:\uegame\UNREAL_EXCLUSIVE.lock")
PROJECT_DIR = Path(r"D:\uegame\amityhorror")
WC_DIR = PROJECT_DIR / "WorldCompiler"
STATE_PATH = WC_DIR / "AssetPipeline" / "Logs" / "incremental_compiler_state.json"
ROLLBACK_ROOT = WC_DIR / "WorldData" / "Compiled_v2" / ".rollback"

# Paths that the geographical compiler is STRICTLY FORBIDDEN from mutating or deleting
PROTECTED_PATH_FRAGMENTS = (
    "WorldCompiler/ows_arch",
    "WorldCompiler/design/OpenWorldStreaming",
    "Content/Tricity_UT/OWS_Phase3A",
    "Content/Tricity_UT/MasterWorld/Tricity_Master",
    "Content/Tricity_UT/Simulation/Tricity_SukhnaLake_Stab",
    "Content/Tricity_UT/Simulation/Tricity_SukhnaLake_Realism",
    "Content/Tricity_UT/Simulation/Tricity_VehicleLab",
    "Content/Tricity_UT/Simulation/Tricity_EnvironmentLab",
    "Content/newmaps",
    "Content/Maps",
    "WorldData/Compiled/mohali_82a_amity",
    "amityhorror.uproject",
)


def _utc_now() -> str:
    return datetime.now(timezone.utc).strftime("%Y-%m-%dT%H:%M:%SZ")


def assert_path_unprotected(path: Path):
    """Hard guardrail: raise PermissionError if a target path intersects any protected asset."""
    norm = str(path.resolve()).replace("\\", "/")
    for frag in PROTECTED_PATH_FRAGMENTS:
        if frag.lower() in norm.lower():
            raise PermissionError(f"BLOCKED mutation on protected path ({frag}): {norm}")


def sha256_path(path: Path) -> str:
    h = hashlib.sha256()
    with path.open("rb") as f:
        for chunk in iter(lambda: f.read(1 << 20), b""):
            h.update(chunk)
    return h.hexdigest()


def list_running_unreal_pids() -> list[int]:
    """Return active UnrealEditor / UnrealEditor-Cmd PIDs on Windows (ignores UnrealTraceServer)."""
    try:
        out = subprocess.check_output(
            ["powershell", "-NoProfile", "-Command",
             "Get-Process -Name 'UnrealEditor','UnrealEditor-Cmd' -ErrorAction SilentlyContinue | Select-Object -ExpandProperty Id"],
            text=True, timeout=10,
        )
        return [int(x.strip()) for x in out.splitlines() if x.strip().isdigit()]
    except Exception:
        return []


def is_pid_alive(pid: int) -> bool:
    if pid <= 0:
        return False
    try:
        out = subprocess.check_output(
            ["powershell", "-NoProfile", "-Command",
             f"if (Get-Process -Id {int(pid)} -ErrorAction SilentlyContinue) {{ 'ALIVE' }} else {{ 'DEAD' }}"],
            text=True, timeout=5,
        )
        return "ALIVE" in out
    except Exception:
        return False


class SharedUnrealLock:
    """Atomic cross-agent Unreal execution lock compatible with Claude's `unreal_lock.ps1`."""

    def __init__(self, owner: str = "antigravity-phase3b", lock_path: Path = LOCK_PATH):
        self.owner = owner
        self.lock_path = Path(lock_path)

    def inspect(self) -> dict:
        running = list_running_unreal_pids()
        data = None
        if self.lock_path.exists():
            try:
                data = json.loads(self.lock_path.read_text(encoding="utf-8-sig"))
            except Exception:
                data = {"corrupt": True}
        stale = False
        reason = "unlocked"
        if data is not None:
            pid = int(data.get("pid", 0) or 0)
            if pid > 0 and not is_pid_alive(pid) and not running:
                stale = True
                reason = f"recorded_pid_{pid}_dead_and_no_unreal_running"
            else:
                reason = f"held_by_{data.get('owner', 'unknown')}_pid_{pid}"
        elif running:
            reason = f"untracked_unreal_running_pids_{running}"
        return {
            "locked": data is not None or bool(running),
            "lock_file": str(self.lock_path),
            "lock_data": data,
            "stale": stale,
            "running_unreal_pids": running,
            "status_reason": reason,
        }

    def acquire(self, purpose: str, milestone: str, recovery_hint: str = "") -> bool:
        st = self.inspect()
        if st["running_unreal_pids"]:
            return False
        if st["lock_data"] is not None and not st["stale"]:
            return False
        if st["stale"] and self.lock_path.exists():
            self.lock_path.unlink(missing_ok=True)

        payload = {
            "owner": self.owner,
            "pid": 0,
            "purpose": purpose,
            "milestone": milestone,
            "started_utc": _utc_now(),
            "heartbeat_utc": _utc_now(),
            "recovery_metadata": {"hint": recovery_hint, "safe_to_reclaim_when_pid_dead": True},
        }
        # Atomic exclusive creation via O_CREAT | O_EXCL so two agents can never race-create
        try:
            fd = os.open(str(self.lock_path), os.O_CREAT | os.O_EXCL | os.O_WRONLY)
            with os.fdopen(fd, "w", encoding="utf-8") as f:
                json.dump(payload, f, indent=2)
            return True
        except FileExistsError:
            return False

    def heartbeat(self, unreal_pid: int | None = None, progress_note: str = ""):
        if not self.lock_path.exists():
            return
        data = json.loads(self.lock_path.read_text(encoding="utf-8-sig"))
        if data.get("owner") != self.owner:
            raise RuntimeError(f"Lock owned by {data.get('owner')}, refusing heartbeat from {self.owner}")
        if unreal_pid is not None:
            data["pid"] = int(unreal_pid)
        data["heartbeat_utc"] = _utc_now()
        if progress_note:
            data.setdefault("recovery_metadata", {})["last_progress"] = progress_note
        tmp = self.lock_path.with_suffix(".tmp")
        tmp.write_text(json.dumps(data, indent=2), encoding="utf-8")
        os.replace(tmp, self.lock_path)

    def release(self) -> bool:
        if not self.lock_path.exists():
            return True
        data = json.loads(self.lock_path.read_text(encoding="utf-8-sig"))
        if data.get("owner") != self.owner:
            return False
        self.lock_path.unlink(missing_ok=True)
        return True


class IncrementalJobManager:
    """Deterministic skip-unchanged, dry-run, rollback, and crash-recovery ledger for tile/asset batches."""

    def __init__(self, state_path: Path = STATE_PATH):
        self.state_path = Path(state_path)
        self.state_path.parent.mkdir(parents=True, exist_ok=True)
        self.state = self._load()

    def _load(self) -> dict:
        if self.state_path.exists():
            return json.loads(self.state_path.read_text(encoding="utf-8"))
        return {"schema": "tricity-incremental-state-v1", "jobs": {}, "history": []}

    def _save(self):
        tmp = self.state_path.with_suffix(".tmp")
        tmp.write_text(json.dumps(self.state, indent=2, sort_keys=True) + "\n", encoding="utf-8")
        os.replace(tmp, self.state_path)

    def compute_input_hash(self, input_files: list[Path], params: dict) -> str:
        h = hashlib.sha256()
        for p in sorted(input_files, key=lambda x: str(x)):
            h.update(str(p.resolve()).encode("utf-8"))
            h.update(sha256_path(p).encode("utf-8"))
        h.update(json.dumps(params, sort_keys=True).encode("utf-8"))
        return h.hexdigest()

    def needs_run(self, job_id: str, input_hash: str, output_files: list[Path]) -> bool:
        rec = self.state["jobs"].get(job_id)
        if not rec or rec.get("status") != "COMPLETED":
            return True
        if rec.get("input_hash") != input_hash:
            return True
        return not all(Path(p).exists() for p in output_files)

    def snapshot_for_rollback(self, job_id: str, target_files: list[Path]) -> Path:
        snap_dir = ROLLBACK_ROOT / f"{job_id}_{int(time.time())}"
        snap_dir.mkdir(parents=True, exist_ok=True)
        manifest = {}
        for p in target_files:
            assert_path_unprotected(p)
            if p.exists():
                rel = p.name
                shutil.copy2(p, snap_dir / rel)
                manifest[str(p.resolve())] = rel
        (snap_dir / "rollback_manifest.json").write_text(json.dumps(manifest, indent=2), encoding="utf-8")
        return snap_dir

    def rollback(self, snap_dir: Path) -> int:
        man = json.loads((snap_dir / "rollback_manifest.json").read_text(encoding="utf-8"))
        restored = 0
        for orig_str, rel in man.items():
            orig = Path(orig_str)
            assert_path_unprotected(orig)
            shutil.copy2(snap_dir / rel, orig)
            restored += 1
        return restored

    def run_job(self, job_id: str, region_id: str, tile_id: str, input_files: list[Path],
                output_files: list[Path], params: dict, fn, dry_run: bool = False) -> dict:
        for p in output_files:
            assert_path_unprotected(p)
        ihash = self.compute_input_hash(input_files, params)
        if not self.needs_run(job_id, ihash, output_files):
            return {"job_id": job_id, "action": "SKIPPED_UNCHANGED", "input_hash": ihash}
        if dry_run:
            return {"job_id": job_id, "action": "DRY_RUN_WOULD_EXECUTE", "input_hash": ihash,
                    "outputs": [str(p) for p in output_files]}

        snap = self.snapshot_for_rollback(job_id, output_files)
        self.state["jobs"][job_id] = {
            "region_id": region_id, "tile_id": tile_id, "status": "IN_PROGRESS",
            "input_hash": ihash, "started_utc": _utc_now(), "rollback_snapshot": str(snap),
            "owned_outputs": [str(p.resolve()) for p in output_files],
        }
        self._save()
        try:
            result = fn()
            self.state["jobs"][job_id]["status"] = "COMPLETED"
            self.state["jobs"][job_id]["completed_utc"] = _utc_now()
            self.state["jobs"][job_id]["output_hashes"] = {
                str(p.resolve()): sha256_path(p) for p in output_files if p.exists()
            }
            self.state["history"].append({"job_id": job_id, "status": "COMPLETED", "utc": _utc_now()})
            self._save()
            return {"job_id": job_id, "action": "EXECUTED", "input_hash": ihash, "result": result}
        except Exception as exc:
            restored = self.rollback(snap)
            self.state["jobs"][job_id]["status"] = "FAILED_ROLLED_BACK"
            self.state["jobs"][job_id]["error"] = str(exc)
            self.state["history"].append({"job_id": job_id, "status": "FAILED_ROLLED_BACK", "utc": _utc_now(), "restored": restored})
            self._save()
            raise

    def safe_delete_owned_job_outputs(self, job_id: str, region_id: str, tile_id: str, dry_run: bool = True) -> dict:
        """Delete ONLY explicitly manifest-tracked outputs for a verified (region_id, tile_id) owner."""
        rec = self.state["jobs"].get(job_id)
        if not rec or rec.get("region_id") != region_id or rec.get("tile_id") != tile_id:
            raise ValueError(f"Ownership mismatch or unknown job_id={job_id} ({region_id}/{tile_id})")
        deleted = []
        for out_str in rec.get("owned_outputs", []):
            p = Path(out_str)
            assert_path_unprotected(p)
            if p.exists():
                if not dry_run:
                    p.unlink()
                deleted.append(out_str)
        return {"job_id": job_id, "dry_run": dry_run, "deleted_count": len(deleted), "files": deleted}


if __name__ == "__main__":
    lk = SharedUnrealLock()
    print(json.dumps(lk.inspect(), indent=2))
