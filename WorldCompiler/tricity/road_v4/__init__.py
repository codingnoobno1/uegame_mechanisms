"""Tricity Road Factory V4 (M3.6).

Three independent layers:
  geography  -> segment registry (centrelines from OSM, Z, chainage, lane counts)   : segments.py
  profile    -> cross-section, kerbs, camber, marking rules, collision/LOD policy    : registry/road_profiles_v4.json, section.py
  appearance -> materials + markings + roadside environment                          : markings.py, roadside.py
The compiler (compile_v4.py) sweeps a profile along a geographic centreline in (chainage s, lateral t)
coordinates and writes chunked visual/collision/marking meshes, lane graph and roadside anchors.
"""
from pathlib import Path

ROOT = Path(__file__).resolve().parent
REGISTRY = ROOT / "registry"
FACTORY_VERSION = "road_v4.0.0-m36"
