#!/usr/bin/env python3
"""Vic Engine Lite voice — Kokoro TTS, high-pitched.

    voice/.venv/bin/python voice/kokoro_tts.py <script.json> <out.wav> \
        [--voice af_heart] [--speed 1.15] [--pitch 1.18] [--timing timing.json]
    voice/.venv/bin/python voice/kokoro_tts.py --say "hello!" <out.wav>

Default voice: af_heart (bright/high) at speed 1.15, then pitch-shifted up
x1.18 with ffmpeg (asetrate+atempo, duration preserved) = the Vic voice.
Per-line audio is cached in voice/cache/ (git-ignored), keyed by
text+voice+speed, so re-renders are fast. Models live in voice/models/
(git-ignored, ~338 MB) — run voice/setup.sh once to download them.
Timing JSON reports each line's real slot duration so the C++ renderer can
sync captions/actions to the actual voice (line "dur" override).
"""
import argparse, hashlib, json, os, subprocess, sys

HERE = os.path.dirname(os.path.abspath(__file__))
MODELS = os.path.join(HERE, "models")
CACHE = os.path.join(HERE, "cache")
MODEL = os.path.join(MODELS, "kokoro-v1.0.onnx")
VOICES = os.path.join(MODELS, "voices-v1.0.bin")
DEFAULT_VOICE, DEFAULT_SPEED, DEFAULT_PITCH = "af_heart", 1.15, 1.18


def estimate_dur(text):
    return max(1.6, len(text.split()) * 0.42 + 0.5)  # mirrors engine/core.cpp


def load_tts():
    if not (os.path.exists(MODEL) and os.path.exists(VOICES)):
        sys.exit("Kokoro models missing — run: sh voice/setup.sh")
    from kokoro_onnx import Kokoro
    return Kokoro(MODEL, VOICES)


def line_samples(tts, text, voice, speed):
    import numpy as np
    if not text.strip():  # Kokoro errors on empty text: a silent slot instead
        return np.zeros(0, dtype=np.float32), 24000
    os.makedirs(CACHE, exist_ok=True)
    key = hashlib.sha256(f"{voice}|{speed}|{text}".encode()).hexdigest()[:24]
    cached = os.path.join(CACHE, key + ".npy")
    if os.path.exists(cached):
        try:
            return np.load(cached), 24000
        except Exception:
            pass  # corrupt cache entry: regenerate below
    samples, sr = tts.create(text, voice=voice, speed=float(speed), lang="en-us")
    samples = np.asarray(samples, dtype=np.float32)
    np.save(cached, samples)
    return samples, sr


def pitch_up(wav, pitch):
    if abs(pitch - 1.0) < 0.01:
        return
    tmp = wav + ".pitch.wav"
    # asetrate raises pitch+speed, atempo restores duration (pitch stays up)
    subprocess.run(["ffmpeg", "-y", "-v", "error", "-i", wav, "-filter:a",
                    f"asetrate=24000*{pitch},aresample=24000,atempo={1.0/pitch:.6f}",
                    tmp], check=True)
    os.replace(tmp, wav)


def main():
    ap = argparse.ArgumentParser()
    ap.add_argument("script"); ap.add_argument("out")
    ap.add_argument("--voice", default=DEFAULT_VOICE)
    ap.add_argument("--speed", type=float, default=DEFAULT_SPEED)
    ap.add_argument("--pitch", type=float, default=DEFAULT_PITCH)
    ap.add_argument("--timing")
    ap.add_argument("--say", action="store_true", help="script arg is literal text")
    a = ap.parse_args()
    if a.speed <= 0 or a.pitch <= 0:
        ap.error("--speed and --pitch must be > 0")
    out_dir = os.path.dirname(os.path.abspath(a.out))
    os.makedirs(out_dir, exist_ok=True)

    import numpy as np, soundfile as sf
    tts = load_tts()
    if a.say:
        samples, sr = line_samples(tts, a.script, a.voice, a.speed)
        sf.write(a.out, samples, sr); pitch_up(a.out, a.pitch)
        print(f"🎙️ Kokoro {a.voice} speed={a.speed} pitch=x{a.pitch} -> {a.out} "
              f"({len(samples)/sr:.2f}s)")
        return

    script = json.load(open(a.script, encoding="utf8"))
    sr, track, timing, acc = 24000, [], [], 0.0
    for line in script.get("lines", []):
        text = line.get("text", "")
        samples, _ = line_samples(tts, text, a.voice, a.speed)
        voice_dur = len(samples) / sr
        slot = max(estimate_dur(text), voice_dur + 0.35)
        timing.append({"speaker": line.get("speaker", ""), "text": text,
                       "start": round(acc, 3), "voice_dur": round(voice_dur, 3),
                       "dur": round(slot, 3)})
        track.append(samples)
        track.append(np.zeros(int((slot - voice_dur) * sr), dtype=np.float32))
        acc += slot
    track.append(np.zeros(int(0.6 * sr), dtype=np.float32))  # totalDur tail
    audio = np.concatenate(track) if track else np.zeros(sr, dtype=np.float32)
    peak = float(np.max(np.abs(audio))) or 1.0
    if peak > 0.98:
        audio = audio * (0.98 / peak)
    sf.write(a.out, audio, sr)
    pitch_up(a.out, a.pitch)
    if a.timing:
        with open(a.timing, "w") as f:
            json.dump({"voice": a.voice, "speed": a.speed, "pitch": a.pitch,
                       "sample_rate": sr, "total": round(acc + 0.6, 3),
                       "lines": timing}, f, indent=1)
    print(f"🎙️ Kokoro {a.voice} speed={a.speed} pitch=x{a.pitch}: "
          f"{len(timing)} line(s), {acc + 0.6:.2f}s -> {a.out}")


if __name__ == "__main__":
    main()
