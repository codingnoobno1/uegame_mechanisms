"""Release evidence helpers for the split Shipping pipeline (doc 19).

  snapshot <dir> <out.json>            sha256 + size of every file under <dir> (paths relative, forward slashes)
  diff <a.json> <b.json> [out.json]    changed / added / removed files between two snapshots, with sizes
"""
import hashlib
import json
import os
import sys


def snapshot(root, out):
    files = {}
    for d, _dirs, names in os.walk(root):
        for n in names:
            p = os.path.join(d, n)
            h = hashlib.sha256()
            with open(p, "rb") as f:
                for chunk in iter(lambda: f.read(1 << 22), b""):
                    h.update(chunk)
            files[os.path.relpath(p, root).replace("\\", "/")] = [h.hexdigest(), os.path.getsize(p)]
    json.dump({"root": root, "files": files}, open(out, "w"), indent=0)
    print("snapshot %s: %d files, %.1f MB" % (root, len(files), sum(v[1] for v in files.values()) / 1e6))


def diff(a_path, b_path, out=None):
    a, b = json.load(open(a_path))["files"], json.load(open(b_path))["files"]
    changed = sorted(k for k in a.keys() & b.keys() if a[k][0] != b[k][0])
    added, removed = sorted(b.keys() - a.keys()), sorted(a.keys() - b.keys())
    r = {"a": a_path, "b": b_path, "changed": changed, "added": added, "removed": removed,
         "changed_bytes_b": sum(b[k][1] for k in changed), "added_bytes": sum(b[k][1] for k in added), "files_a": len(a), "files_b": len(b)}
    if out:
        json.dump(r, open(out, "w"), indent=1)
    print("changed %d, added %d, removed %d (of %d files)" % (len(changed), len(added), len(removed), len(b)))
    for k in (changed + added)[:40]:
        print("  %s %s" % ("+" if k in added else "~", k))
    for k in removed[:20]:
        print("  - " + k)
    return r


if __name__ == "__main__":
    if len(sys.argv) >= 4 and sys.argv[1] == "snapshot":
        snapshot(sys.argv[2], sys.argv[3])
    elif len(sys.argv) >= 4 and sys.argv[1] == "diff":
        diff(sys.argv[2], sys.argv[3], sys.argv[4] if len(sys.argv) > 4 else None)
    else:
        print(__doc__)
