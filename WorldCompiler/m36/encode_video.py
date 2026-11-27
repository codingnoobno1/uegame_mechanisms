"""Encode harness frame shots to H.264 MP4 with Blender 4.0's sequencer (no ffmpeg dependency).
    python -I encode_video.py <frames_dir> <glob> <out.mp4> [fps]
"""
import subprocess
import sys
from pathlib import Path

BLENDER = r"C:\Program Files\Blender Foundation\Blender 4.0\blender.exe"


def main():
    frames_dir, pattern, out = Path(sys.argv[1]), sys.argv[2], Path(sys.argv[3])
    fps = int(sys.argv[4]) if len(sys.argv) > 4 else 5
    frames = sorted(frames_dir.glob(pattern))
    if len(frames) < 4:
        raise SystemExit("not enough frames: %d" % len(frames))
    out.parent.mkdir(parents=True, exist_ok=True)
    script = out.with_suffix(".encode_vse.py")
    script.write_text(f"""
import bpy, os
bpy.ops.wm.read_factory_settings(use_empty=True)
scene = bpy.context.scene
scene.sequence_editor_create()
frames = {[str(f) for f in frames]!r}
strip = scene.sequence_editor.sequences.new_image(name="Drive", filepath=frames[0], channel=1, frame_start=1)
for f in frames[1:]:
    strip.elements.append(os.path.basename(f))
scene.frame_start = 1
scene.frame_end = len(frames)
scene.render.resolution_x = 1920
scene.render.resolution_y = 1080
scene.render.resolution_percentage = 100
scene.render.fps = {fps}
scene.render.image_settings.file_format = 'FFMPEG'
scene.render.ffmpeg.format = 'MPEG4'
scene.render.ffmpeg.codec = 'H264'
scene.render.ffmpeg.constant_rate_factor = 'HIGH'
scene.render.filepath = r"{out}"
bpy.ops.render.render(animation=True)
print("MP4_ENCODED", os.path.getsize(r"{out}"))
""", encoding="utf-8")
    r = subprocess.run([BLENDER, "--background", "--python", str(script)], capture_output=True, text=True)
    print((r.stdout or "")[-400:])
    if not out.exists() or out.stat().st_size < 10000:
        print((r.stderr or "")[-800:]); raise SystemExit("encode failed")
    print("frames", len(frames), "fps", fps, "->", out)


if __name__ == "__main__":
    main()
