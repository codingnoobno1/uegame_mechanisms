"""Shared Tricity coordinate system (project_coordinates).

WGS84 lat/lon  ->  UTM zone 43N (EPSG:32643) metres  ->  local metres from the
single world origin  ->  Unreal centimetres.

Pure Python (no pyproj) so it runs both in desktop Python 3.9+ and inside
Unreal's embedded Python 3.9. Uses the Krueger series (to n^3), which is
accurate to well under a millimetre inside a UTM zone.

Axis conventions
  local metres : x = East, y = North, z = Up  (right-handed ENU)
  Unreal (uu)  : X = East, Y = South, Z = Up  (left-handed, 1 m = 100 uu)
                 i.e. X = x*100, Y = -y*100, Z = z*100

Every city, sector and landmark goes through the SAME origin, so Chandigarh,
Mohali and Panchkula line up without per-city re-centring.
"""
import json
import math
from pathlib import Path

# WGS84
_A = 6378137.0
_F = 1 / 298.257223563
_K0 = 0.9996
_E0 = 500000.0          # false easting
UTM_ZONE = 43
_LON0 = math.radians(UTM_ZONE * 6 - 183)   # 75 E

_N = _F / (2 - _F)
_AA = _A / (1 + _N) * (1 + _N ** 2 / 4 + _N ** 4 / 64)
# Krueger / Karney (2011) series to n^4
_ALPHA = (_N / 2 - 2 * _N ** 2 / 3 + 5 * _N ** 3 / 16 + 41 * _N ** 4 / 180,
          13 * _N ** 2 / 48 - 3 * _N ** 3 / 5 + 557 * _N ** 4 / 1440,
          61 * _N ** 3 / 240 - 103 * _N ** 4 / 140,
          49561 * _N ** 4 / 161280)
_BETA = (_N / 2 - 2 * _N ** 2 / 3 + 37 * _N ** 3 / 96 - _N ** 4 / 360,
         _N ** 2 / 48 + _N ** 3 / 15 - 437 * _N ** 4 / 1440,
         17 * _N ** 3 / 480 - 37 * _N ** 4 / 840,
         4397 * _N ** 4 / 161280)
_E2N = 2 * math.sqrt(_N) / (1 + _N)   # first eccentricity e


def _conformal_lat(phi):
    s = math.sin(phi)
    return math.atan(math.sinh(math.atanh(s) - _E2N * math.atanh(_E2N * s)))


def lonlat_to_utm(lon, lat):
    """WGS84 degrees -> (easting, northing) metres in UTM 43N."""
    phi = math.radians(lat)
    lam = math.radians(lon) - _LON0
    s = math.sin(phi)
    t = math.sinh(math.atanh(s) - _E2N * math.atanh(_E2N * s))
    xi_p = math.atan2(t, math.cos(lam))
    eta_p = math.atanh(math.sin(lam) / math.sqrt(1 + t * t))
    xi, eta = xi_p, eta_p
    for j, a in enumerate(_ALPHA, start=1):
        xi += a * math.sin(2 * j * xi_p) * math.cosh(2 * j * eta_p)
        eta += a * math.cos(2 * j * xi_p) * math.sinh(2 * j * eta_p)
    return _E0 + _K0 * _AA * eta, _K0 * _AA * xi


def utm_to_lonlat(easting, northing):
    """UTM 43N metres -> WGS84 (lon, lat) degrees."""
    xi = northing / (_K0 * _AA)
    eta = (easting - _E0) / (_K0 * _AA)
    xi_p, eta_p = xi, eta
    for j, b in enumerate(_BETA, start=1):
        xi_p -= b * math.sin(2 * j * xi) * math.cosh(2 * j * eta)
        eta_p -= b * math.cos(2 * j * xi) * math.sinh(2 * j * eta)
    chi = math.asin(math.sin(xi_p) / math.cosh(eta_p))
    # Solve conformal_lat(phi) == chi exactly; d(chi)/d(phi) ~ 1 - e^2, so
    # this fixed-point iteration gains ~2 digits per step.
    phi = chi
    for _ in range(12):
        step = chi - _conformal_lat(phi)
        phi += step
        if abs(step) < 1e-15:
            break
    lam = math.atan2(math.sinh(eta_p), math.cos(xi_p))
    return math.degrees(lam + _LON0), math.degrees(phi)


class WorldFrame:
    """The one shared Tricity origin. Build it from config, never per city."""

    def __init__(self, origin_lat, origin_lon, origin_elev_m=0.0):
        self.origin_lat = origin_lat
        self.origin_lon = origin_lon
        self.origin_elev_m = origin_elev_m
        self.e0, self.n0 = lonlat_to_utm(origin_lon, origin_lat)

    @classmethod
    def from_config(cls, path):
        cfg = json.loads(Path(path).read_text(encoding="utf-8"))
        o = cfg["world_origin"]
        return cls(o["lat"], o["lon"], o.get("elevation_m", 0.0))

    # geographic <-> local metres (ENU)
    def to_local(self, lon, lat, elev_m=None):
        e, n = lonlat_to_utm(lon, lat)
        z = 0.0 if elev_m is None else elev_m - self.origin_elev_m
        return e - self.e0, n - self.n0, z

    def to_geo(self, x, y, z=0.0):
        lon, lat = utm_to_lonlat(x + self.e0, y + self.n0)
        return lon, lat, z + self.origin_elev_m

    # local metres <-> Unreal centimetres
    @staticmethod
    def local_to_unreal(x, y, z=0.0):
        return x * 100.0, -y * 100.0, z * 100.0

    @staticmethod
    def unreal_to_local(X, Y, Z=0.0):
        return X / 100.0, -Y / 100.0, Z / 100.0

    def to_unreal(self, lon, lat, elev_m=None):
        return self.local_to_unreal(*self.to_local(lon, lat, elev_m))

    def describe(self):
        return {"origin_lat": self.origin_lat, "origin_lon": self.origin_lon,
                "origin_elev_m": self.origin_elev_m, "crs": "EPSG:32643",
                "origin_easting": round(self.e0, 4), "origin_northing": round(self.n0, 4),
                "unreal_axes": "X=East, Y=South, Z=Up, 100 uu per metre"}


def tile_index(x, y, tile_size_m):
    """Stable integer tile coords for a local-metre point (same grid for the whole Tricity)."""
    return math.floor(x / tile_size_m), math.floor(y / tile_size_m)


def tile_id(ix, iy):
    """Stable, sortable string id. Same tile always gets the same id."""
    return "T_{}{:04d}_{}{:04d}".format("p" if ix >= 0 else "m", abs(ix),
                                         "p" if iy >= 0 else "m", abs(iy))
