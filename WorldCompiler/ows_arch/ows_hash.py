"""Spec hash shared by the offline batch inventory and the Unreal batch builder (pure Python).

An asset is up to date when its spec hash matches the manifest: building spec record + geometry code (arch_kit, arch_far,
pg_geom) + facade atlas + material-mapping version. Changes to map placement code do NOT invalidate building meshes."""
import hashlib
import json
import os

HERE = os.path.dirname(os.path.abspath(__file__))
WC = os.path.dirname(HERE)
CODE_VERSION = "ows-batch-v2"
MATERIAL_MAP_VERSION = "mi-map-v1"      # bump when slot -> material instance mapping changes in build_phase3a_ue.py
_FILES = [os.path.join(HERE, "arch_kit.py"), os.path.join(HERE, "arch_far.py"), os.path.join(WC, "pg_factory", "pg_geom.py"),
          os.path.join(WC, "design", "OpenWorldStreaming", "phase3a", "OWS_FacadeAtlas.png")]


def code_fingerprint():
    h = hashlib.sha256()
    for f in _FILES:
        h.update(open(f, "rb").read())
    return h.hexdigest()


def spec_hash(rec, kind, fp=None):
    h = hashlib.sha256()
    h.update((CODE_VERSION + MATERIAL_MAP_VERSION + kind).encode())
    h.update((fp or code_fingerprint()).encode())
    h.update(json.dumps(rec, sort_keys=True).encode())
    return h.hexdigest()
