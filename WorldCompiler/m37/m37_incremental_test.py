"""M3.7 incremental-regeneration test (offline).
    python -I m37/m37_incremental_test.py <config>
For each scenario: copy the profiles, apply ONE edit, regenerate every stage into a scratch work dir (context is copied), then compare
every output hash with the baseline (unmodified profiles, same scratch method). Reports which outputs changed. Expected:
  grass edit         -> only that archetype's entries in the affected vegetation cells
  hedge edit         -> hedge.json only
  terrain-material   -> landscape material layer parameters only (no heightmap/weightmap/vegetation change)
  weight-rule edit   -> weightmaps (+ vegetation colour variants / on-layer archetypes that read them), heightmap unchanged
Nothing is written to the real WorldData/M37/<config> outputs.
"""
import copy
import hashlib
import json
import os
import shutil
import subprocess
import sys
import tempfile
from pathlib import Path

HERE = Path(__file__).resolve().parent
WC = HERE.parent
PY = sys.executable
PROF = HERE / "profiles"


def run_all(cfg, profdir, wd):
    env = dict(os.environ, M37_PROFILE_DIR=str(profdir), M37_WORKDIR=str(wd))
    for script, arg in (("m37_world.py", "terrain"), ("m37_vegetation.py", None), ("m37_buildings.py", None)):
        cmd = [PY, "-I", str(HERE / script), cfg] + ([arg] if arg else [])
        subprocess.run(cmd, env=env, check=True, capture_output=True)


def snapshot(wd):
    out = {}
    t = json.loads((wd / "terrain/terrain_manifest.json").read_text(encoding="utf-8"))
    for f, h in t["outputs_sha"].items():
        out["terrain/" + f] = h
    v = json.loads((wd / "vegetation/vegetation_index.json").read_text(encoding="utf-8"))
    for cid, c in v["cells"].items():
        for a, h in c["per_archetype_sha"].items():
            out["veg/%s/%s" % (cid, a)] = h
    out["veg/hedge.json"] = v["hedge_sha"]
    b = json.loads((wd / "buildings/buildings_index.json").read_text(encoding="utf-8"))
    for cid, c in b["chunks"].items():
        out["bld/" + cid] = c["sha"]
    lp = json.loads((wd.parent / "_prof_copy_marker").read_text()) if False else None
    return out


def landscape_material_params(profdir):
    p = json.loads((profdir / "landscape_profile_m37_v1.json").read_text(encoding="utf-8"))
    return hashlib.sha256(json.dumps(p["material_layers"], sort_keys=True).encode()).hexdigest()


def main(cfg):
    real_wd = WC / json.loads((PROF / "build_configs_m37.json").read_text(encoding="utf-8"))["configs"][cfg]["workdir"]
    tmp = Path(tempfile.mkdtemp(prefix="m37_incr_"))

    def prep(name, edit):
        pd = tmp / ("prof_" + name); shutil.copytree(PROF, pd)
        wd = tmp / ("wd_" + name); wd.mkdir()
        shutil.copytree(real_wd / "context", wd / "context")
        if edit:
            edit(pd)
        return pd, wd

    def jedit(fn, mut):
        def f(pd):
            d = json.loads((pd / fn).read_text(encoding="utf-8")); mut(d); (pd / fn).write_text(json.dumps(d, indent=1), encoding="utf-8")
        return f

    def grass(d):
        next(a for a in d["archetypes"] if a["id"] == "GR_MAINTAINED")["density_per_m2"] = 2.9

    def hedge(d):
        d["median"]["hedge"]["shell_spacing_m"] = 0.5

    def matlayer(d):
        d["material_layers"][0]["tile_near_m"] = 3.5

    def weights(d):
        d["weight_rules"]["verge_mix"] = {"GrassGreen": 0.6, "GrassDry": 0.3, "RoadsideDust": 0.1}
    scen = {"baseline": None, "grass_density_edit": jedit("vegetation_profile_m37_v1.json", grass), "hedge_edit": jedit("vegetation_profile_m37_v1.json", hedge),
            "terrain_material_edit": jedit("landscape_profile_m37_v1.json", matlayer), "weight_rule_edit": jedit("landscape_profile_m37_v1.json", weights)}
    snaps, mats = {}, {}
    for name, ed in scen.items():
        pd, wd = prep(name, ed)
        run_all(cfg, pd, wd)
        snaps[name] = snapshot(wd); mats[name] = landscape_material_params(pd)
        print("ran", name)
    base = snaps["baseline"]
    rep = {"config": cfg, "outputs_total": len(base), "scenarios": {}}
    for name in scen:
        if name == "baseline":
            continue
        s = snaps[name]
        keys = set(base) | set(s)
        changed = sorted(k for k in keys if base.get(k) != s.get(k))
        kinds = {}
        for k in changed:
            parts = k.split("/")
            kind = parts[0] + ("/" + parts[-1] if parts[0] == "veg" else ("/" + parts[1] if parts[0] == "terrain" else ""))
            kinds[kind] = kinds.get(kind, 0) + 1
        rep["scenarios"][name] = {"changed_outputs": len(changed), "unchanged_outputs": len(keys) - len(changed), "changed_by_kind": kinds,
                                  "landscape_material_params_changed": mats[name] != mats["baseline"]}
        print(name, rep["scenarios"][name])
    (HERE / "data").mkdir(exist_ok=True)
    (HERE / "data" / ("M37_INCREMENTAL_TEST_%s.json" % cfg.upper())).write_text(json.dumps(rep, indent=1), encoding="utf-8")
    shutil.rmtree(tmp, ignore_errors=True)


if __name__ == "__main__":
    main(sys.argv[1])
