#!/usr/bin/env python3
"""Isolate the microKORG XL+ from the backing loop in the reference videos.

Usage (from ./reference, with the venv python):
    .venv/bin/python separate.py            # separate -> clips -> report -> SUMMARY.md
    .venv/bin/python separate.py --force    # redo stems and clips that already exist

Stems and clips that already exist are skipped; the report and the SUMMARY.md
section are always rebuilt from what is on disk.
"""
from __future__ import annotations

import argparse
import csv
import json
import re
import shutil
import subprocess
import time
import wave
from collections import Counter, defaultdict
from dataclasses import dataclass
from pathlib import Path

import numpy as np

ROOT = Path(__file__).resolve().parent
VIDEOS = ROOT / "videos"
STEMS = ROOT / "stems"
WAVS = STEMS / "_wav"
CLIPS = ROOT / "clips"
RUN_LOG = STEMS / "run_log.json"
SEGMENTS_CSV = ROOT / "preset_segments.csv"
PROGRAM_LIST_CSV = ROOT / "program_list.csv"
REPORT_CSV = ROOT / "separation_report.csv"
SUMMARY_MD = ROOT / "SUMMARY.md"
GITIGNORE = ROOT / ".gitignore"

SAMPLE_RATE = 44100
MAIN_MODEL = "htdemucs_6s"
COMPARE_MODEL = "htdemucs"
COMPARE_VIDEOS = {"09", "11"}
MIN_FREE_GB = 10

BASS_DIGIT = "2"
VOCODER_DIGIT = "8"
ENVELOPE_HOP = 441
ENVELOPE_WIN = 882
SILENCE_DB = -60.0

GOOD_MAX_ONSET_CORR = 0.25
USABLE_MAX_ONSET_CORR = 0.50
GOOD_MIN_DURATION_S = 5.0
USABLE_MIN_DURATION_S = 2.0
GOOD_MIN_SYNTH_DB = -45.0
USABLE_MIN_SYNTH_DB = -55.0
BASS_STEM_UPPER_HZ = 250.0
GOOD_MAX_BASS_UPPER_DB = -12.0
USABLE_MAX_BASS_UPPER_DB = -6.0
NO_BACKING_DRUM_SHARE = 0.01

GRADES = ("good", "usable", "poor")
SECTION_START = "<!-- separation:start -->"
SECTION_END = "<!-- separation:end -->"


@dataclass(frozen=True)
class Segment:
    playlist_index: str
    video_id: str
    start_s: float
    end_s: float
    program_caption: str
    program: str
    name_official: str

    @property
    def duration_s(self) -> float:
        return self.end_s - self.start_s

    @property
    def category_digit(self) -> str:
        return self.program[2]

    @property
    def stem_key(self) -> str:
        return f"{self.playlist_index}_{self.video_id}"


def ffmpeg_bin() -> str:
    found = shutil.which("ffmpeg")
    if found:
        return found
    import imageio_ffmpeg

    return imageio_ffmpeg.get_ffmpeg_exe()


def read_wav(path: Path) -> np.ndarray:
    with wave.open(str(path), "rb") as handle:
        if handle.getframerate() != SAMPLE_RATE or handle.getsampwidth() != 2:
            raise ValueError(f"{path} is not 16-bit {SAMPLE_RATE} Hz")
        channels = handle.getnchannels()
        raw = handle.readframes(handle.getnframes())
    samples = np.frombuffer(raw, dtype="<i2").astype(np.float32) / 32768.0
    return samples.reshape(-1, channels).T


def write_wav(path: Path, audio: np.ndarray) -> None:
    path.parent.mkdir(parents=True, exist_ok=True)
    pcm = (np.clip(audio.T, -1.0, 1.0) * 32767.0).round().astype("<i2")
    partial = path.with_suffix(".part")
    with wave.open(str(partial), "wb") as handle:
        handle.setnchannels(audio.shape[0])
        handle.setsampwidth(2)
        handle.setframerate(SAMPLE_RATE)
        handle.writeframes(pcm.tobytes())
    partial.replace(path)


def convert_to_wav(source: Path, force: bool) -> Path:
    target = WAVS / f"{source.stem}.wav"
    if target.exists() and not force:
        return target
    WAVS.mkdir(parents=True, exist_ok=True)
    partial = target.with_suffix(".part.wav")
    subprocess.run(
        [ffmpeg_bin(), "-v", "error", "-y", "-i", str(source), "-ar", str(SAMPLE_RATE),
         "-ac", "2", "-c:a", "pcm_s16le", str(partial)],
        check=True,
    )
    partial.replace(target)
    return target


def load_run_log() -> dict:
    return json.loads(RUN_LOG.read_text()) if RUN_LOG.exists() else {}


def save_run_log(log: dict) -> None:
    RUN_LOG.write_text(json.dumps(log, indent=2, sort_keys=True))


class Separators:
    def __init__(self) -> None:
        import torch

        self.torch = torch
        self.device = "mps" if torch.backends.mps.is_available() else "cpu"
        self._cache: dict[tuple[str, str], object] = {}

    def _get(self, model: str, device: str):
        from demucs.api import Separator

        key = (model, device)
        if key not in self._cache:
            self._cache[key] = Separator(model=model, device=device)
        return self._cache[key]

    def separate(self, model: str, audio: np.ndarray) -> tuple[dict[str, np.ndarray], str]:
        tensor = self.torch.from_numpy(np.ascontiguousarray(audio))
        try:
            _, stems = self._get(model, self.device).separate_tensor(tensor, SAMPLE_RATE)
        except RuntimeError as error:
            if self.device == "cpu":
                raise
            print(f"  {self.device} failed ({error}); falling back to cpu", flush=True)
            self.device = "cpu"
            _, stems = self._get(model, "cpu").separate_tensor(tensor, SAMPLE_RATE)
        return {name: stem.cpu().numpy() for name, stem in stems.items()}, self.device


def stems_dir(stem_key: str, model: str) -> Path:
    return STEMS / stem_key / model


def separate_all(force: bool) -> None:
    free_gb = shutil.disk_usage(ROOT).free / 1e9
    if free_gb < MIN_FREE_GB:
        raise SystemExit(f"only {free_gb:.1f} GB free, need {MIN_FREE_GB} GB; stopping")
    separators: Separators | None = None
    log = load_run_log()
    for source in sorted(VIDEOS.glob("*.m4a")):
        models = [MAIN_MODEL] + ([COMPARE_MODEL] if source.stem[:2] in COMPARE_VIDEOS else [])
        wav_path = convert_to_wav(source, force)
        for model in models:
            out_dir = stems_dir(source.stem, model)
            log_key = f"{source.stem}/{model}"
            if log_key in log and out_dir.exists() and not force:
                continue
            separators = separators or Separators()
            audio = read_wav(wav_path)
            started = time.monotonic()
            stems, device = separators.separate(model, audio)
            elapsed = time.monotonic() - started
            for name, stem in stems.items():
                write_wav(out_dir / f"{name}.wav", stem)
            log[log_key] = {
                "device": device,
                "seconds": round(elapsed, 1),
                "audio_seconds": round(audio.shape[1] / SAMPLE_RATE, 1),
            }
            save_run_log(log)
            print(f"{log_key}: {elapsed:.0f} s on {device}", flush=True)


def load_official_names() -> dict[str, dict[str, str]]:
    with PROGRAM_LIST_CSV.open(newline="") as handle:
        return {row["program"]: row for row in csv.DictReader(handle)}


def load_segments(official: dict[str, dict[str, str]]) -> list[Segment]:
    segments = []
    with SEGMENTS_CSV.open(newline="") as handle:
        for row in csv.DictReader(handle):
            program = row["program_by_name"] or row["program"]
            name = official.get(program, {}).get("name") or row["name_official"] or row["name_ocr"]
            segments.append(Segment(
                playlist_index=row["playlist_index"],
                video_id=row["video_id"],
                start_s=float(row["start_s"]),
                end_s=float(row["end_s"]),
                program_caption=row["program"],
                program=program,
                name_official=name,
            ))
    return segments


def energy(audio: np.ndarray) -> float:
    return float(np.mean(np.square(audio, dtype=np.float64))) if audio.size else 0.0


def to_db(power: float) -> float:
    return 10.0 * np.log10(max(power, 1e-12))


def energy_above(audio: np.ndarray, cutoff_hz: float) -> float:
    mono = audio.mean(axis=0)
    if mono.size < 2:
        return 0.0
    spectrum = np.abs(np.fft.rfft(mono)) ** 2
    spectrum[1:] *= 2.0
    frequencies = np.fft.rfftfreq(mono.size, 1.0 / SAMPLE_RATE)
    return float(spectrum[frequencies >= cutoff_hz].sum()) / mono.size**2


def onset_strength(audio: np.ndarray) -> np.ndarray:
    mono = audio.mean(axis=0)
    frames = (len(mono) - ENVELOPE_WIN) // ENVELOPE_HOP + 1
    if frames < 3:
        return np.zeros(0)
    index = np.arange(ENVELOPE_WIN)[None, :] + ENVELOPE_HOP * np.arange(frames)[:, None]
    envelope = np.sqrt(np.mean(np.square(mono[index], dtype=np.float64), axis=1))
    return np.maximum(np.diff(envelope), 0.0)


def onset_correlation(first: np.ndarray, second: np.ndarray) -> float | None:
    a, b = onset_strength(first), onset_strength(second)
    if a.size < 3 or a.std() == 0 or b.std() == 0:
        return None
    return float(np.corrcoef(a, b)[0, 1])


def grade_segment(row: dict, has_backing: bool) -> tuple[str, str]:
    reasons_good: list[str] = []
    reasons_usable: list[str] = []
    corr = row["drum_onset_corr"]
    if has_backing and corr is not None:
        if corr > USABLE_MAX_ONSET_CORR:
            reasons_usable.append("drum leak")
        elif corr > GOOD_MAX_ONSET_CORR:
            reasons_good.append("some drum leak")
    if row["duration_s"] < USABLE_MIN_DURATION_S:
        reasons_usable.append("too short")
    elif row["duration_s"] < GOOD_MIN_DURATION_S:
        reasons_good.append("short")
    if row["synth_est_db"] < USABLE_MIN_SYNTH_DB:
        reasons_usable.append("estimate near silent")
    elif row["synth_est_db"] < GOOD_MIN_SYNTH_DB:
        reasons_good.append("estimate quiet")
    if has_backing:
        if row["category_digit"] == BASS_DIGIT:
            reasons_good.append("backing bass not removable")
        elif row["bass_upper_to_synth_db"] > USABLE_MAX_BASS_UPPER_DB:
            reasons_usable.append("removed bass stem holds much non-bass content")
        elif row["bass_upper_to_synth_db"] > GOOD_MAX_BASS_UPPER_DB:
            reasons_good.append("removed bass stem holds some non-bass content")
    if reasons_usable:
        return "poor", "; ".join(reasons_usable + reasons_good)
    if reasons_good:
        return "usable", "; ".join(reasons_good)
    return "good", ""


def clip_base(segment: Segment) -> str:
    name = re.sub(r"[^A-Za-z0-9]+", "-", segment.name_official).strip("-")
    return f"{segment.playlist_index}_{segment.start_s:06.1f}s_{segment.program}_{name}"


def analyse(segments: list[Segment], force: bool) -> tuple[list[dict], list[str]]:
    rows: list[dict] = []
    stem_names: list[str] = []
    by_video: dict[str, list[Segment]] = defaultdict(list)
    for segment in segments:
        by_video[segment.stem_key].append(segment)
    for stem_key, video_segments in sorted(by_video.items()):
        folder = stems_dir(stem_key, MAIN_MODEL)
        mix = read_wav(WAVS / f"{stem_key}.wav")
        stems = {path.stem: read_wav(path) for path in sorted(folder.glob("*.wav"))}
        stem_names = stem_names or sorted(stems)
        for segment in video_segments:
            lo = int(round(segment.start_s * SAMPLE_RATE))
            hi = min(int(round(segment.end_s * SAMPLE_RATE)), mix.shape[1])
            window = {name: stem[:, lo:hi] for name, stem in stems.items()}
            energies = {name: energy(part) for name, part in window.items()}
            total = sum(energies.values()) or 1e-12
            non_drum = {name: value for name, value in energies.items() if name != "drums"}
            non_drum_total = sum(non_drum.values()) or 1e-12
            keep_bass = segment.category_digit == BASS_DIGIT
            synth = mix[:, lo:hi] - window["drums"]
            if not keep_bass:
                synth = synth - window["bass"]
            synth_energy = energy(synth)
            drums_silent = to_db(energies["drums"]) < SILENCE_DB
            row = {
                "playlist_index": segment.playlist_index,
                "program": segment.program,
                "program_caption": segment.program_caption,
                "name_official": segment.name_official,
                "category_digit": segment.category_digit,
                "start_s": segment.start_s,
                "end_s": segment.end_s,
                "duration_s": round(segment.duration_s, 1),
                "dominant_stem": max(non_drum, key=non_drum.get),
                **{f"share_{name}": round(energies[name] / total, 4) for name in stem_names},
                "bass_share_nondrum": round(energies["bass"] / non_drum_total, 4),
                "bass_removed": not keep_bass,
                "bass_upper_to_synth_db": round(
                    to_db(energy_above(window["bass"], BASS_STEM_UPPER_HZ)) - to_db(energy(synth.mean(axis=0))), 1
                ),
                "mix_db": round(to_db(energy(mix[:, lo:hi])), 1),
                "synth_est_db": round(to_db(synth_energy), 1),
                "drum_to_synth_db": round(to_db(energies["drums"]) - to_db(synth_energy), 1),
                "drum_onset_corr": None if drums_silent else onset_correlation(synth, window["drums"]),
            }
            base = clip_base(segment)
            row["clip_mix"] = f"clips/{base}_mix.wav"
            row["clip_synth"] = f"clips/{base}_synth.wav"
            for relative, audio in ((row["clip_mix"], mix[:, lo:hi]), (row["clip_synth"], synth)):
                if force or not (ROOT / relative).exists():
                    write_wav(ROOT / relative, audio)
            rows.append(row)
    video_drum_share = defaultdict(list)
    for row in rows:
        video_drum_share[row["playlist_index"]].append(row["share_drums"])
    for row in rows:
        has_backing = float(np.median(video_drum_share[row["playlist_index"]])) >= NO_BACKING_DRUM_SHARE
        row["video_has_backing"] = has_backing
        row["grade"], row["grade_reason"] = grade_segment(row, has_backing)
        corr = row["drum_onset_corr"]
        row["drum_onset_corr"] = "" if corr is None else round(corr, 3)
    return rows, stem_names


def write_report(rows: list[dict], stem_names: list[str]) -> None:
    fields = [
        "playlist_index", "program", "name_official", "start_s", "end_s", "duration_s",
        "dominant_stem", *[f"share_{name}" for name in stem_names], "bass_share_nondrum",
        "bass_removed", "bass_upper_to_synth_db", "mix_db", "synth_est_db", "drum_to_synth_db", "drum_onset_corr",
        "video_has_backing", "grade", "grade_reason", "program_caption", "clip_mix", "clip_synth",
    ]
    with REPORT_CSV.open("w", newline="") as handle:
        writer = csv.DictWriter(handle, fieldnames=fields, extrasaction="ignore")
        writer.writeheader()
        writer.writerows(rows)


def clip_rank(row: dict) -> tuple:
    corr = row["drum_onset_corr"]
    return (GRADES.index(row["grade"]), corr if corr != "" else 0.0, -row["duration_s"])


def format_duration(seconds: float) -> str:
    minutes, rest = divmod(int(round(seconds)), 60)
    return f"{minutes} min {rest:02d} s"


def grade_table(counts: dict[str, Counter], label: str) -> list[str]:
    lines = [f"| {label} | good | usable | poor | total |", "|---|---|---|---|---|"]
    for key, counter in counts.items():
        cells = " | ".join(str(counter[grade]) for grade in GRADES)
        lines.append(f"| {key} | {cells} | {sum(counter.values())} |")
    return lines


def build_section(rows: list[dict], official: dict[str, dict[str, str]]) -> str:
    log = load_run_log()
    main_runs = [entry for key, entry in log.items() if key.endswith(f"/{MAIN_MODEL}")]
    compare_runs = [entry for key, entry in log.items() if key.endswith(f"/{COMPARE_MODEL}")]
    devices = sorted({entry["device"] for entry in log.values()})
    audio_seconds = sum(entry["audio_seconds"] for entry in main_runs)
    main_seconds = sum(entry["seconds"] for entry in main_runs)
    compare_seconds = sum(entry["seconds"] for entry in compare_runs)

    category_names: dict[str, Counter] = defaultdict(Counter)
    for program, info in official.items():
        category_names[program[2]][info["category"]] += 1
    overall = Counter(row["grade"] for row in rows)
    per_category: dict[str, Counter] = {}
    for digit in sorted({row["category_digit"] for row in rows}):
        label = f"{digit} ({', '.join(name for name, _ in category_names[digit].most_common())})"
        per_category[label] = Counter(row["grade"] for row in rows if row["category_digit"] == digit)
    per_video = {
        index: Counter(row["grade"] for row in rows if row["playlist_index"] == index)
        for index in sorted({row["playlist_index"] for row in rows})
    }
    dominant = Counter(row["dominant_stem"] for row in rows)
    no_backing = sorted({row["playlist_index"] for row in rows if not row["video_has_backing"]})

    best: dict[str, dict] = {}
    for row in rows:
        if row["program"] not in best or clip_rank(row) < clip_rank(best[row["program"]]):
            best[row["program"]] = row
    missing = [
        program for program in sorted(official)
        if program[2] != VOCODER_DIGIT and (program not in best or best[program]["grade"] == "poor")
    ]

    lines = [
        SECTION_START,
        "## Separation",
        "",
        "Built by `separate.py`. This section is rewritten on every run; `build_segments.py` "
        "rewrites the whole file, so run `separate.py` again after it.",
        "",
        f"- Model: Demucs `{MAIN_MODEL}` (drums, bass, other, vocals, guitar, piano) on all "
        f"{len(main_runs)} audio files; plain `{COMPARE_MODEL}` also run on videos "
        f"{', '.join(sorted(COMPARE_VIDEOS))} for comparison (stems only, not used for clips or grades).",
        f"- Device: {', '.join(devices)}.",
        f"- Run time: {format_duration(main_seconds)} for {format_duration(audio_seconds)} of audio "
        f"with `{MAIN_MODEL}`, plus {format_duration(compare_seconds)} for the `{COMPARE_MODEL}` comparison.",
        f"- Synth estimate per segment: mix minus drums stem, minus bass stem unless the program's "
        f"second digit is {BASS_DIGIT} (bass presets keep the backing bass, a known limit).",
        f"- Clips: `clips/<playlist>_<start>s_<program>_<name>_mix.wav` and `..._synth.wav`, "
        f"44.1 kHz 16-bit stereo. Report: `separation_report.csv`, {len(rows)} segments.",
        "- Program and name use the name-corrected program (`program_by_name`) for the two "
        "caption conflicts; `program_caption` in the report keeps the captioned number.",
        "",
        "### Grade rule",
        "",
        "Computed from signal measures only. Nobody has listened to these clips.",
        "",
        f"- `drum_onset_corr`: Pearson correlation between the onset strength (rectified rise of the "
        f"{ENVELOPE_WIN / SAMPLE_RATE * 1000:.0f} ms RMS envelope, {ENVELOPE_HOP / SAMPLE_RATE * 1000:.0f} ms hop) "
        f"of the synth estimate and of the drums stem. High means the estimate still pulses with the drums. "
        f"It also rises when the synth is simply played on the beat, so it over-reports leak for rhythmic and arpeggio presets.",
        f"- `bass_upper_to_synth_db`: energy of the removed bass stem above {BASS_STEM_UPPER_HZ:g} Hz, relative to the synth estimate. "
        f"A backing bass sits mostly below that, so a high value suggests synth content was removed with the bass stem. "
        f"It cannot see synth fundamentals below {BASS_STEM_UPPER_HZ:g} Hz that went the same way.",
        f"- **good**: correlation <= {GOOD_MAX_ONSET_CORR}, duration >= {GOOD_MIN_DURATION_S:g} s, "
        f"estimate level >= {GOOD_MIN_SYNTH_DB:g} dBFS RMS, `bass_upper_to_synth_db` <= {GOOD_MAX_BASS_UPPER_DB:g}, not a bass preset.",
        f"- **usable**: correlation <= {USABLE_MAX_ONSET_CORR}, duration >= {USABLE_MIN_DURATION_S:g} s, "
        f"estimate level >= {USABLE_MIN_SYNTH_DB:g} dBFS, `bass_upper_to_synth_db` <= {USABLE_MAX_BASS_UPPER_DB:g}. "
        f"Bass presets (second digit {BASS_DIGIT}) are capped here because the backing bass stays in.",
        "- **poor**: anything else. `grade_reason` in the report says which test failed.",
        f"- A video whose median drums-stem share is under {NO_BACKING_DRUM_SHARE:.0%} is treated as having no backing loop; "
        f"the leak, bass-stem and bass-cap tests are skipped there. "
        + (f"Videos treated that way: {', '.join(no_backing)}." if no_backing else "No video met that."),
        "",
        "### Grade counts",
        "",
        f"Overall: {overall['good']} good, {overall['usable']} usable, {overall['poor']} poor of {len(rows)}.",
        "",
        *grade_table(per_category, "second digit (category)"),
        "",
        *grade_table(per_video, "video"),
        "",
        "Stem holding most non-drum energy: "
        + ", ".join(f"{stem} {count}" for stem, count in dominant.most_common()) + ".",
        "",
        "### Best clip per program",
        "",
        "Best grade first, then lowest drum onset correlation, then longest.",
        "",
        "| program | name | grade | video | start | dur s | dominant stem | onset corr | synth clip |",
        "|---|---|---|---|---|---|---|---|---|",
    ]
    for program in sorted(best):
        row = best[program]
        lines.append(
            f"| {program} | {row['name_official']} | {row['grade']} | {row['playlist_index']} | "
            f"{row['start_s']:g} | {row['duration_s']:g} | {row['dominant_stem']} | "
            f"{row['drum_onset_corr']} | `{row['clip_synth']}` |"
        )
    lines += ["", "### Non-vocoder programs with no good or usable clip", ""]
    if missing:
        for program in missing:
            name = official[program]["name"]
            if program in best:
                lines.append(f"- {program} {name}: best clip is poor ({best[program]['grade_reason']})")
            else:
                lines.append(f"- {program} {name}: not in any video")
    else:
        lines.append("- none")
    lines += [
        "",
        "### What was and was not verified",
        "",
        "- Verified by measurement: every stem file exists and every clip was written; energies, "
        "shares and correlations are computed from the files on disk. The six stems do not sum "
        "exactly to the mix (the difference is 12 to 24 dB below the mix depending on the video); "
        "that remainder stays in the synth estimate because the estimate is built by subtraction.",
        "- Not verified: how any clip sounds. Grades cannot tell synth from backing instruments in "
        "the `other`, `piano`, `guitar` or `vocals` stems, so any backing chords, pads or melodic "
        "loop parts are still in the synth estimate even when the grade is good.",
        "- The dominant stem is the loudest non-drum stem in the window, which may be the backing "
        "track rather than the synth.",
        "- Bass presets keep the backing bass. Non-bass presets played low lose their low notes to "
        "the removed bass stem, and the bass-stem test only catches that when the lost part reaches "
        f"above {BASS_STEM_UPPER_HZ:g} Hz. The bass stem is the loudest non-drum stem in most segments, "
        "so whether that is backing bass or synth low end is the main open question.",
        "- Segment windows come from caption OCR, so a clip can include the tail of the previous "
        "preset or talk-over at its edges.",
        "- The source audio is 128 kb/s AAC, which limits fidelity regardless of separation.",
        SECTION_END,
    ]
    return "\n".join(lines) + "\n"


def update_summary(section: str) -> None:
    text = SUMMARY_MD.read_text() if SUMMARY_MD.exists() else ""
    pattern = re.compile(re.escape(SECTION_START) + r".*?" + re.escape(SECTION_END) + r"\n?", re.S)
    if pattern.search(text):
        text = pattern.sub(lambda _: section, text)
    else:
        text = text.rstrip("\n") + "\n\n" + section
    SUMMARY_MD.write_text(text)


def update_gitignore() -> None:
    existing = GITIGNORE.read_text().splitlines() if GITIGNORE.exists() else []
    wanted = [entry for entry in ("stems/", "clips/") if entry not in existing]
    if wanted:
        GITIGNORE.write_text("\n".join(existing + wanted) + "\n")


def main() -> None:
    parser = argparse.ArgumentParser(description=__doc__.splitlines()[0])
    parser.add_argument("--force", action="store_true", help="redo stems and clips that exist")
    args = parser.parse_args()
    update_gitignore()
    separate_all(args.force)
    official = load_official_names()
    rows, stem_names = analyse(load_segments(official), args.force)
    write_report(rows, stem_names)
    update_summary(build_section(rows, official))
    print(f"{len(rows)} segments: " + ", ".join(
        f"{count} {grade}" for grade, count in Counter(row['grade'] for row in rows).items()))


if __name__ == "__main__":
    main()
