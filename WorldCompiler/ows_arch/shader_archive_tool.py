"""Read / verify / canonicalize UE 5.3.2 shared shader archives (.ushaderbytecode, GShaderCodeArchiveVersion 2).

Layout (Engine/Source/Runtime/RenderCore: ShaderCodeLibrary.cpp FEditorShaderCodeArchive::SaveToDisk, ShaderCodeArchive.cpp
FSerializedShaderArchive::Serialize/Finalize, ShaderCodeArchive.h structs):
  uint32 version                                   (GShaderCodeArchiveVersion = 2 in 5.3.2)
  TArray<FSHAHash> ShaderMapHashes                 (int32 n, n*20)
  TArray<FSHAHash> ShaderHashes                    (int32 n, n*20)
  TArray<FShaderMapEntry> ShaderMapEntries         (n * u32 ShaderIndicesOffset, NumShaders, FirstPreloadIndex, NumPreloadEntries)
  TArray<FShaderCodeEntry> ShaderEntries           (n * u64 Offset, u32 Size, u32 UncompressedSize, u8 Frequency)
  TArray<FFileCachePreloadEntry> PreloadEntries    (n * i64 Offset, i64 Size)
  TArray<uint32> ShaderIndices
  shader code blobs, in ShaderEntries order (Offset relative to the end of the header)
Sibling ShaderAssetInfo-*.assetinfo.json (AssetInfoVersion 2) maps ShaderMapHash -> assets; the runtime finds shadermaps and shaders
by hash (FSerializedShaderArchive::FindShaderMap/FindShader build hash tables on load), never by index.

Why: UE 5.3 appends shadermaps in the order async shader jobs finish during the cook, so two cooks of identical content write the
same shaders in a different order (verified 2026-11-26: identical shadermap/shader sets and code, only the order differs).
The packaging setting bDeterministicShaderCodeOrder is plumbed into FEditorShaderCodeArchive but never read (UE 5.3.2 source).

`canonicalize` rewrites an archive in a fixed order: shadermaps sorted by hash, each shader placed at its first use while walking
the sorted shadermaps (keeps a shadermap's shaders contiguous for preloading), member order inside a shadermap unchanged, code
blobs copied byte for byte, offsets and preload ranges recomputed exactly like FSerializedShaderArchive::Finalize.
Safety gates (any failure -> the file is left untouched and the command exits non-zero):
  * engine Build.version must be 5.3.2; archive version must be 2; file name must be ShaderArchive-<lib>-<fmt>-<fmt> with a
    supported format (PCD3D_SM5 / PCD3D_SM6 - the formats this project cooks for Windows)
  * strict parse: counts within file size, contiguous offsets, valid indices / preload ranges, unique hashes, every shader referenced
  * format proof per file: re-laying out the archive in its ORIGINAL order must reproduce the original bytes exactly
  * after the rewrite: same shadermap hashes, same shader hashes, identical code bytes/sizes/frequencies per shader, identical ordered
    members per shadermap, preload ranges valid and covering exactly each shadermap's shaders, asset-info references all resolvable,
    rewrite idempotent; Content and Metadata/ShaderLibrarySource copies must match before and after.

usage:
  python shader_archive_tool.py diff A.ushaderbytecode B.ushaderbytecode
  python shader_archive_tool.py verify <file | cooked dir> [...]
  python shader_archive_tool.py canonicalize [--report out.json] <file | cooked dir> [...]
"""
import glob
import hashlib
import json
import os
import re
import struct
import sys

SUPPORTED_ARCHIVE_VERSIONS = {2}
SUPPORTED_FORMATS = {"PCD3D_SM5", "PCD3D_SM6"}
SUPPORTED_ENGINE = (5, 3, 2)
ENGINE_DIR = os.environ.get("OWS_UE_ENGINE", r"C:\Program Files\Epic Games\UE_5.3\Engine")
MAX_PRELOAD_GAP = 1024  # MaxByteGapAllowedInAPreload in FSerializedShaderArchive::Finalize
NAME_RE = re.compile(r"^ShaderArchive-(?P<lib>.+)-(?P<fmt>[A-Za-z0-9_]+)-(?P<plat>[A-Za-z0-9_]+)\.ushaderbytecode$")


class Unsupported(Exception):
    pass


def check_engine():
    bv = os.path.join(ENGINE_DIR, "Build", "Build.version")
    try:
        v = json.load(open(bv))
    except Exception as e:  # noqa: BLE001
        raise Unsupported("cannot read engine version %s: %s" % (bv, e))
    got = (v.get("MajorVersion"), v.get("MinorVersion"), v.get("PatchVersion"))
    if got != SUPPORTED_ENGINE:
        raise Unsupported("engine %s is not the verified %s" % (got, SUPPORTED_ENGINE))
    return "%d.%d.%d CL %s" % (got + (v.get("Changelist"),))


def name_info(path):
    m = NAME_RE.match(os.path.basename(path))
    if not m:
        raise Unsupported("unexpected archive file name: " + os.path.basename(path))
    if m["fmt"] not in SUPPORTED_FORMATS or m["plat"] != m["fmt"]:
        raise Unsupported("unsupported shader format/platform %s-%s" % (m["fmt"], m["plat"]))
    return m["lib"], m["fmt"]


class Archive:
    def __init__(self, path=None, data=None):
        self.path = path
        if data is None:
            with open(path, "rb") as f:
                data = f.read()
        self.data = d = data
        p = 0

        def take(fmt, n=1):
            nonlocal p
            size = struct.calcsize(fmt) * n
            if p + size > len(d):
                raise Unsupported("truncated archive (need %d bytes at %d, size %d)" % (size, p, len(d)))
            v = [struct.unpack_from(fmt, d, p + struct.calcsize(fmt) * i) for i in range(n)]
            p += size
            return v

        def count(elem):
            n = take("<i")[0][0]
            if n < 0 or p + n * elem > len(d):
                raise Unsupported("bad array count %d at %d" % (n, p))
            return n

        self.version = take("<I")[0][0]
        if self.version not in SUPPORTED_ARCHIVE_VERSIONS:
            raise Unsupported("archive version %d not supported (verified: %s)" % (self.version, sorted(SUPPORTED_ARCHIVE_VERSIONS)))
        n = count(20); self.sm_hashes = [d[p + 20 * i:p + 20 * i + 20] for i in range(n)]; p += 20 * n
        n = count(20); self.sh_hashes = [d[p + 20 * i:p + 20 * i + 20] for i in range(n)]; p += 20 * n
        n = count(16); self.sm_entries = [e for e in take("<4I", n)]
        n = count(17); self.sh_entries = [e for e in take("<QIIB", n)]
        n = count(16); self.preload = [e for e in take("<qq", n)]
        n = count(4); self.indices = [e[0] for e in take("<I", n)]
        self.header_end = p
        self._validate()
        self.code = [d[p + off:p + off + size] for off, size, _u, _f in self.sh_entries]

    def _validate(self):
        ns, nm = len(self.sh_hashes), len(self.sm_hashes)
        if ns != len(self.sh_entries) or nm != len(self.sm_entries):
            raise Unsupported("hash/entry count mismatch")
        if len(set(self.sh_hashes)) != ns or len(set(self.sm_hashes)) != nm:
            raise Unsupported("duplicate hashes")
        off = 0
        for o, s, _u, f in self.sh_entries:
            if o != off or s == 0:
                raise Unsupported("shader code entries are not contiguous/non-empty")
            off += s
        if self.header_end + off != len(self.data):
            raise Unsupported("code section size mismatch (%d trailing bytes)" % (len(self.data) - self.header_end - off))
        used = set()
        for io, num, fp, npre in self.sm_entries:
            if num == 0 or io + num > len(self.indices) or npre == 0 or fp + npre > len(self.preload):
                raise Unsupported("shadermap entry out of range")
            for k in range(num):
                if self.indices[io + k] >= ns:
                    raise Unsupported("shader index out of range")
                used.add(self.indices[io + k])
        if len(used) != ns:
            raise Unsupported("%d shaders not referenced by any shadermap" % (ns - len(used)))

    def shadermaps(self):
        out = {}
        for h, (off, num, _fp, _np) in zip(self.sm_hashes, self.sm_entries):
            out[h] = [self.sh_hashes[self.indices[off + i]] for i in range(num)]
        return out

    def shaders(self):
        """shader hash -> (code bytes, size, uncompressed size, frequency)."""
        return {h: (c, e[1], e[2], e[3]) for h, c, e in zip(self.sh_hashes, self.code, self.sh_entries)}

    def preload_ok(self):
        """Every shadermap's preload ranges: sorted, aligned to its shaders, cover exactly them, gaps > MAX_PRELOAD_GAP."""
        for io, num, fp, npre in self.sm_entries:
            ranges = sorted((self.sh_entries[self.indices[io + k]][0], self.sh_entries[self.indices[io + k]][1]) for k in range(num))
            pre = self.preload[fp:fp + npre]
            covered, ri = [], 0
            for i, (po, ps) in enumerate(pre):
                if i and po - (pre[i - 1][0] + pre[i - 1][1]) <= MAX_PRELOAD_GAP:
                    return False
                end = po + ps
                if ri >= len(ranges) or ranges[ri][0] != po:
                    return False
                while ri < len(ranges) and ranges[ri][0] + ranges[ri][1] <= end:
                    covered.append(ranges[ri]); ri += 1
                if covered[-1][0] + covered[-1][1] != end:
                    return False
            if ri != len(ranges):
                return False
        return True


def layout_bytes(a, keep_order=False):
    """keep_order=True re-lays out the archive in its existing order (format proof: must equal the original bytes)."""
    sm_order = list(range(len(a.sm_hashes))) if keep_order else sorted(range(len(a.sm_hashes)), key=lambda i: a.sm_hashes[i])
    new_of_old, sh_order = {}, []
    for smi in sm_order:
        off, num = a.sm_entries[smi][0], a.sm_entries[smi][1]
        for k in range(num):
            old = a.indices[off + k]
            if old not in new_of_old:
                new_of_old[old] = len(sh_order)
                sh_order.append(old)
    sh_entries, offset = [], 0
    for old in sh_order:
        _o, size, usize, freq = a.sh_entries[old]
        sh_entries.append((offset, size, usize, freq))
        offset += size
    indices, sm_entries, preload = [], [], []
    for smi in sm_order:
        off, num = a.sm_entries[smi][0], a.sm_entries[smi][1]
        members = [new_of_old[a.indices[off + k]] for k in range(num)]
        first_idx = len(indices)
        indices.extend(members)
        ranges = sorted((sh_entries[m][0], sh_entries[m][1]) for m in members)
        first_pre, cur_o, cur_s = len(preload), ranges[0][0], ranges[0][1]
        for o, s in ranges[1:]:
            if o - cur_o - cur_s > MAX_PRELOAD_GAP:
                preload.append((cur_o, cur_s))
                cur_o, cur_s = o, s
            else:
                cur_s = o + s - cur_o
        preload.append((cur_o, cur_s))
        sm_entries.append((first_idx, num, first_pre, len(preload) - first_pre))
    out = [struct.pack("<I", a.version)]
    out.append(struct.pack("<i", len(sm_order)) + b"".join(a.sm_hashes[i] for i in sm_order))
    out.append(struct.pack("<i", len(sh_order)) + b"".join(a.sh_hashes[i] for i in sh_order))
    out.append(struct.pack("<i", len(sm_entries)) + b"".join(struct.pack("<4I", *e) for e in sm_entries))
    out.append(struct.pack("<i", len(sh_entries)) + b"".join(struct.pack("<QIIB", *e) for e in sh_entries))
    out.append(struct.pack("<i", len(preload)) + b"".join(struct.pack("<qq", *e) for e in preload))
    out.append(struct.pack("<i", len(indices)) + struct.pack("<%dI" % len(indices), *indices))
    out.extend(a.code[i] for i in sh_order)
    return b"".join(out)


def canonical_bytes(a, keep_order=False):  # backwards-compatible name
    return layout_bytes(a, keep_order)


def asset_info(path):
    lib, fmt = name_info(path)
    p = os.path.join(os.path.dirname(path), "ShaderAssetInfo-%s-%s-%s.assetinfo.json" % (lib, fmt, fmt))
    if not os.path.exists(p):
        return None, p
    j = json.load(open(p, encoding="utf-8-sig"))
    if j.get("AssetInfoVersion") != 2:
        raise Unsupported("asset info version %s not supported: %s" % (j.get("AssetInfoVersion"), p))
    return {bytes.fromhex(e["ShaderMapHash"]) for e in j["ShaderCodeToAssets"]}, p


def verify_archive(path, a=None):
    """Structural + format-proof checks on one archive. Returns a dict of facts; raises Unsupported on failure."""
    lib, fmt = name_info(path)
    a = a or Archive(path)
    if layout_bytes(a, keep_order=True) != a.data:
        raise Unsupported("format proof failed: re-layout in original order does not reproduce the file")
    if not a.preload_ok():
        raise Unsupported("preload entries do not cover shadermaps exactly")
    refs, ref_path = asset_info(path)
    missing = sorted(h.hex() for h in (refs or set()) - set(a.sm_hashes))
    if missing:
        raise Unsupported("%d asset-info shadermap hashes missing from archive (%s)" % (len(missing), ref_path))
    return {"library": lib, "format": fmt, "version": a.version, "shadermaps": len(a.sm_hashes), "shaders": len(a.sh_hashes),
            "preload_entries": len(a.preload), "indices": len(a.indices), "bytes": len(a.data),
            "sha256": hashlib.sha256(a.data).hexdigest(), "assetinfo_refs": None if refs is None else len(refs)}


def compare_preserved(a, b):
    """All content the runtime can observe must be preserved; returns list of failures."""
    bad = []
    if set(a.sm_hashes) != set(b.sm_hashes): bad.append("shadermap hash set")
    if set(a.sh_hashes) != set(b.sh_hashes): bad.append("shader hash set")
    if a.shaders() != b.shaders(): bad.append("shader code/size/frequency")
    if a.shadermaps() != b.shadermaps(): bad.append("shadermap members/order")
    if len(a.indices) != len(b.indices): bad.append("index count")
    if not b.preload_ok(): bad.append("preload coverage")
    if a.version != b.version: bad.append("version")
    return bad


def canonicalize_file(path):
    """Returns a report dict. Raises Unsupported (file untouched) on any failed gate."""
    a = Archive(path)
    before = verify_archive(path, a)
    data = layout_bytes(a)
    rep = {"file": path, "before": before}
    if data == a.data:
        rep.update(action="unchanged", after=before)
        return rep
    b = Archive(data=data)
    bad = compare_preserved(a, b)
    if layout_bytes(b) != data: bad.append("not idempotent")
    if layout_bytes(b, keep_order=True) != data: bad.append("output fails format proof")
    if bad:
        raise Unsupported("rewrite would not preserve: " + ", ".join(bad))
    tmp = path + ".canon.tmp"
    with open(tmp, "wb") as f:
        f.write(data)
    if open(tmp, "rb").read() != data:
        os.remove(tmp)
        raise Unsupported("write verification failed")
    os.replace(tmp, path)
    rep.update(action="rewritten", after=verify_archive(path), preserved=["shadermap hashes", "shader hashes", "code bytes",
               "sizes/frequencies", "shadermap member order", "preload coverage", "asset-info references", "index count"])
    return rep


def archives_under(root):
    if os.path.isfile(root):
        return [root]
    return sorted(glob.glob(os.path.join(root, "**", "ShaderArchive-*.ushaderbytecode"), recursive=True))


def metadata_pairs(files):
    """Content copy <-> Metadata/ShaderLibrarySource copy of the same archive (cook writes both)."""
    by_name = {}
    for f in files:
        by_name.setdefault(os.path.basename(f), []).append(f)
    return [v for v in by_name.values() if len(v) > 1]


def diff(a_path, b_path):
    a, b = Archive(a_path), Archive(b_path)
    print("A", a_path, "shadermaps", len(a.sm_hashes), "shaders", len(a.sh_hashes), "bytes", len(a.data))
    print("B", b_path, "shadermaps", len(b.sm_hashes), "shaders", len(b.sh_hashes), "bytes", len(b.data))
    bad = compare_preserved(a, b)
    print("content identical (order ignored):", not bad, bad or "")
    print("byte identical:", a.data == b.data, " shadermap order identical:", a.sm_hashes == b.sm_hashes)


def main(argv):
    if len(argv) >= 3 and argv[0] == "diff":
        return diff(argv[1], argv[2]) or 0
    if argv and argv[0] in ("verify", "canonicalize"):
        cmd, args, report = argv[0], argv[1:], None
        if len(args) >= 2 and args[0] == "--report":
            report, args = args[1], args[2:]
        try:
            engine = check_engine()
        except Unsupported as e:
            print("REFUSED:", e); return 6
        files = [f for r in args for f in archives_under(r)]
        if not files:
            print("no ShaderArchive-*.ushaderbytecode found"); return 2
        for group in metadata_pairs(files):
            if len({open(f, "rb").read() for f in group}) != 1:
                print("REFUSED: Content and Metadata copies differ:", group); return 3
        out, rc = {"engine": engine, "command": cmd, "files": []}, 0
        for f in files:
            try:
                r = canonicalize_file(f) if cmd == "canonicalize" else {"file": f, "action": "verified", "before": verify_archive(f)}
            except Unsupported as e:
                r, rc = {"file": f, "action": "REFUSED", "reason": str(e)}, 4
            out["files"].append(r)
            print(r["action"], (r.get("after") or r.get("before") or {}).get("sha256", "")[:16], r.get("reason", ""), f)
        if cmd == "canonicalize" and rc == 0:
            for group in metadata_pairs(files):
                if len({open(f, "rb").read() for f in group}) != 1:
                    print("ERROR: copies differ after canonicalize:", group); rc = 5
        if report:
            json.dump(out, open(report, "w"), indent=1)
        return rc
    print(__doc__)
    return 1


if __name__ == "__main__":
    sys.exit(main(sys.argv[1:]))
