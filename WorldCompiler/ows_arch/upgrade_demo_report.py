"""Upgrade-demo evidence at package level.
  snapshot <root> <tag>        hash every cooked file -> evidence/cooked_<tag>.json
  patch <root> <tag> <base>    diff vs base, pak the changed+added files with UnrealPak -> paks/patch_<tag>.pak, evidence/patch_<tag>.json
  report <root>                table of versions vs predicted dirty sets (doc 18), noise from the v1 vs v1b re-cook
"""
import hashlib
import json
import os
import subprocess
import sys

UNREALPAK = r"C:\Program Files\Epic Games\UE_5.3\Engine\Binaries\Win64\UnrealPak.exe"
SHORT = "749b7532"
PRED = {  # doc 18 predictions for the building's own packages; brand-new shared kit packages may be ADDED
    "v2": {"kind": "interior-only (furniture)", "must_change": ["L_INT_" + SHORT], "must_not_change": ["SM_OWS_" + SHORT, "SM_INT_" + SHORT, "EOW_Lab"]},
    "v3": {"kind": "exterior-only (override, same contract)", "must_change": ["SM_OWS_" + SHORT], "must_not_change": ["L_INT_" + SHORT, "SM_INT_" + SHORT, "EOW_Lab"]},
    "v4": {"kind": "mission layer", "must_change": ["L_MIS_" + SHORT, "EOW_Lab"], "must_not_change": ["SM_OWS_" + SHORT, "SM_INT_" + SHORT, "L_INT_" + SHORT]},
}
cmd, root = sys.argv[1], sys.argv[2]
EV = os.path.join(root, "evidence")
COOK = os.path.join(root, "Cooked")


def stem(p):
    return os.path.basename(p).split(".")[0]


def load(tag):
    return json.load(open(os.path.join(EV, "cooked_%s.json" % tag), encoding="utf-8"))


if cmd == "snapshot":
    tag = sys.argv[3]
    h = {}
    for dp, _, fn in os.walk(COOK):
        for f in fn:
            p = os.path.join(dp, f)
            rel = os.path.relpath(p, COOK).replace("\\", "/")
            if "/Metadata/" in "/" + rel or rel.endswith((".txt", ".log")):
                continue
            h[rel] = [hashlib.sha256(open(p, "rb").read()).hexdigest(), os.path.getsize(p)]
    json.dump(h, open(os.path.join(EV, "cooked_%s.json" % tag), "w", encoding="utf-8"))
    print("snapshot %s: %d cooked files, %.1f MB" % (tag, len(h), sum(v[1] for v in h.values()) / 1e6))

elif cmd == "patch":
    tag, base = sys.argv[3], sys.argv[4]
    a, b = load(base), load(tag)
    changed = sorted(k for k in b if k in a and a[k][0] != b[k][0])
    added = sorted(k for k in b if k not in a)
    removed = sorted(k for k in a if k not in b)
    resp = os.path.join(EV, "patch_%s.resp.txt" % tag)
    with open(resp, "w", encoding="utf-8") as f:
        for k in changed + added:
            f.write('"%s" "../../../%s"\n' % (os.path.join(COOK, k), k))
    pak = os.path.join(root, "paks", "patch_%s_P.pak" % tag)
    if os.path.exists(pak):
        os.remove(pak)
    size = 0
    if changed or added:
        subprocess.run([UNREALPAK, pak, "-create=" + resp, "-compress", "-compressionformats=Oodle"], capture_output=True, text=True)
        size = os.path.getsize(pak) if os.path.exists(pak) else -1
    json.dump({"tag": tag, "base": base, "changed": changed, "added": added, "removed": removed, "patch_pak": pak, "patch_bytes": size,
               "raw_bytes": sum(b[k][1] for k in changed + added)}, open(os.path.join(EV, "patch_%s.json" % tag), "w"), indent=1)
    print("patch %s vs %s: changed %d, added %d, removed %d, pak %s bytes" % (tag, base, len(changed), len(added), len(removed), format(size, ",")))
    print("   changed:", sorted({stem(k) for k in changed})[:20])
    print("   added  :", sorted({stem(k) for k in added})[:20])

elif cmd == "report":
    noise = set(json.load(open(os.path.join(EV, "patch_v1b.json")))["changed"])
    out, md = {"noise_files_identical_recook": sorted(noise)}, []
    md.append("| version | change | cooked files changed (excl. noise) | added | content patch pak | predicted packages found | must-not-change touched | verdict |")
    md.append("|---|---|---|---|---|---|---|---|")
    for tag in ("v2", "v3", "v4"):
        p = os.path.join(EV, "patch_%s.json" % tag)
        if not os.path.exists(p):
            continue
        r = json.load(open(p))
        real = [k for k in r["changed"] if k not in noise]
        stems = {stem(k) for k in real} | {stem(k) for k in r["added"]}
        pr = PRED[tag]
        hit = lambda s, pool: any(x == s or x.startswith(s + "_") for x in pool)   # noqa: E731  (L_MIS_<id>_v1 matches L_MIS_<id>)
        found = [s for s in pr["must_change"] if hit(s, stems)]
        bad = [s for s in pr["must_not_change"] if hit(s, {stem(k) for k in real})]
        ok = len(found) == len(pr["must_change"]) and not bad
        # content patch = the real changes only (shader-archive noise excluded), paked with the same settings
        resp = os.path.join(EV, "content_patch_%s.resp.txt" % tag)
        with open(resp, "w", encoding="utf-8") as f:
            for k in real + r["added"]:
                f.write('"%s" "../../../%s"\n' % (os.path.join(COOK, k), k))
        cpak = os.path.join(root, "paks", "content_patch_%s_P.pak" % tag)
        if os.path.exists(cpak):
            os.remove(cpak)
        subprocess.run([UNREALPAK, cpak, "-create=" + resp, "-compress", "-compressionformats=Oodle"], capture_output=True, text=True)
        csize = os.path.getsize(cpak) if os.path.exists(cpak) else -1
        out[tag] = dict(r, changed_excluding_noise=real, predicted=pr, found=found, violations=bad, pass_=ok, content_patch_bytes=csize)
        noise_in_patch = sorted(set(r["changed"]) & noise)
        size_note = ("%s bytes (raw patch %s bytes incl. %d noise files)" % (format(csize, ","), format(r["patch_bytes"], ","), len(noise_in_patch))
                     if noise_in_patch else "%s bytes (= raw patch, no noise)" % format(r["patch_bytes"], ","))
        md.append("| %s | %s | %s | %d | %s | %s | %s | %s |" % (
            tag, pr["kind"], ", ".join(sorted({stem(k) + os.path.splitext(k)[1] for k in real})), len(r["added"]), size_note,
            ", ".join(found) or "-", ", ".join(bad) or "none", "PASS" if ok else "FAIL"))
    v1 = load("v1")
    md.append("")
    md.append("Baseline v1 cooked content: %d files, %.1f MB. Identical re-cook noise: %d files (%s)." % (
        len(v1), sum(v[1] for v in v1.values()) / 1e6, len(noise), ", ".join(sorted({stem(k) for k in noise})[:8]) or "none"))
    json.dump(out, open(os.path.join(EV, "upgrade_demo_report.json"), "w"), indent=1)
    open(os.path.join(EV, "upgrade_demo_report.md"), "w").write("\n".join(md))
    print("\n".join(md))
