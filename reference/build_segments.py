#!/usr/bin/env python3
"""Build a per-preset timestamp table from the microKORG XL+ demo videos.

Usage (from ./reference, with the venv python):
    .venv/bin/python build_segments.py              # frames -> OCR -> CSV + SUMMARY.md
    .venv/bin/python build_segments.py --spotcheck  # also save 10 mid-segment frames
"""
from __future__ import annotations

import argparse
import csv
import json
import random
import re
import shutil
import subprocess
from difflib import SequenceMatcher
from collections import Counter, defaultdict
from dataclasses import dataclass
from multiprocessing import Pool
from pathlib import Path

ROOT = Path(__file__).resolve().parent
VIDEOS = ROOT / "videos"
FRAMES = ROOT / "frames"
SPOTCHECK = ROOT / "spotcheck"
SEGMENTS_CSV = ROOT / "preset_segments.csv"
PROGRAM_LIST_CSV = ROOT / "program_list.csv"
SUMMARY_MD = ROOT / "SUMMARY.md"

FPS = 2
MIN_SEGMENT_S = 1.5
GAP_REPORT_S = 20
TOTAL_PROGRAMS = 128
CAPTION_MAX_X = 0.6
ROW_TOLERANCE = 0.08

NAME_MATCH_RATIO = 0.7
NAME_MAX_CHARS = 12

BAR_SYMBOL = r"[|!\[\]/\\:;¦_,.\-]"
CAPTION_RE = re.compile(
    rf"(?<![A-Za-z0-9])([AB])\s?([1-8])\s?([1-8])\s*(?:{BAR_SYMBOL}\s*|[Il1]\s+)?(\S.*)$"
)
NAME_CHARS_RE = re.compile(r"[^A-Z0-9 .\-&'+#!?/*]")


def ffmpeg_bin() -> str:
    found = shutil.which("ffmpeg")
    if found:
        return found
    import imageio_ffmpeg

    return imageio_ffmpeg.get_ffmpeg_exe()


def extract_frames(video: Path, out_dir: Path) -> list[Path]:
    out_dir.mkdir(parents=True, exist_ok=True)
    existing = sorted(out_dir.glob("*.jpg"))
    if existing:
        return existing
    subprocess.run(
        [
            ffmpeg_bin(), "-hide_banner", "-loglevel", "error", "-i", str(video),
            "-vf", f"fps={FPS},crop=iw:ih/3:0:2*ih/3",
            "-q:v", "3", str(out_dir / "%06d.jpg"),
        ],
        check=True,
    )
    return sorted(out_dir.glob("*.jpg"))


def ocr_frame(path: str) -> list[list]:
    from ocrmac import ocrmac

    results = ocrmac.OCR(
        path, recognition_level="accurate", language_preference=["en-US"]
    ).recognize()
    return [[text, conf, list(bbox)] for text, conf, bbox in results]


def ocr_frames(frames: list[Path], cache: Path) -> list[list]:
    if cache.exists():
        cached = json.loads(cache.read_text())
        if len(cached) == len(frames):
            return cached
    with Pool(4) as pool:
        results = pool.map(ocr_frame, [str(f) for f in frames], chunksize=16)
    cache.write_text(json.dumps(results))
    return results


def rows_of_text(items: list[list]) -> list[tuple[str, float]]:
    left = [i for i in items if i[2][0] <= CAPTION_MAX_X]
    left.sort(key=lambda i: -i[2][1])
    rows: list[list[list]] = []
    for item in left:
        if rows and abs(rows[-1][0][2][1] - item[2][1]) <= ROW_TOLERANCE:
            rows[-1].append(item)
        else:
            rows.append([item])
    joined = []
    for row in rows:
        row.sort(key=lambda i: i[2][0])
        joined.append(
            (" ".join(i[0] for i in row), sum(i[1] for i in row) / len(row))
        )
    return joined


def clean_name(raw: str) -> str:
    name = NAME_CHARS_RE.sub("", raw.upper()).strip().lstrip(" -.!/*").rstrip(" -.")
    return name[:NAME_MAX_CHARS].strip()


@dataclass
class Reading:
    program: str | None
    name: str
    conf: float
    raw: str


def parse_frame(items: list[list]) -> Reading:
    rows = rows_of_text(items)
    for text, conf in rows:
        match = CAPTION_RE.search(text.strip())
        if not match:
            continue
        name = clean_name(match.group(4))
        if name:
            return Reading(
                f"{match.group(1)}{match.group(2)}{match.group(3)}", name, conf, text
            )
    return Reading(None, "", 0.0, " / ".join(t for t, _ in rows))


def smooth(programs: list[str | None]) -> list[str | None]:
    out = list(programs)
    for i in range(1, len(programs) - 1):
        if programs[i - 1] == programs[i + 1] != programs[i]:
            out[i] = programs[i - 1]
    return out


def build_segments(index: str, video_id: str, readings: list[Reading]) -> list[dict]:
    programs = smooth([r.program for r in readings])
    segments = []
    start = 0
    for i in range(1, len(programs) + 1):
        if i < len(programs) and programs[i] == programs[start]:
            continue
        program = programs[start]
        duration = (i - start) / FPS
        if program and duration >= MIN_SEGMENT_S:
            agreeing = [r for r in readings[start:i] if r.program == program]
            names = Counter(r.name for r in agreeing)
            name, name_votes = names.most_common(1)[0]
            mean_conf = sum(r.conf for r in agreeing) / len(agreeing)
            confidence = mean_conf * (name_votes / (i - start))
            segments.append(
                {
                    "playlist_index": index,
                    "video_id": video_id,
                    "start_s": f"{start / FPS:.1f}",
                    "end_s": f"{i / FPS:.1f}",
                    "program": program,
                    "name_ocr": name,
                    "frames_seen": len(agreeing),
                    "confidence": f"{confidence:.3f}",
                }
            )
        start = i
    return segments


def caption_gaps(segments: list[dict], duration_s: float) -> list[tuple[float, float]]:
    gaps = []
    cursor = 0.0
    for seg in segments:
        if float(seg["start_s"]) - cursor > GAP_REPORT_S:
            gaps.append((cursor, float(seg["start_s"])))
        cursor = float(seg["end_s"])
    if duration_s - cursor > GAP_REPORT_S:
        gaps.append((cursor, duration_s))
    return gaps


def load_program_list() -> dict[str, dict]:
    if not PROGRAM_LIST_CSV.exists():
        return {}
    with PROGRAM_LIST_CSV.open(newline="") as fh:
        return {row["program"]: row for row in csv.DictReader(fh)}


def normalise(name: str) -> str:
    return re.sub(r"\s+", "", name.upper())


def check_name(program: str, name_ocr: str, official: dict[str, dict]) -> tuple[str, str]:
    """Return (name_check, program_by_name) for one segment against the official list."""
    ocr = normalise(name_ocr)
    ratios = {
        p: SequenceMatcher(None, ocr, normalise(row["name"])).ratio()
        for p, row in official.items()
    }
    best = max(ratios, key=ratios.get)
    own = ratios.get(program, 0.0)
    if own == 1.0:
        return "match", program
    if own >= NAME_MATCH_RATIO and own >= ratios[best] - 0.05:
        return "close", program
    if ratios[best] >= NAME_MATCH_RATIO:
        return "conflict", best
    return "unknown", ""


def fmt_time(seconds: float) -> str:
    return f"{int(seconds // 60)}:{seconds % 60:04.1f}"


def write_csv(segments: list[dict], official: dict[str, dict]) -> None:
    fields = [
        "playlist_index", "video_id", "start_s", "end_s",
        "program", "name_ocr", "frames_seen", "confidence",
    ]
    if official:
        fields += ["name_official", "name_check", "program_by_name"]
        for seg in segments:
            seg["name_official"] = official.get(seg["program"], {}).get("name", "")
            seg["name_check"], seg["program_by_name"] = check_name(
                seg["program"], seg["name_ocr"], official
            )
    with SEGMENTS_CSV.open("w", newline="") as fh:
        writer = csv.DictWriter(fh, fieldnames=fields)
        writer.writeheader()
        writer.writerows(segments)


def write_summary(per_video: list[dict], segments: list[dict], official: dict) -> None:
    lines = ["# Preset segment summary", ""]
    lines += [
        f"OCR: Apple Vision via ocrmac (accurate), {FPS} frames/s, lower third of frame.",
        "",
        "## Per-video segments",
        "",
        "| # | video id | duration | frames | frames with caption | segments | distinct programs |",
        "|---|---|---|---|---|---|---|",
    ]
    for v in per_video:
        lines.append(
            f"| {v['index']} | {v['video_id']} | {fmt_time(v['duration'])} | {v['frames']} "
            f"| {v['parsed']} ({v['parsed'] / max(v['frames'], 1):.0%}) | {v['segments']} | {v['distinct']} |"
        )

    programs = sorted({s["program"] for s in segments})
    lines += ["", f"## Distinct programs found: {len(programs)} of {TOTAL_PROGRAMS}", "", ", ".join(programs) or "none"]

    spellings = defaultdict(Counter)
    videos_by_program = defaultdict(set)
    for s in segments:
        spellings[s["program"]][s["name_ocr"]] += 1
        videos_by_program[s["program"]].add(s["playlist_index"])

    lines += ["", "## Programs with more than one name spelling", ""]
    multi = {p: c for p, c in spellings.items() if len(c) > 1}
    lines += [
        f"- {p}: " + ", ".join(f"`{n}` x{k}" for n, k in c.most_common())
        for p, c in sorted(multi.items())
    ] or ["none"]

    lines += ["", "## Programs seen in more than one video", ""]
    shared = {p: v for p, v in videos_by_program.items() if len(v) > 1}
    lines += [
        f"- {p} ({spellings[p].most_common(1)[0][0]}): videos {', '.join(sorted(v))}"
        for p, v in sorted(shared.items())
    ] or ["none"]

    lines += ["", f"## Stretches longer than {GAP_REPORT_S} s with no caption", ""]
    gap_lines = [
        f"- video {v['index']} ({v['video_id']}): {fmt_time(a)} to {fmt_time(b)} ({b - a:.0f} s)"
        for v in per_video
        for a, b in v["gaps"]
    ]
    lines += gap_lines or ["none"]

    lines += ["", "## Videos with no captions or a different caption format", ""]
    odd = []
    for v in per_video:
        if v["segments"] == 0:
            odd.append(f"- video {v['index']} ({v['video_id']}): no caption segments found")
        elif v["parsed"] / max(v["frames"], 1) < 0.5:
            odd.append(
                f"- video {v['index']} ({v['video_id']}): only {v['parsed'] / v['frames']:.0%} of frames "
                "parsed; most common unparsed text: "
                + "; ".join(f"`{t}` x{k}" for t, k in v["unparsed"][:5])
            )
    lines += odd or ["none"]

    if official:
        lines += [
            "",
            "## OCR name differs from official name",
            "",
            "`close` = same preset, spelling differs (OCR slip or the video's own caption spelling). "
            "`conflict` = the captioned name belongs to a different official program, "
            "so the caption number is probably wrong; `program_by_name` in the CSV gives the likely program.",
            "",
        ]
        diffs = [
            f"- [{s['name_check']}] video {s['playlist_index']} {fmt_time(float(s['start_s']))} {s['program']}: "
            f"OCR `{s['name_ocr']}` vs official `{s['name_official'] or '(not in list)'}`"
            + (
                f" -> name matches {s['program_by_name']} `{official[s['program_by_name']]['name']}`"
                if s["name_check"] == "conflict"
                else ""
            )
            for s in segments
            if s["name_check"] != "match"
        ]
        lines += diffs or ["none"]

        def is_vocoder(row: dict) -> bool:
            return "VOCODER" in " ".join(row.values()).upper()

        seen = {s["program_by_name"] or s["program"] for s in segments}
        lines += [
            "",
            f"Distinct programs after correcting conflicts by name: {len(seen)} of {TOTAL_PROGRAMS}",
            "",
            "## Official non-vocoder programs never seen in any video",
            "",
        ]
        missing = [
            f"- {p} {row['name']} ({row.get('category', '')})"
            for p, row in sorted(official.items())
            if p not in seen and not is_vocoder(row)
        ]
        lines += missing or ["none"]

        vocoder = sorted(p for p, row in official.items() if is_vocoder(row))
        digit8 = sorted(p for p in official if p[2] == "8")
        lines += [
            "",
            "## Are the second-digit-8 programs the vocoder programs?",
            "",
            f"- Programs marked vocoder in the official list: {', '.join(vocoder) or 'none'}",
            f"- Programs with second digit 8: {', '.join(digit8)}",
            f"- Sets identical: {'yes' if vocoder == digit8 else 'no'}",
        ]

    SUMMARY_MD.write_text("\n".join(lines) + "\n")


def spotcheck(segments: list[dict], count: int = 10) -> None:
    SPOTCHECK.mkdir(exist_ok=True)
    for old in SPOTCHECK.glob("*.jpg"):
        old.unlink()
    picks = random.Random(20261205).sample(segments, min(count, len(segments)))
    for seg in picks:
        middle = (float(seg["start_s"]) + float(seg["end_s"])) / 2
        video = VIDEOS / f"{seg['playlist_index']}_{seg['video_id']}.mp4"
        out = SPOTCHECK / (
            f"{seg['playlist_index']}_{seg['video_id']}_{middle:07.1f}s_{seg['program']}.jpg"
        )
        subprocess.run(
            [
                ffmpeg_bin(), "-hide_banner", "-loglevel", "error", "-y",
                "-ss", f"{middle:.2f}", "-i", str(video), "-frames:v", "1", "-q:v", "3", str(out),
            ],
            check=True,
        )
        print(f"spotcheck {out.name}: CSV says {seg['program']} | {seg['name_ocr']}")


def main() -> None:
    parser = argparse.ArgumentParser(description=__doc__)
    parser.add_argument("--spotcheck", action="store_true")
    args = parser.parse_args()

    all_segments: list[dict] = []
    per_video: list[dict] = []
    for video in sorted(VIDEOS.glob("[0-9][0-9]_*.mp4")):
        index, video_id = video.stem.split("_", 1)
        frame_dir = FRAMES / video.stem
        frames = extract_frames(video, frame_dir)
        readings = [parse_frame(items) for items in ocr_frames(frames, frame_dir / "ocr.json")]
        segments = build_segments(index, video_id, readings)
        duration = len(frames) / FPS
        unparsed = Counter(r.raw for r in readings if not r.program and r.raw)
        per_video.append(
            {
                "index": index,
                "video_id": video_id,
                "duration": duration,
                "frames": len(frames),
                "parsed": sum(1 for r in readings if r.program),
                "segments": len(segments),
                "distinct": len({s["program"] for s in segments}),
                "gaps": caption_gaps(segments, duration),
                "unparsed": unparsed.most_common(8),
            }
        )
        all_segments += segments
        print(f"{video.stem}: {len(frames)} frames, {len(segments)} segments")

    official = load_program_list()
    write_csv(all_segments, official)
    write_summary(per_video, all_segments, official)
    print(f"{len(all_segments)} segments, {len({s['program'] for s in all_segments})} distinct programs")
    if args.spotcheck:
        spotcheck(all_segments)


if __name__ == "__main__":
    main()
