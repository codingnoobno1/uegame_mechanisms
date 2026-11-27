"""Generate clean 48 kHz stereo placeholder WAV files for Tricity Environment Lab audio.

Documented transparently in 08_ASSET_GAP_REPORT.md as procedural placeholder synthesis
to provide real working UE SoundWave assets until field recordings of Tricity monsoon
rain and thunder are acquired.
"""
import math
import random
import struct
import wave
from pathlib import Path

OUT_DIR = Path("D:/uegame/amityhorror/WorldCompiler/WorldData/EnvAudio")
OUT_DIR.mkdir(parents=True, exist_ok=True)
SR = 48000


def write_stereo_wav(path: Path, left: list, right: list):
    n = min(len(left), len(right))
    peak = max(1e-6, max(max(abs(x) for x in left[:n]), max(abs(x) for x in right[:n])))
    scale = 0.85 / peak
    buf = bytearray(n * 4)
    idx = 0
    for i in range(n):
        li = max(-32767, min(32767, int(left[i] * scale * 32767.0)))
        ri = max(-32767, min(32767, int(right[i] * scale * 32767.0)))
        struct.pack_into("<hh", buf, idx, li, ri)
        idx += 4
    with wave.open(str(path), "wb") as wf:
        wf.setnchannels(2)
        wf.setsampwidth(2)
        wf.setframerate(SR)
        wf.writeframes(bytes(buf))
    print(f"Wrote {path.name}: {n/SR:.2f}s stereo 48kHz ({path.stat().st_size//1024} KB)")


def crossfade_loop(ch: list, fade_samples: int) -> list:
    n = len(ch) - fade_samples
    out = ch[:n]
    for i in range(fade_samples):
        t = i / float(fade_samples)
        w0 = math.cos(t * math.pi * 0.5)
        w1 = math.sin(t * math.pi * 0.5)
        out[i] = ch[i] * w1 + ch[n + i] * w0
    return out


def gen_rain_loop(seconds: float, heavy: bool, seed: int):
    rng = random.Random(seed)
    fade = int(SR * 0.6)
    total = int(SR * seconds) + fade
    channels = []
    for c in range(2):
        # 3-pole pink/bandpass noise + random droplet ticks
        b0 = b1 = b2 = lp = 0.0
        hp_prev_x = hp_prev_y = 0.0
        buf = [0.0] * total
        drop_prob = 0.0045 if heavy else 0.0018
        alpha_lp = 0.34 if heavy else 0.22
        alpha_hp = 0.965 if heavy else 0.980
        for i in range(total):
            w = rng.uniform(-1.0, 1.0)
            b0 = 0.997 * b0 + w * 0.029
            b1 = 0.985 * b1 + w * 0.055
            b2 = 0.950 * b2 + w * 0.110
            pink = b0 + b1 + b2 + w * (0.20 if heavy else 0.10)
            # Gentle rain wash lowpass + highpass to remove DC mud
            lp = lp + alpha_lp * (pink - lp)
            hp = alpha_hp * (hp_prev_y + lp - hp_prev_x)
            hp_prev_x = lp
            hp_prev_y = hp
            # Subtle slow swell modulation
            mod = 0.88 + 0.12 * math.sin(2.0 * math.pi * (i / float(SR)) * (0.17 + 0.05 * c))
            buf[i] = hp * mod
        # Sprinkle short high-frequency droplet splashes
        for i in range(total - 64):
            if rng.random() < drop_prob:
                amp = rng.uniform(0.18, 0.55 if heavy else 0.35)
                freq = rng.uniform(1800.0, 5200.0)
                for k in range(48):
                    env = math.exp(-k / 9.0)
                    buf[i + k] += amp * env * math.sin(2.0 * math.pi * freq * k / SR)
        channels.append(crossfade_loop(buf, fade))
    return channels[0], channels[1]


def gen_wind_loop(seconds: float, seed: int):
    rng = random.Random(seed)
    fade = int(SR * 0.8)
    total = int(SR * seconds) + fade
    channels = []
    for c in range(2):
        y1 = y2 = 0.0
        buf = [0.0] * total
        for i in range(total):
            t = i / float(SR)
            gust = 0.45 + 0.35 * math.sin(2.0 * math.pi * t * 0.14 + c * 1.1) + 0.20 * math.sin(2.0 * math.pi * t * 0.31)
            cutoff = 0.015 + 0.045 * max(0.0, gust)
            w = rng.uniform(-1.0, 1.0)
            y1 += cutoff * (w - y1)
            y2 += cutoff * (y1 - y2)
            buf[i] = y2 * (0.6 + 0.8 * max(0.0, gust))
        channels.append(crossfade_loop(buf, fade))
    return channels[0], channels[1]


def gen_thunder(seconds: float, close: bool, seed: int):
    rng = random.Random(seed)
    total = int(SR * seconds)
    channels = []
    for c in range(2):
        y1 = y2 = y3 = 0.0
        buf = [0.0] * total
        delay = int(SR * (0.04 * c))
        for i in range(total):
            t = max(0.0, (i - delay) / float(SR))
            if close:
                crack = math.exp(-t * 14.0) * (1.0 - math.exp(-t * 250.0))
                rumble = math.exp(-t * 0.72) * (1.0 - math.exp(-t * 8.0))
                echo = 0.45 * math.exp(-((t - 1.35) ** 2) / 0.28)
            else:
                crack = 0.15 * math.exp(-t * 4.5) * (1.0 - math.exp(-t * 25.0))
                rumble = math.exp(-t * 0.48) * (1.0 - math.exp(-t * 3.5))
                echo = 0.55 * math.exp(-((t - 2.2) ** 2) / 0.65)
            w = rng.uniform(-1.0, 1.0)
            # Multi-stage lowpass for deep sub-bass thunder
            lp_a = 0.018 if not close else 0.025
            y1 += lp_a * (w - y1)
            y2 += lp_a * (y1 - y2)
            y3 += 0.008 * (y2 - y3)
            sub = math.sin(2.0 * math.pi * (42.0 + 18.0 * math.sin(t * 2.3 + c)) * t)
            buf[i] = crack * w * 0.42 + (rumble + echo) * (y2 * 3.5 + y3 * 2.5 + 0.12 * sub)
        channels.append(buf)
    return channels[0], channels[1]


if __name__ == "__main__":
    write_stereo_wav(OUT_DIR / "SW_TricityRain_Light.wav", *gen_rain_loop(8.0, heavy=False, seed=101))
    write_stereo_wav(OUT_DIR / "SW_TricityRain_Heavy.wav", *gen_rain_loop(8.0, heavy=True, seed=202))
    write_stereo_wav(OUT_DIR / "SW_TricityWind_Loop.wav", *gen_wind_loop(10.0, seed=303))
    write_stereo_wav(OUT_DIR / "SW_TricityThunder_Distant.wav", *gen_thunder(6.5, close=False, seed=404))
    write_stereo_wav(OUT_DIR / "SW_TricityThunder_Close.wav", *gen_thunder(5.5, close=True, seed=505))
