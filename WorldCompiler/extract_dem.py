"""Download openly licensed Copernicus DEM GLO-30 tiles ONCE and keep them locally.

    .venv\\Scripts\\python.exe extract_dem.py --tile N30_E076
    .venv\\Scripts\\python.exe extract_dem.py --tile N30_E076 --survey
    .venv\\Scripts\\python.exe extract_dem.py --tile N30_E076 --refresh

Source:
  * Copernicus DEM GLO-30 (Public) Cloud Optimized GeoTIFF (1 arcsec ~30 m)
    hosted on AWS Open Data (s3://copernicus-dem-30m, HTTPS direct GET).
  * Horizontal CRS: WGS 84 (EPSG:4326).
  * Vertical Datum: EGM2008 orthometric height (EPSG:3855).
  * Attribution (mandatory in-game credit):
      "Produced using Copernicus WorldDEM-30 (c) DLR e.V. 2010-2014 and
       (c) Airbus Defence and Space GmbH 2014-2018 provided under COPERNICUS
       by the European Union and ESA; all rights reserved."

Raw GeoTIFFs are stored unmodified under WorldData/Raw/dem/ with a `.source.json`
record (URL, retrieval timestamp, byte size, SHA-256, datum, licence). Downstream
TerrainCompiler stages read only these local cached files (no runtime internet).
"""
import argparse
import hashlib
import json
import math
import re
import sys
import time
import urllib.error
import urllib.request
from datetime import datetime, timezone
from pathlib import Path

HERE = Path(__file__).resolve().parent
sys.path.insert(0, str(HERE))
from tricity.geo import WorldFrame  # noqa: E402

CONFIG = HERE / "config" / "tricity_regions.json"
DATA = HERE / "WorldData"
DEM_DIR = DATA / "Raw" / "dem"
PLACES = DATA / "places_resolved.json"

USER_AGENT = "TricityWorldCompiler/0.2 (offline game-world terrain builder)"
COPERNICUS_COG_URL = (
    "https://copernicus-dem-30m.s3.amazonaws.com/"
    "Copernicus_DSM_COG_10_{lat_str}_00_{lon_str}_00_DEM/"
    "Copernicus_DSM_COG_10_{lat_str}_00_{lon_str}_00_DEM.tif"
)
LICENCE = {
    "name": "Copernicus DEM Open Data (Public)",
    "url": "https://spacedata.copernicus.eu/documents/20123/121286/CSCDA_ESA_Mission-specific+Annex.pdf",
    "attribution": (
        "Produced using Copernicus WorldDEM-30 (c) DLR e.V. 2010-2014 and "
        "(c) Airbus Defence and Space GmbH 2014-2018 provided under COPERNICUS "
        "by the European Union and ESA; all rights reserved"
    ),
}

TILE_RE = re.compile(r"^([NS])(\d{2})_([EW])(\d{3})$")


def parse_tile(tile_id):
    m = TILE_RE.match(tile_id.upper())
    if not m:
        raise ValueError(f"Invalid tile id '{tile_id}'. Expected format like N30_E076.")
    ns, lat_d, ew, lon_d = m.groups()
    return f"{ns}{lat_d}", f"{ew}{lon_d}"


def tile_paths(tile_id):
    lat_str, lon_str = parse_tile(tile_id)
    stem = f"Copernicus_DSM_COG_10_{lat_str}_00_{lon_str}_00_DEM"
    url = COPERNICUS_COG_URL.format(lat_str=lat_str, lon_str=lon_str)
    tif = DEM_DIR / f"{stem}.tif"
    meta = DEM_DIR / f"{stem}.tif.source.json"
    return stem, url, tif, meta


def download_stream(url, dest_path, retries=3, timeout=180):
    dest_path.parent.mkdir(parents=True, exist_ok=True)
    tmp = dest_path.with_suffix(dest_path.suffix + ".tmp")
    last_exc = None
    for attempt in range(retries):
        try:
            req = urllib.request.Request(url, headers={"User-Agent": USER_AGENT})
            h = hashlib.sha256()
            total = 0
            header = b""
            with urllib.request.urlopen(req, timeout=timeout) as resp, tmp.open("wb") as out:
                while True:
                    chunk = resp.read(1024 * 1024)
                    if not chunk:
                        break
                    if len(header) < 4:
                        header += chunk[: 4 - len(header)]
                    out.write(chunk)
                    h.update(chunk)
                    total += len(chunk)
            if header not in (b"II*\x00", b"MM\x00*", b"II+\x00", b"MM\x00+"):
                tmp.unlink(missing_ok=True)
                raise RuntimeError(f"Downloaded payload is not a valid TIFF (magic={header!r})")
            tmp.replace(dest_path)
            return total, h.hexdigest()
        except (urllib.error.URLError, TimeoutError, OSError, RuntimeError) as exc:
            last_exc = exc
            tmp.unlink(missing_ok=True)
            time.sleep(2 * (attempt + 1))
    raise RuntimeError(f"DEM download failed after {retries} tries: {url}\n  {last_exc}")


def file_sha256(path):
    h = hashlib.sha256()
    with path.open("rb") as f:
        for chunk in iter(lambda: f.read(1024 * 1024), b""):
            h.update(chunk)
    return h.hexdigest()


def extract_tile(tile_id, refresh=False):
    stem, url, tif, meta_path = tile_paths(tile_id)
    if tif.exists() and meta_path.exists() and not refresh:
        meta = json.loads(meta_path.read_text(encoding="utf-8"))
        print(f"DEM {stem}: cached ({meta['bytes']:,} bytes, sha256={meta['sha256'][:16]}...)")
        return tif, meta

    print(f"DEM {stem}: downloading from AWS Open Data ...", flush=True)
    nbytes, sha = download_stream(url, tif)
    meta = {
        "provider": "copernicus_glo30",
        "tile_id": tile_id.upper(),
        "stem": stem,
        "url": url,
        "retrieved_utc": datetime.now(timezone.utc).isoformat(timespec="seconds"),
        "bytes": nbytes,
        "sha256": sha,
        "horizontal_crs": "EPSG:4326",
        "vertical_datum": {"epsg": "EPSG:3855", "name": "EGM2008 orthometric height"},
        "resolution_arcsec": 1.0,
        "licence": LICENCE,
    }
    meta_path.write_text(json.dumps(meta, indent=2), encoding="utf-8")
    print(f"DEM {stem}: saved -> {tif.relative_to(HERE)} ({nbytes:,} bytes, sha256={sha[:16]}...)")
    return tif, meta


def _bilinear_sample(ds, arr, lon, lat):
    """Exact bilinear sample from loaded raster array at (lon, lat)."""
    col_f, row_f = ~ds.transform * (lon, lat)
    # Pixel centers are at (col + 0.5, row + 0.5) in rasterio affine convention
    cf = col_f - 0.5
    rf = row_f - 0.5
    c0 = int(math.floor(cf))
    r0 = int(math.floor(rf))
    c1 = min(c0 + 1, ds.width - 1)
    r1 = min(r0 + 1, ds.height - 1)
    c0 = max(0, c0)
    r0 = max(0, r0)
    fx = max(0.0, min(1.0, cf - c0))
    fy = max(0.0, min(1.0, rf - r0))
    z00 = float(arr[r0, c0])
    z10 = float(arr[r0, c1])
    z01 = float(arr[r1, c0])
    z11 = float(arr[r1, c1])
    return (z00 * (1 - fx) * (1 - fy) + z10 * fx * (1 - fy)
            + z01 * (1 - fx) * fy + z11 * fx * fy)


def _window_stats(ds, arr, frame, x0, y0, x1, y1, origin_elev_m):
    """Sample stats across a local ENU rectangle [x0, x1] x [y0, y1] using rasterio window."""
    import numpy as np
    from rasterio.windows import from_bounds

    lons, lats = [], []
    for x in (x0, x1):
        for y in (y0, y1):
            lo, la, _ = frame.to_geo(x, y)
            lons.append(lo)
            lats.append(la)
    win = from_bounds(min(lons), min(lats), max(lons), max(lats), ds.transform)
    r0 = max(0, int(math.floor(win.row_off)))
    r1 = min(ds.height, int(math.ceil(win.row_off + win.height)))
    c0 = max(0, int(math.floor(win.col_off)))
    c1 = min(ds.width, int(math.ceil(win.col_off + win.width)))
    sub = arr[r0:r1, c0:c1]
    nodata_mask = ~np.isfinite(sub)
    if ds.nodata is not None:
        nodata_mask |= (sub == ds.nodata)
    valid = sub[~nodata_mask]
    if valid.size == 0:
        return {"pixels": 0, "nodata": int(nodata_mask.sum())}

    # Approximate slope magnitude in degrees using local ~26.6 m E-W, ~30.9 m N-S spacing
    gy, gx = np.gradient(sub.astype(np.float64), 30.9, 26.6)
    slope_deg = np.degrees(np.arctan(np.hypot(gx, gy)))
    valid_slope = slope_deg[~nodata_mask]

    z_min = float(valid.min())
    z_max = float(valid.max())
    z_mean = float(valid.mean())
    z_p05 = float(np.percentile(valid, 5))
    z_p50 = float(np.percentile(valid, 50))
    z_p95 = float(np.percentile(valid, 95))
    return {
        "pixels": int(valid.size),
        "grid_shape_rc": [int(r1 - r0), int(c1 - c0)],
        "nodata_pixels": int(nodata_mask.sum()),
        "egm2008_m": {
            "min": round(z_min, 3),
            "p05": round(z_p05, 3),
            "median": round(z_p50, 3),
            "mean": round(z_mean, 3),
            "p95": round(z_p95, 3),
            "max": round(z_max, 3),
            "relief_m": round(z_max - z_min, 3),
        },
        "relative_to_amity_m": {
            "min": round(z_min - origin_elev_m, 3),
            "median": round(z_p50 - origin_elev_m, 3),
            "max": round(z_max - origin_elev_m, 3),
        },
        "slope_deg": {
            "mean": round(float(valid_slope.mean()), 2),
            "p95": round(float(np.percentile(valid_slope, 95)), 2),
            "max": round(float(valid_slope.max()), 2),
        },
    }


def survey_dem(tile_id, tif_path):
    """Run verified elevation survey across Amity, Sector 82A, TerrainLab, Sukhna, and Tricity landmarks."""
    import numpy as np
    import pyproj
    import rasterio

    frame = WorldFrame.from_config(CONFIG)
    with rasterio.open(tif_path) as ds:
        arr = ds.read(1)
        nodata_total = int((~np.isfinite(arr)).sum())
        if ds.nodata is not None:
            nodata_total += int((arr == ds.nodata).sum())

        origin_z = _bilinear_sample(ds, arr, frame.origin_lon, frame.origin_lat)
        # Also inspect 3x3 neighbourhood around Amity origin to check for rooftop DSM bias
        c_f, r_f = ~ds.transform * (frame.origin_lon, frame.origin_lat)
        ci, ri = int(c_f), int(r_f)
        nb3 = arr[max(0, ri - 1):ri + 2, max(0, ci - 1):ci + 2]
        nb5 = arr[max(0, ri - 2):ri + 3, max(0, ci - 2):ci + 3]

        # Check pyproj CRS transform agreement with pure-Python tricity/geo.py!
        tr_utm = pyproj.Transformer.from_crs("EPSG:4326", "EPSG:32643", always_xy=True)
        e_pyproj, n_pyproj = tr_utm.transform(frame.origin_lon, frame.origin_lat)
        utm_delta_mm = math.hypot(e_pyproj - frame.e0, n_pyproj - frame.n0) * 1000.0

        report = {
            "tile_id": tile_id.upper(),
            "file": str(tif_path.relative_to(HERE)).replace("\\", "/"),
            "raster_info": {
                "driver": ds.driver,
                "crs": str(ds.crs),
                "width": ds.width,
                "height": ds.height,
                "dtype": str(ds.dtypes[0]),
                "nodata": ds.nodata,
                "nodata_pixels_full_tile": nodata_total,
                "bounds_wgs84": [round(v, 6) for v in ds.bounds],
                "pixel_size_deg": [round(abs(ds.transform.a), 8), round(abs(ds.transform.e), 8)],
                "tile_min_m": round(float(np.nanmin(arr)), 3),
                "tile_max_m": round(float(np.nanmax(arr)), 3),
            },
            "geo_crosscheck": {
                "origin_easting_tricity_geo": round(frame.e0, 4),
                "origin_northing_tricity_geo": round(frame.n0, 4),
                "origin_easting_pyproj": round(e_pyproj, 4),
                "origin_northing_pyproj": round(n_pyproj, 4),
                "utm_agreement_mm": round(utm_delta_mm, 4),
            },
            "amity_origin": {
                "lat": frame.origin_lat,
                "lon": frame.origin_lon,
                "bilinear_egm2008_m": round(origin_z, 3),
                "center_pixel_m": round(float(arr[ri, ci]), 3),
                "nb3x3_min_median_max_m": [
                    round(float(nb3.min()), 3),
                    round(float(np.median(nb3)), 3),
                    round(float(nb3.max()), 3),
                ],
                "nb5x5_p15_median_max_m": [
                    round(float(np.percentile(nb5, 15)), 3),
                    round(float(np.median(nb5)), 3),
                    round(float(nb5.max()), 3),
                ],
                "dsm_building_bias_hint_m": round(float(nb3.max() - np.percentile(nb5, 15)), 3),
            },
            "regions": {
                "mohali_82a_amity_2km": _window_stats(ds, arr, frame, -1000, -1000, 1000, 1000, origin_z),
                "tricity_terrainlab_252m": _window_stats(ds, arr, frame, -376, 374, -124, 626, origin_z),
                "chandigarh_sukhna_4km": _window_stats(ds, arr, frame, 5500, 9600, 9532, 13632, origin_z),
                "tricity_metro_20km": _window_stats(ds, arr, frame, -4000, -4000, 16000, 16000, origin_z),
            },
            "landmarks": [],
        }

        # Sample river way/323889771 inside mohali_82a_amity
        lu_path = DATA / "Compiled" / "mohali_82a_amity" / "landuse.json"
        if lu_path.exists():
            lu = json.loads(lu_path.read_text(encoding="utf-8"))
            if lu.get("waterways"):
                w = lu["waterways"][0]
                in_pts = [p for p in w["points"] if abs(p[0]) <= 1000 and abs(p[1]) <= 1000]
                if in_pts:
                    rz = []
                    for x, y in in_pts:
                        lo, la, _ = frame.to_geo(x, y)
                        rz.append(_bilinear_sample(ds, arr, lo, la))
                    report["sector_82a_river_profile"] = {
                        "id": w["id"],
                        "points_in_region": len(in_pts),
                        "start_local_m": in_pts[0],
                        "end_local_m": in_pts[-1],
                        "start_z_egm2008_m": round(rz[0], 3),
                        "end_z_egm2008_m": round(rz[-1], 3),
                        "min_z_egm2008_m": round(min(rz), 3),
                        "max_z_egm2008_m": round(max(rz), 3),
                        "net_drop_start_to_end_m": round(rz[0] - rz[-1], 3),
                        "flow_matches_osm_order": rz[0] >= rz[-1],
                    }

        # Sample all resolved Tricity landmarks
        if PLACES.exists():
            for p in json.loads(PLACES.read_text(encoding="utf-8")).get("places", []):
                if p.get("status") != "resolved":
                    continue
                z = _bilinear_sample(ds, arr, p["lon"], p["lat"])
                report["landmarks"].append({
                    "city": p["city"],
                    "place": p["place"],
                    "km_from_amity": p["distance_from_origin_km"],
                    "egm2008_m": round(z, 2),
                    "rel_to_amity_m": round(z - origin_z, 2),
                })

    out = DEM_DIR / f"dem_survey_{tile_id.upper()}.json"
    out.write_text(json.dumps(report, indent=2), encoding="utf-8")
    print(f"Survey saved -> {out.relative_to(HERE)}")
    print(json.dumps(report, indent=2))
    return report


def main():
    ap = argparse.ArgumentParser(description=__doc__, formatter_class=argparse.RawDescriptionHelpFormatter)
    ap.add_argument("--tile", default="N30_E076", help="1x1 degree tile id, e.g. N30_E076")
    ap.add_argument("--refresh", action="store_true", help="Force re-download even if cached")
    ap.add_argument("--survey", action="store_true", help="Inspect raster and measure Tricity elevations (requires .venv GIS packages)")
    args = ap.parse_args()
    tif, _ = extract_tile(args.tile, refresh=args.refresh)
    if args.survey:
        survey_dem(args.tile, tif)


if __name__ == "__main__":
    main()
