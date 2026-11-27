"""Offline perspective / parallax measurement for G1 portal render-target dumps.

For every diag/portal_rt_<WIN>_<tag>.png with a pose sidecar (.json) and markers_<WIN>.json:
  * project each depth marker (pole axis, 2/5/10/25/50 m outside the exterior window) through the logged mapped camera
    (UE convention: X fwd, Y right, Z up; horizontal FOV, MaintainXFOV) into the RT;
  * detect the marker colour in the PNG and compare the detected column centroid with the projected one;
  * project the exterior aperture rectangle to show which RT region the player actually sees through the window.
Writes <diag>/perspective_report.json and annotated *_annot.png images.
    python measure_portal_perspective.py <run_dir>
"""
import glob
import json
import math
import os
import sys

from PIL import Image, ImageDraw

COLOURS = {  # name: (rgb, predicate on (r,g,b) 0..255)
    "red":     ((255, 0, 0),   lambda r, g, b: r > 70 and g < 0.35 * r and b < 0.35 * r),
    "green":   ((0, 255, 0),   lambda r, g, b: g > 70 and r < 0.5 * g and b < 0.5 * g),
    "blue":    ((0, 0, 255),   lambda r, g, b: b > 70 and r < 0.35 * b and g < 0.6 * b),
    "yellow":  ((255, 255, 0), lambda r, g, b: r > 90 and g > 90 and b < 0.3 * min(r, g) and abs(r - g) < 0.35 * r),
    "magenta": ((255, 0, 255), lambda r, g, b: r > 70 and b > 70 and g < 0.35 * min(r, b)),
}
ORDER = ["red", "green", "blue", "yellow", "magenta"]


def basis(pitch, yaw):
    p, y = math.radians(pitch), math.radians(yaw)
    fwd = (math.cos(p) * math.cos(y), math.cos(p) * math.sin(y), math.sin(p))
    right = (-math.sin(y), math.cos(y), 0.0)
    up = (-math.sin(p) * math.cos(y), -math.sin(p) * math.sin(y), math.cos(p))
    return fwd, right, up


def project(pt, cam, rot, fov, w, h):
    fwd, right, up = basis(rot[0], rot[1])
    d = [pt[i] - cam[i] for i in range(3)]
    x = sum(d[i] * fwd[i] for i in range(3))
    if x <= 1.0:
        return None
    y = sum(d[i] * right[i] for i in range(3))
    z = sum(d[i] * up[i] for i in range(3))
    f = (w / 2.0) / math.tan(math.radians(fov) / 2.0)
    return (w / 2.0 + y / x * f, h / 2.0 - z / x * f, x)


def main(run):
    diag = os.path.join(run, "diag")
    markers = {}
    for m in glob.glob(os.path.join(diag, "markers_*.json")):
        d = json.load(open(m))
        markers[d["window"]] = d["markers"]
    rows = []
    for js in sorted(glob.glob(os.path.join(diag, "portal_rt_*.json"))):
        pose = json.load(open(js))
        png = js[:-5] + ".png"
        if not os.path.exists(png) or "exterior_reference" in js:
            continue
        im = Image.open(png).convert("RGB")
        w, h = im.size
        px = im.load()
        cam, rot, fov = pose["cam_loc"], pose["cam_rot_pyr"], pose["fov_deg"]
        draw = ImageDraw.Draw(im)
        # aperture footprint (what the player sees through the window)
        a, ar = pose["anchor_loc"], pose["anchor_rot_pyr"]
        _, aright, aup = basis(ar[0], ar[1])
        hw, hh = pose["aperture_cm"][0] / 2, pose["aperture_cm"][1] / 2
        corners = []
        for sx, sy in ((-1, -1), (1, -1), (1, 1), (-1, 1)):
            c = [a[i] + aright[i] * sx * hw + aup[i] * sy * hh for i in range(3)]
            p = project(c, cam, rot, fov, w, h)
            if p:
                corners.append((p[0], p[1]))
        if len(corners) == 4:
            draw.polygon(corners, outline=(0, 255, 255))
        res = {"dump": os.path.basename(png), "tag": pose["tag"], "cam_local": pose["cam_local"], "fov": fov,
               "aperture_px": [[round(x, 1), round(y, 1)] for x, y in corners], "markers": []}
        for i, mk in enumerate(markers.get(pose["window"], [])):
            name = ORDER[i]
            base = mk["loc"][:2] + [mk["loc"][2] - 150.0]
            top = mk["loc"][:2] + [mk["loc"][2] + 150.0]
            pb = project(base, cam, rot, fov, w, h)
            pt = project(top, cam, rot, fov, w, h)
            entry = {"marker": name, "d_cm": mk["d_cm"], "expected_x": None, "detected_x": None, "error_px": None}
            if pb and pt:
                ex = (pb[0] + pt[0]) / 2
                entry["expected_x"] = round(ex, 2)
                entry["expected_rows"] = [round(pt[1], 1), round(pb[1], 1)]
                xs = []
                pred = COLOURS[name][1]
                y0, y1 = max(0, int(min(pt[1], pb[1]))), min(h, int(max(pt[1], pb[1])) + 1)
                for yy in range(y0, y1, 2):
                    for xx in range(0, w):
                        r, g, b = px[xx, yy]
                        if pred(r, g, b):
                            xs.append(xx)
                if len(xs) >= 4:
                    xs.sort()
                    det = xs[len(xs) // 2]
                    entry["detected_x"] = det
                    entry["error_px"] = round(det - ex, 2)
                    entry["pixels"] = len(xs)
                    draw.line([(det, y0), (det, y1)], fill=COLOURS[name][0])
                draw.ellipse([ex - 4, (pt[1] + pb[1]) / 2 - 4, ex + 4, (pt[1] + pb[1]) / 2 + 4], outline=(255, 255, 255))
            res["markers"].append(entry)
        errs = [abs(m["error_px"]) for m in res["markers"] if m["error_px"] is not None]
        res["max_abs_error_px"] = max(errs) if errs else None
        res["markers_detected"] = len(errs)
        im.save(png[:-4] + "_annot.png")
        rows.append(res)
    out = os.path.join(diag, "perspective_report.json")
    json.dump(rows, open(out, "w"), indent=1)
    for r in rows:
        print("%-46s detected %d/5  max|err| %s px  cam_local %s" % (r["dump"], r["markers_detected"], r["max_abs_error_px"],
                                                                   [round(v) for v in r["cam_local"]]))
    print(out)


if __name__ == "__main__":
    main(sys.argv[1])
