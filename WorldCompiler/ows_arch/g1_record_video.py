r"""Record one continuous real-time gameplay MP4 directly from the packaged UE 5.3 GPU backbuffer.

Uses deterministic -UseFixedTimeStep -FPS=<fps> with UTricityDriveTestSubsystem per-frame GPU backbuffer capture
so recording works 100% reliably even when the Windows workstation desktop is locked (where gdigrab/ddagrab fail),
and encodes the captured unbroken frame sequence directly into H.264 MP4 via imageio_ffmpeg.write_frames.

Usage:
  C:\Python313\python.exe g1_record_video.py --exe <path_to_exe> --spec <spec.json> --out <video.mp4> [--fps 12] [--res 1280x720]
"""
import argparse
import glob
import json
import os
import shutil
import subprocess
import sys
import time

import imageio_ffmpeg
from PIL import Image


def main():
    ap = argparse.ArgumentParser()
    ap.add_argument("--exe", required=True)
    ap.add_argument("--spec", required=True)
    ap.add_argument("--out", required=True)
    ap.add_argument("--map", default="/Game/Tricity_UT/GameplayLabs/Maps/LV_ExpandedInterior_G1_WP")
    ap.add_argument("--res", default="1280x720")
    ap.add_argument("--fps", type=int, default=12)
    ap.add_argument("--sim-fps", type=int, default=24)
    ap.add_argument("--timeout", type=int, default=420)
    ap.add_argument("--editor", action="store_true")
    ap.add_argument("--log", default="")
    ap.add_argument("--regen-specs-dir", default="")
    args = ap.parse_args()

    if args.regen_specs_dir:
        gen_py = os.path.join(os.path.dirname(os.path.abspath(__file__)), "g1_hardened_specs.py")
        subprocess.run([sys.executable, gen_py, args.regen_specs_dir], check=True)

    spec_data = json.load(open(args.spec, encoding="utf-8"))
    out_dir = spec_data["out_dir"]
    shots_dir = os.path.join(out_dir, "shots")
    if os.path.isdir(shots_dir):
        shutil.rmtree(shots_dir, ignore_errors=True)
    os.makedirs(shots_dir, exist_ok=True)
    os.makedirs(os.path.dirname(os.path.abspath(args.out)), exist_ok=True)

    res_x, res_y = args.res.split("x")
    if args.editor:
        cmd = [
            args.exe,
            "D:/uegame/amityhorror/amityhorror.uproject",
            args.map,
            "-game",
            "-windowed",
            "-WinX=40",
            "-WinY=40",
            f"-ResX={res_x}",
            f"-ResY={res_y}",
            "-UseFixedTimeStep",
            f"-FPS={args.sim_fps}",
            "-NoAmityStartMenu",
            "-TricityStartOnFoot",
            f"-TricityDriveTest={args.spec.replace(os.sep, '/')}",
            "-unattended",
            "-nosplash",
            "-noxgeshadercompile",
            "-nosound",
        ]
    else:
        cmd = [
            args.exe,
            "-windowed",
            "-WinX=40",
            "-WinY=40",
            f"-ResX={res_x}",
            f"-ResY={res_y}",
            "-UseFixedTimeStep",
            f"-FPS={args.sim_fps}",
            "-nosplash",
            "-NoAmityStartMenu",
            "-TricityStartOnFoot",
            f"-TricityStartMap={args.map}",
            f"-TricityDriveTest={args.spec.replace(os.sep, '/')}",
            "-nosound",
        ]
    if args.log:
        cmd.append(f"-abslog={args.log}")

    t0 = time.time()
    print(f"[G1-REC] Launching fixed-timestep backbuffer capture ({args.res} @ {args.fps} FPS): {' '.join(cmd)}", flush=True)
    game = subprocess.Popen(cmd)
    try:
        rc = game.wait(timeout=args.timeout)
    except subprocess.TimeoutExpired:
        print(f"[G1-REC] Timeout ({args.timeout}s) reached; terminating pid={game.pid}", flush=True)
        game.terminate()
        try:
            game.wait(timeout=10)
        except Exception:
            game.kill()
        rc = 124

    cap_s = time.time() - t0
    frames = sorted(glob.glob(os.path.join(shots_dir, "*_v_*.png")))
    raw_path = os.path.join(out_dir, "raw_results.json")
    print(f"[G1-REC] Game exited rc={rc} in {cap_s:.1f}s | captured_frames={len(frames)} | raw_exists={os.path.exists(raw_path)}", flush=True)
    if len(frames) < 60:
        print(f"[G1-REC] ERROR: Too few captured frames ({len(frames)})", flush=True)
        sys.exit(2)

    # Encode unbroken frame sequence directly to H.264 MP4 (yuv420p, faststart)
    t_enc = time.time()
    first = Image.open(frames[0]).convert("RGB")
    w, h = first.size
    w_even, h_even = w & ~1, h & ~1
    gen = imageio_ffmpeg.write_frames(
        args.out,
        (w_even, h_even),
        fps=args.fps,
        pix_fmt_in="rgb24",
        pix_fmt_out="yuv420p",
        codec="libx264",
        quality=8,
        output_params=["-preset", "medium", "-movflags", "+faststart"],
    )
    gen.send(None)
    for idx, fp in enumerate(frames):
        im = Image.open(fp).convert("RGB")
        if im.size != (w_even, h_even):
            im = im.resize((w_even, h_even), Image.Resampling.LANCZOS)
        gen.send(im.tobytes())
    gen.close()

    size_mb = os.path.getsize(args.out) / (1024.0 * 1024.0) if os.path.exists(args.out) else 0.0
    dur_s = len(frames) / float(args.fps)
    print(
        f"[G1-REC] Encoded {len(frames)} frames ({w_even}x{h_even} @ {args.fps}fps = {dur_s:.1f}s) "
        f"in {time.time() - t_enc:.1f}s -> {args.out} ({size_mb:.2f} MB)",
        flush=True,
    )
    if not os.path.exists(args.out) or size_mb < 0.5:
        sys.exit(3)


if __name__ == "__main__":
    main()
