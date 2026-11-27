"""Shared, zero-dependency TerrainElevationProvider (pure Python stdlib).

Runs identically in desktop Python 3.9+, WorldCompiler/.venv, and Unreal's
embedded Python 3.9.7. Reads compiled `elevation_grid.f32` + `terrain_manifest.json`
(and optional 8-bit `weightmaps/*.r8`) to provide exact elevation, normal, slope,
and surface weight queries matching UE 5.3.2's Landscape quad triangulation.

Coordinate convention:
  - Local ENU metres: x = East, y = North, z = Up (relative to origin_elev_m).
  - Grid pixel (col, row):
      col = 0 .. W-1  ->  x = x_min + col * d   (West -> East)
      row = 0 .. H-1  ->  y = y_max - row * d   (North -> South, matching UE +Y = South)
  - UE 5.3 Landscape 16-bit heightmap quantization:
      z_m(h) = (h - 32768) * (z_scale / 12800.0)
"""
import array
import json
import math
from pathlib import Path

VALID_SUBSECTION_QUADS = (7, 15, 31, 63, 127, 255)
VALID_SECTIONS_PER_COMPONENT = (1, 2)
DEFAULT_Z_SCALE = 200.0
ORIGIN_ELEV_EGM2008_M = 299.593


def is_valid_ue_landscape_size(verts, subsection_quads=63, sections_per_component=2):
    """Return True iff `verts` is a valid UE 5.3 Landscape vertex count per axis."""
    if subsection_quads not in VALID_SUBSECTION_QUADS:
        return False
    if sections_per_component not in VALID_SECTIONS_PER_COMPONENT:
        return False
    comp_quads = subsection_quads * sections_per_component
    return verts > comp_quads and (verts - 1) % comp_quads == 0


def meters_to_u16(z_m, z_scale=DEFAULT_Z_SCALE):
    """Convert local metres relative to Landscape Z=0 into UE uint16 [0..65535]."""
    val = int(round(32768.0 + float(z_m) * (12800.0 / float(z_scale))))
    if val < 0:
        return 0
    if val > 65535:
        return 65535
    return val


def u16_to_meters(h_u16, z_scale=DEFAULT_Z_SCALE):
    """Convert UE uint16 [0..65535] back to local metres."""
    return (int(h_u16) - 32768) * (float(z_scale) / 12800.0)


class TerrainElevationProvider:
    """Exact elevation, normal, slope, and weightmap sampler over a compiled heightfield."""

    def __init__(self, width, height, x_min, y_max, spacing_m, heights_f32,
                 z_scale=DEFAULT_Z_SCALE, weightmaps=None, origin_elev_m=ORIGIN_ELEV_EGM2008_M):
        self.width = int(width)
        self.height = int(height)
        self.x_min = float(x_min)
        self.y_max = float(y_max)
        self.spacing_m = float(spacing_m)
        self.x_max = self.x_min + (self.width - 1) * self.spacing_m
        self.y_min = self.y_max - (self.height - 1) * self.spacing_m
        self.z_scale = float(z_scale)
        self.origin_elev_m = float(origin_elev_m)
        if len(heights_f32) != self.width * self.height:
            raise ValueError(f"Expected {self.width * self.height} floats, got {len(heights_f32)}")
        self._h = heights_f32
        self._weights = weightmaps or {}

    @classmethod
    def from_dir(cls, terrain_dir, load_weights=True):
        d = Path(terrain_dir)
        man = json.loads((d / "terrain_manifest.json").read_text(encoding="utf-8"))
        ls = man["landscape"]
        b = man["bounds_local_m"]
        w, h = ls["vertices_x"], ls["vertices_y"]
        arr = array.array("f")
        arr.frombytes((d / man["files"]["elevation_grid_f32"]).read_bytes())
        weights = {}
        if load_weights:
            for lname, info in man["files"].get("weightmaps", {}).items():
                wp = d / info["file"]
                if wp.exists():
                    weights[lname] = wp.read_bytes()
        oe = man["vertical_datum"].get("origin_elev_m")
        return cls(
            width=w,
            height=h,
            x_min=b["x_min"],
            y_max=b["y_max"],
            spacing_m=ls["quad_spacing_m"],
            heights_f32=arr,
            z_scale=ls["scale_cm"][2],
            weightmaps=weights,
            origin_elev_m=ORIGIN_ELEV_EGM2008_M if oe is None else oe,
        )

    @classmethod
    def from_numpy(cls, arr_2d, x_min, y_max, spacing_m=1.0, z_scale=DEFAULT_Z_SCALE,
                   weightmaps_u8=None, origin_elev_m=ORIGIN_ELEV_EGM2008_M):
        h, w = arr_2d.shape
        flat = array.array("f")
        flat.frombytes(arr_2d.astype("<f4", copy=False).tobytes())
        wm = {}
        if weightmaps_u8:
            for k, v in weightmaps_u8.items():
                wm[k] = v.astype("u1", copy=False).tobytes()
        return cls(w, h, x_min, y_max, spacing_m, flat, z_scale=z_scale,
                   weightmaps=wm, origin_elev_m=origin_elev_m)

    def is_in_bounds(self, x_m, y_m):
        return self.x_min <= x_m <= self.x_max and self.y_min <= y_m <= self.y_max

    def _cell(self, x_m, y_m):
        """Map local ENU (x, y) to clamped fractional grid (c0, r0, fx, fy)."""
        cf = (x_m - self.x_min) / self.spacing_m
        rf = (self.y_max - y_m) / self.spacing_m
        if cf <= 0.0:
            c0, fx = 0, 0.0
        elif cf >= self.width - 1:
            c0, fx = self.width - 2, 1.0
        else:
            c0 = int(math.floor(cf))
            fx = cf - c0
        if rf <= 0.0:
            r0, fy = 0, 0.0
        elif rf >= self.height - 1:
            r0, fy = self.height - 2, 1.0
        else:
            r0 = int(math.floor(rf))
            fy = rf - r0
        return c0, r0, fx, fy

    def _at(self, c, r):
        return self._h[r * self.width + c]

    def height_m(self, x_m, y_m):
        """Exact barycentric interpolation matching UE Landscape (0,0)->(1,1) diagonal split."""
        c0, r0, fx, fy = self._cell(x_m, y_m)
        z00 = self._at(c0, r0)
        z10 = self._at(c0 + 1, r0)
        z01 = self._at(c0, r0 + 1)
        z11 = self._at(c0 + 1, r0 + 1)
        # UE Landscape splits quad along (0,0)->(1,1):
        # Upper-right triangle (fx >= fy): vertices (0,0), (1,0), (1,1)
        # Lower-left triangle  (fx <  fy): vertices (0,0), (1,1), (0,1)
        if fx >= fy:
            return z00 + fx * (z10 - z00) + fy * (z11 - z10)
        return z00 + fx * (z11 - z01) + fy * (z01 - z00)

    def quantized_height_m(self, x_m, y_m):
        """Exact height matching UE 5.3 quantized uint16 collision mesh."""
        c0, r0, fx, fy = self._cell(x_m, y_m)
        zs = self.z_scale
        z00 = u16_to_meters(meters_to_u16(self._at(c0, r0), zs), zs)
        z10 = u16_to_meters(meters_to_u16(self._at(c0 + 1, r0), zs), zs)
        z01 = u16_to_meters(meters_to_u16(self._at(c0, r0 + 1), zs), zs)
        z11 = u16_to_meters(meters_to_u16(self._at(c0 + 1, r0 + 1), zs), zs)
        if fx >= fy:
            return z00 + fx * (z10 - z00) + fy * (z11 - z10)
        return z00 + fx * (z11 - z01) + fy * (z01 - z00)

    def normal(self, x_m, y_m):
        """Unit surface normal (nx East, ny North, nz Up) matching UE quad triangle."""
        c0, r0, fx, fy = self._cell(x_m, y_m)
        d = self.spacing_m
        z00 = self._at(c0, r0)
        z10 = self._at(c0 + 1, r0)
        z01 = self._at(c0, r0 + 1)
        z11 = self._at(c0 + 1, r0 + 1)
        if fx >= fy:
            dz_dx = (z10 - z00) / d
            dz_dy = -(z11 - z10) / d   # +row is South (-y)
        else:
            dz_dx = (z11 - z01) / d
            dz_dy = -(z01 - z00) / d
        inv = 1.0 / math.sqrt(dz_dx * dz_dx + dz_dy * dz_dy + 1.0)
        return (-dz_dx * inv, -dz_dy * inv, inv)

    def slope_deg(self, x_m, y_m):
        """Surface slope angle in degrees [0..90]."""
        _, _, nz = self.normal(x_m, y_m)
        return math.degrees(math.acos(max(-1.0, min(1.0, nz))))

    def layer_weights(self, x_m, y_m):
        """Return dict[layer_name -> float in 0..1] at nearest landscape vertex."""
        if not self._weights:
            return {}
        col = int(round((x_m - self.x_min) / self.spacing_m))
        row = int(round((self.y_max - y_m) / self.spacing_m))
        col = max(0, min(self.width - 1, col))
        row = max(0, min(self.height - 1, row))
        idx = row * self.width + col
        return {name: buf[idx] / 255.0 for name, buf in self._weights.items()}
