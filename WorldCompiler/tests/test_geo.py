import math
import sys
import unittest
from pathlib import Path

sys.path.insert(0, str(Path(__file__).resolve().parents[1]))
from tricity import geo  # noqa: E402

CONFIG = Path(__file__).resolve().parents[1] / "config" / "tricity_regions.json"


def ellipsoid_ground_m(lon1, lat1, lon2, lat2):
    """Short-range WGS84 distance from meridional (M) and prime-vertical (N)
    radii at the mid latitude. ~1e-6 relative over 10 km (a sphere is ~3e-3 off)."""
    a, f = 6378137.0, 1 / 298.257223563
    e2 = f * (2 - f)
    phi = math.radians((lat1 + lat2) / 2)
    w = 1 - e2 * math.sin(phi) ** 2
    m = a * (1 - e2) / w ** 1.5
    n = a / math.sqrt(w)
    return math.hypot(math.radians(lat2 - lat1) * m,
                      math.radians(lon2 - lon1) * n * math.cos(phi))


class TestUTM(unittest.TestCase):
    def test_central_meridian_on_equator(self):
        e, n = geo.lonlat_to_utm(75.0, 0.0)
        self.assertAlmostEqual(e, 500000.0, places=4)
        self.assertAlmostEqual(n, 0.0, places=4)

    def test_meridian_arc_length(self):
        # On the central meridian northing = k0 * meridian arc. Arc to 30N on
        # WGS84 is 3,320,113.398 m (standard geodesy tables).
        _, n = geo.lonlat_to_utm(75.0, 30.0)
        self.assertAlmostEqual(n, 0.9996 * 3320113.398, delta=0.01)

    def test_round_trip_across_tricity(self):
        for lon in (76.60, 76.70, 76.78, 76.86, 76.95):
            for lat in (30.60, 30.68, 30.75, 30.80):
                lo, la = geo.utm_to_lonlat(*geo.lonlat_to_utm(lon, lat))
                self.assertAlmostEqual(lo, lon, places=9)
                self.assertAlmostEqual(la, lat, places=9)

    def test_local_distance_matches_ground_distance(self):
        # Two points ~11 km apart (Amity -> Sector 17). UTM point scale here is
        # k ~ 0.99994 (166 km east of the central meridian), so projected and
        # ground distance must agree within 0.02 % (~2 cm per 100 m).
        f = geo.WorldFrame(30.641744, 76.738906)
        a = (76.738906, 30.641744)
        b = (76.7794, 30.7398)
        xa, ya, _ = f.to_local(*a)
        xb, yb, _ = f.to_local(*b)
        proj = math.hypot(xb - xa, yb - ya)
        ground = ellipsoid_ground_m(a[0], a[1], b[0], b[1])
        self.assertLess(abs(proj - ground) / ground, 2e-4)


class TestWorldFrame(unittest.TestCase):
    def setUp(self):
        self.f = geo.WorldFrame.from_config(CONFIG)

    def test_origin_maps_to_zero(self):
        x, y, z = self.f.to_local(self.f.origin_lon, self.f.origin_lat)
        self.assertAlmostEqual(x, 0, places=6)
        self.assertAlmostEqual(y, 0, places=6)
        self.assertEqual(self.f.to_unreal(self.f.origin_lon, self.f.origin_lat), (0.0, -0.0, 0.0))

    def test_unreal_axes(self):
        # 1 m north of origin -> Unreal Y = -100; 1 m east -> X = +100
        lon_n, lat_n, _ = self.f.to_geo(0, 1)
        lon_e, lat_e, _ = self.f.to_geo(1, 0)
        Xn, Yn, _ = self.f.to_unreal(lon_n, lat_n)
        Xe, Ye, _ = self.f.to_unreal(lon_e, lat_e)
        self.assertAlmostEqual(Yn, -100, places=4)
        self.assertAlmostEqual(Xn, 0, places=4)
        self.assertAlmostEqual(Xe, 100, places=4)
        self.assertAlmostEqual(Ye, 0, places=4)

    def test_unreal_round_trip(self):
        p = (1234.567, -876.5, 12.25)
        self.assertEqual(geo.WorldFrame.unreal_to_local(*geo.WorldFrame.local_to_unreal(*p)), p)

    def test_whole_tricity_fits_float_precision_budget(self):
        # Furthest planned spot (Mansa Devi, Panchkula) must sit within
        # ~25 km of origin: fine for UE5 Large World Coordinates (doubles).
        X, Y, _ = self.f.to_unreal(76.857, 30.727)
        self.assertLess(math.hypot(X, Y) / 100, 25000)


class TestTiles(unittest.TestCase):
    def test_stable_ids(self):
        self.assertEqual(geo.tile_id(0, 0), "T_p0000_p0000")
        self.assertEqual(geo.tile_id(-1, 7), "T_m0001_p0007")
        self.assertEqual(geo.tile_index(-0.001, 127.999, 128), (-1, 0))
        self.assertEqual(geo.tile_index(128.0, -128.0, 128), (1, -1))


if __name__ == "__main__":
    unittest.main()
