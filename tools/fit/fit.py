"""Fit one program's patch to a demo clip by analysis-by-synthesis.

Transcribes the notes of a monophonic clip, then searches patch values so the
engine's render of the same notes has the closest harmonics: the level of each
of the first 24 partials of every note, plus how a note's loudness rises and dies away. Reading only the
partials keeps drum bleed and room sound in the separated clip out of the fit.

    python tools/fit/fit.py <program e.g. A53> <clip.wav> [--generations N]

Writes patches/fitted/<program>.txt (patch text for xl_render) and a .json
report beside it. The match is by harmonic distance only; nobody has listened.
"""
import argparse
import itertools
import json
import os
import re
import subprocess
import sys
import tempfile
from multiprocessing import Pool
from pathlib import Path

import cma
import librosa
import numpy as np
import soundfile as sf
from scipy.ndimage import median_filter
from scipy.signal import resample_poly

ROOT = Path(__file__).resolve().parents[2]
RENDER = ROOT / "build/xl_render"
SR = 22050
HOP = 256
CONSTANTS = {"kNumPatches": 6, "kNumArpSteps": 8, "kNumVocoderBands": 16, "kMaxFxParams": 26}


def enum_ids(namespace):
    text = (ROOT / "src/model/Types.h").read_text()
    body = re.search(r"namespace %s\s*\{\s*enum Id : int\s*\{(.*?)\};" % namespace, text, re.S).group(1)
    ids, value = {}, 0
    for entry in (e.strip() for e in body.split(",") if e.strip()):
        if "=" in entry:
            name, expr = (s.strip() for s in entry.split("="))
            value = eval(expr, {}, {**CONSTANTS, **ids})
        else:
            name = entry
        ids[name] = value
        value += 1
    return ids


T, P = enum_ids("T"), enum_ids("P")
DESCRIBE = json.loads(subprocess.run([RENDER, "describe"], capture_output=True, text=True, check=True).stdout)

BEND_RANGE = 12          # semitones the fit gives the pitch wheel so it can follow any glide
STRAY = 14               # notes further than this many semitones from the line's middle are dropped
JUMP = 1.3               # a pitch step larger than this many semitones starts a new note

# (timbre parameter, low, high, step). A step above 1 keeps the value on a grid.
# Only what a single-line recording can pin down is searched. Left free, the
# search also bent unison, wave shaping and EQ to fit noise in the clip.
SEARCH = [
    ("Osc1C1", 0, 127, 1),
    ("Osc2Wave", 0, 3, 1), ("Osc2Semi", -12, 12, 12), ("Osc2Tune", -10, 10, 1),
    ("Osc1Level", 60, 127, 1), ("Osc2Level", 0, 127, 1),
    ("Cutoff1", 30, 127, 1), ("Reso1", 0, 80, 1), ("Eg1Int1", -40, 63, 1), ("KeyTrack1", 0, 150, 1),
    ("Eg1Attack", 0, 90, 1), ("Eg1Decay", 0, 127, 1), ("Eg1Sustain", 0, 127, 1), ("Eg1Release", 0, 127, 1),
    ("Eg2Attack", 0, 50, 1), ("Eg2Decay", 0, 127, 1), ("Eg2Sustain", 0, 127, 1), ("Eg2Release", 0, 80, 1),
]
PRIOR_DB = 3.0           # cost, in dB of mismatch, of moving every value its whole range from the stand-in
FIXED = {"NoiseLevel": 0, "PunchLevel": 0, "Portamento": 0, "BendRange": BEND_RANGE, "VibratoInt": 0, "Transpose": 0}
N_FFT = 4096
PARTIALS = 24
GAPS = 8
FLOOR_DB = -60.0
OSC1_CHOICES = list(itertools.product(range(4), (0, 2)))   # SAW…SINE x WAVEFORM / UNISON


def load(path):
    audio, rate = sf.read(path, always_2d=True)
    mono = audio.mean(axis=1)
    return resample_poly(mono, SR, rate) if rate != SR else mono


def transcribe(audio):
    """Notes as (start, seconds, key) and the played pitch per frame in fractional
    keys (nan where nothing sounds). Slides inside a note are kept as pitch bend
    rather than chopped into the nearest keys."""
    f0, voiced, _ = librosa.pyin(audio, fmin=55.0, fmax=2100.0, sr=SR, frame_length=2048, hop_length=HOP)
    pitch = np.where(voiced, librosa.hz_to_midi(np.nan_to_num(f0, nan=440.0)), np.nan)
    pitch = np.where(np.isnan(pitch), np.nan, median_filter(np.nan_to_num(pitch, nan=0.0), 5, mode="nearest"))
    runs, start = [], None
    for i in range(len(pitch) + 1):
        ended = i == len(pitch) or np.isnan(pitch[i])
        jumped = not ended and start is not None and i > start and abs(pitch[i] - pitch[i - 1]) > JUMP
        if start is not None and (ended or jumped):
            runs.append((start, i))
            start = None
        if not ended and start is None:
            start = i
    notes, track = [], np.full(len(pitch), np.nan)
    centre = np.nanmedian(pitch)
    for first, last in runs:
        if (last - first) * HOP / SR < 0.07:
            continue
        # Far from the rest of the line is usually the backing track showing through.
        if abs(np.median(pitch[first:last]) - centre) > STRAY:
            continue
        key = int(round(float(np.median(pitch[first:last]))))
        if np.max(np.abs(pitch[first:last] - key)) > BEND_RANGE:
            continue
        notes.append((first * HOP / SR, (last - first) * HOP / SR, key))
        track[first:last] = pitch[first:last]
    return notes, track


def write_notes(path, notes, track):
    with open(path, "w") as out:
        for start, duration, key in notes:
            out.write(f"n {start:.4f} {duration:.4f} {key} 0.8\n")
            first, last = int(round(start * SR / HOP)), int(round((start + duration) * SR / HOP))
            for t in range(first, last):
                out.write(f"b {t * HOP / SR:.4f} {(track[t] - key) / BEND_RANGE:.5f}\n")


SHAPE_FRAMES = 14        # about 160 ms of attack and of tail, at 11.6 ms a frame


def frame_plan(notes, track):
    """For each analysis frame: the pitch to read partials at, how many frames
    into its note it is, and how many frames past the note's end (tails only)."""
    count = len(track)
    hz, into, past = np.zeros(count), np.full(count, -1), np.full(count, -1)
    for i, (start, duration, _) in enumerate(notes):
        first, last = int(round(start * SR / HOP)), min(int(round((start + duration) * SR / HOP)), count)
        following = int(round(notes[i + 1][0] * SR / HOP)) if i + 1 < len(notes) else count
        hz[first:last] = librosa.midi_to_hz(track[first:last])
        into[first:last] = np.arange(last - first)
        tail = min(following, last + SHAPE_FRAMES, count)
        hz[last:tail] = hz[last - 1]
        past[last:tail] = np.arange(tail - last)
    return hz, into, past


def band_peak(spectrum, t, centre):
    bin_hz = SR / N_FFT
    half = max(2, int(centre * 0.015 / bin_hz))
    middle = int(round(centre / bin_hz))
    return spectrum[max(0, middle - half):middle + half + 1, t].max()


def partial_levels(audio, hz):
    """Level in dB of each partial in each planned frame, relative to the clip's
    loudest partial, and the same for the gaps halfway between partials. A patch
    playing an octave low puts its extra partials exactly in those gaps."""
    spectrum = np.abs(librosa.stft(audio, n_fft=N_FFT, hop_length=HOP))
    on = np.full((len(hz), PARTIALS), np.nan)
    between = np.full((len(hz), GAPS), np.nan)
    for t in np.flatnonzero(hz[:spectrum.shape[1]] > 0):
        for k in range(1, PARTIALS + 1):
            if hz[t] * k > SR / 2 - 300:
                break
            on[t, k - 1] = band_peak(spectrum, t, hz[t] * k)
        for k in range(GAPS):
            between[t, k] = band_peak(spectrum, t, hz[t] * (k + 0.5))
    reference = np.nanpercentile(on, 99) + 1e-12
    decibels = lambda x: np.maximum(20 * np.log10(x / reference + 1e-12), FLOOR_DB)
    return decibels(on), decibels(between)


def features(audio, plan):
    """What the fit compares: the typical partial levels overall, early and late
    in a note, and the typical loudness curve of a note's attack and tail."""
    hz, into, past = plan
    levels, between = partial_levels(audio, hz)
    loudness = 10 * np.log10(np.nansum(10 ** (levels / 10), axis=1) + 1e-9)
    held = np.nanmedian(loudness[into >= SHAPE_FRAMES]) if np.any(into >= SHAPE_FRAMES) else np.nanmedian(loudness[into >= 0])

    def median(mask):
        return np.nanmedian(levels[mask], axis=0) if mask.any() else np.full(PARTIALS, np.nan)

    def curve(position):
        return np.array([np.nanmedian(loudness[position == i]) - held if np.any(position == i) else np.nan for i in range(SHAPE_FRAMES)])

    return {"between": np.nanmedian(between[into >= 0], axis=0), "all": median(into >= 0), "early": median((into >= 1) & (into <= 4)), "late": median(into >= SHAPE_FRAMES),
            "attack": np.maximum(curve(into), -40.0), "tail": np.maximum(curve(past), -40.0)}


WEIGHTS = {"between": 1.0, "all": 1.0, "early": 0.5, "late": 0.5, "attack": 0.7, "tail": 0.5}


def distance(target, candidate):
    total = 0.0
    for key, weight in WEIGHTS.items():
        valid = ~np.isnan(target[key]) & ~np.isnan(candidate[key])
        if valid.any():
            total += weight * np.mean(np.abs(target[key][valid] - candidate[key][valid]))
    return total / sum(WEIGHTS.values())


class Problem:
    def __init__(self, base, notes, track, target, plan, seconds, workdir):
        self.base, self.target, self.plan, self.seconds, self.workdir = base, target, plan, seconds, workdir
        self.notes_path = os.path.join(workdir, "notes.txt")
        write_notes(self.notes_path, notes, track)
        self.offset = len(DESCRIBE["common"]) + 2 * (CONSTANTS["kMaxFxParams"] + 3)

    def patch(self, x, osc1):
        values = list(self.base)
        for (name, low, high, step), unit in zip(SEARCH, x):
            value = low + min(1.0, max(0.0, unit)) * (high - low)
            values[self.offset + T[name]] = int(round(value / step) * step)
        values[self.offset + T["Osc1Wave"]], values[self.offset + T["Osc1Mod"]] = osc1
        for name, value in FIXED.items():
            values[self.offset + T[name]] = value
        return values

    def start(self):
        return [min(1.0, max(0.0, (self.base[self.offset + T[name]] - low) / (high - low))) for name, low, high, _ in SEARCH]

    def loss(self, args):
        x, osc1 = args
        stem = os.path.join(self.workdir, f"{os.getpid()}")
        with open(stem + ".txt", "w") as out:
            out.write(" ".join(str(v) for v in self.patch(x, osc1)))
        subprocess.run([RENDER, "render", stem + ".txt", self.notes_path, stem + ".wav", f"{self.seconds:.3f}"], check=True)
        audio = load(stem + ".wav")
        if not np.isfinite(audio).all() or np.max(np.abs(audio)) < 1e-4:
            return 100.0
        prior = PRIOR_DB * float(np.mean((np.clip(x, 0, 1) - np.array(self.start())) ** 2))
        return float(distance(self.target, features(audio, self.plan))) + prior


def search(problem, pool, osc1, start, generations, sigma, seed):
    es = cma.CMAEvolutionStrategy(start, sigma, {"bounds": [0, 1], "popsize": 20, "seed": seed, "verbose": -9})
    for _ in range(generations):
        xs = es.ask()
        es.tell(xs, pool.map(problem.loss, [(x, osc1) for x in xs]))
    return es.result.fbest, list(es.result.xbest)


def main():
    parser = argparse.ArgumentParser()
    parser.add_argument("program")
    parser.add_argument("clip")
    parser.add_argument("--generations", type=int, default=120)
    args = parser.parse_args()
    index = (ord(args.program[0]) - ord("A")) * 64 + (int(args.program[1]) - 1) * 8 + int(args.program[2]) - 1

    audio = load(args.clip)
    notes, track = transcribe(audio)
    if len(notes) < 3:
        sys.exit("too few notes found; is the clip monophonic?")
    base = [int(v) for v in subprocess.run([RENDER, "dump", str(index)], capture_output=True, text=True, check=True).stdout.split()]
    base[P["VoiceMode"]] = 0
    base[P["ArpOn"]] = 0
    plan = frame_plan(notes, track)
    target = features(audio, plan)

    with tempfile.TemporaryDirectory() as workdir, Pool() as pool:
        problem = Problem(base, notes, track, target, plan, len(audio) / SR, workdir)
        standin_osc1 = (base[problem.offset + T["Osc1Wave"]], base[problem.offset + T["Osc1Mod"]])
        before = problem.loss((problem.start(), standin_osc1))
        scouts = sorted((search(problem, pool, osc1, problem.start(), 20, 0.3, 1) + (osc1,) for osc1 in OSC1_CHOICES), key=lambda r: r[0])
        best = min((search(problem, pool, osc1, x, args.generations, 0.15, 2) + (osc1,) for _, x, osc1 in scouts[:2]), key=lambda r: r[0])
        loss, x, osc1 = best
        values = problem.patch(x, osc1)
        for name in ("BendRange", "VibratoInt", "Portamento", "Transpose"):
            values[problem.offset + T[name]] = base[problem.offset + T[name]]

    out = ROOT / "patches/fitted"
    out.mkdir(parents=True, exist_ok=True)
    (out / f"{args.program}.txt").write_text(" ".join(str(v) for v in values) + "\n")
    report = {"program": args.program, "clip": os.path.relpath(args.clip, ROOT), "notes": len(notes),
              "distance_db_standin": round(before, 2), "distance_db_fitted": round(loss, 2),
              "scouts": [{"osc1": list(o), "distance_db": round(d, 2)} for d, _, o in scouts],
              "fitted": {name: values[problem.offset + T[name]] for name, *_ in SEARCH} | {"Osc1Wave": osc1[0], "Osc1Mod": osc1[1]}}
    (out / f"{args.program}.json").write_text(json.dumps(report, indent=2) + "\n")
    print(json.dumps(report))


if __name__ == "__main__":
    main()
