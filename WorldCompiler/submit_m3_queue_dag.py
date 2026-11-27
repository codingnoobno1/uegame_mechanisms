"""Submit fast v4 DAG: CorridorWPOnly (on already-built 100.3 MB Src map with LGS4=1008m Macro-Tile proxies) -> Drive Video v4 -> RHD v5."""
import json
import subprocess
import sys
from pathlib import Path

Q = Path(r"D:\uegame\UnrealJobQueue")
R = Path(r"D:\uegame\amityhorror")
MDIR = R / "Saved" / "TricityCaptures" / "M3_MasterPipeline" / "queue_manifests"
STAGE_PS1 = str(R / "WorldCompiler" / "run_queued_m3_stage.ps1")
SUBMIT = str(Q / "submit_job.py")

# Clean ONLY our own dead/orphaned v3 queue entries (never touch another agent's jobs!)
orphan_run = Q / "running" / "m35_corridor_82a_sukhna_wp_v3.json"
if orphan_run.exists():
    doc = json.loads(orphan_run.read_text(encoding="utf-8"))
    if doc.get("agent_owner") == "antigravity-m3-g1-g2":
        doc["final_state"] = "cancelled"
        doc["final_reason"] = "worker_stopped_on_server_restart_during_lgs2_partition"
        (Q / "cancelled" / "m35_corridor_82a_sukhna_wp_v3.json").write_text(json.dumps(doc, indent=2), encoding="utf-8")
        orphan_run.unlink()
        print("Archived own orphaned running job: m35_corridor_82a_sukhna_wp_v3")

for old_id in ("m35_corridor_drive_video_v3", "m3_g1g2_gameplaylab_rhd_v4"):
    pf = Q / "pending" / f"{old_id}.json"
    if pf.exists():
        doc = json.loads(pf.read_text(encoding="utf-8"))
        if doc.get("agent_owner") == "antigravity-m3-g1-g2":
            pf.unlink()
            print("Removed own pending job:", old_id)

base_wp = json.loads((MDIR / "m35_corridor_82a_sukhna_wp_v1.json").read_text(encoding="utf-8"))
base_drv = json.loads((MDIR / "m35_corridor_drive_video_v1.json").read_text(encoding="utf-8"))
base_gp = json.loads((MDIR / "m3_g1g2_gameplaylab_rhd_v2.json").read_text(encoding="utf-8"))

wp4 = dict(base_wp)
wp4["job_id"] = "m35_corridor_wp_convert_v4"
wp4["priority"] = 78
wp4["dependencies"] = []
wp4["command"] = [
    "powershell", "-NoProfile", "-ExecutionPolicy", "Bypass",
    "-File", STAGE_PS1, "-Stage", "CorridorWPOnly",
]
wp4["required_source_hashes"] = {
    str(R / "WorldCompiler" / "convert_corridor_wp.ps1"): "AUTO",
    str(R / "WorldCompiler" / "verify_wp_grids_ue.py"): "AUTO",
    str(R / "WorldCompiler" / "run_queued_m3_stage.ps1"): "AUTO",
}
wp4["expected_artifacts"] = [
    str(R / "WorldCompiler" / "design" / "RoadArchitecture" / "M3_Delivery" / "data" / "m33_corridor_wp_verification_report.json"),
]

drv4 = dict(base_drv)
drv4["job_id"] = "m35_corridor_drive_video_v4"
drv4["priority"] = 78
drv4["dependencies"] = ["m35_corridor_wp_convert_v4"]
drv4["required_source_hashes"] = {
    str(R / "WorldCompiler" / "run_m35_corridor_drive_and_video.py"): "AUTO",
}

gp5 = dict(base_gp)
gp5["job_id"] = "m3_g1g2_gameplaylab_rhd_v5"
gp5["priority"] = 76
gp5["dependencies"] = ["m35_corridor_drive_video_v4"]
gp5["required_source_hashes"] = {
    str(R / "WorldCompiler" / "setup_gameplay_lab_ue.py"): "AUTO",
    str(R / "WorldCompiler" / "WorldData" / "Vehicles" / "SKM_TricityHeroSedan_RHD.fbx"): "AUTO",
}

for j in (wp4, drv4, gp5):
    mp = MDIR / f"{j['job_id']}.json"
    mp.write_text(json.dumps(j, indent=2) + "\n", encoding="utf-8")
    r = subprocess.run([sys.executable, SUBMIT, "--manifest", str(mp), "--force"], capture_output=True, text=True)
    print(f"=== SUBMIT {j['job_id']} (rc={r.returncode}) ===")
    print(r.stdout)
    if r.returncode != 0:
        print(r.stderr)
        sys.exit(r.returncode)
