#!/usr/bin/env python3
"""Extract the Program List from the microKORG XL+ Owner's Manual into program_list.csv.

Usage (from ./reference): .venv/bin/python -I build_program_list.py
"""
from __future__ import annotations

import csv
import re
from collections import defaultdict
from pathlib import Path

import pdfplumber

ROOT = Path(__file__).resolve().parent
MANUAL = ROOT / "docs" / "microKORG_XL_plus_OM_E1.pdf"
OUT = ROOT / "program_list.csv"
PROGRAM_RE = re.compile(r"^[AB][1-8][1-8]$")
COLUMNS = ["program", "name", "genre", "category", "arpeggio"]
HEADER_WORDS = ["No.", "Program", "Genre", "Category", "Arpeggio"]
LINE_TOLERANCE = 3


def header_groups(words: list[dict]) -> list[list[float]]:
    """Return the x0 of each column header, once per side-by-side table on the page."""
    groups = []
    for no in (w for w in words if w["text"] == "No."):
        same_line = [
            w for w in words
            if abs(w["top"] - no["top"]) < LINE_TOLERANCE and w["x0"] >= no["x0"]
        ]
        same_line.sort(key=lambda w: w["x0"])
        xs = []
        for label in HEADER_WORDS:
            hit = next((w for w in same_line if w["text"] == label and w["x0"] not in xs), None)
            if hit is None:
                break
            xs.append(hit["x0"])
            same_line = [w for w in same_line if w["x0"] > hit["x0"]]
        if len(xs) == len(HEADER_WORDS):
            groups.append(xs)
    return groups


def rows_on_page(page) -> list[dict]:
    words = page.extract_words(keep_blank_chars=False, x_tolerance=1.5)
    groups = sorted(header_groups(words), key=lambda xs: xs[0])
    rows = []
    for g, xs in enumerate(groups):
        right_edge = groups[g + 1][0] - 2 if g + 1 < len(groups) else page.width
        table_words = [w for w in words if xs[0] - 2 <= w["x0"] < right_edge]
        lines = defaultdict(list)
        for w in table_words:
            lines[round(w["top"] / LINE_TOLERANCE)].append(w)
        for line in lines.values():
            line.sort(key=lambda w: w["x0"])
            if not PROGRAM_RE.match(line[0]["text"]):
                continue
            cells = [[] for _ in COLUMNS]
            for w in line:
                column = max(i for i, x in enumerate(xs) if w["x0"] >= x - 2)
                cells[column].append(w["text"])
            rows.append(dict(zip(COLUMNS, (" ".join(c) for c in cells))))
    return rows


def main() -> None:
    rows = []
    with pdfplumber.open(MANUAL) as pdf:
        for page in pdf.pages:
            text = page.extract_text() or ""
            if "Program Name" in text and "Category" in text:
                rows += rows_on_page(page)
    rows.sort(key=lambda r: r["program"])
    with OUT.open("w", newline="") as fh:
        writer = csv.DictWriter(fh, fieldnames=COLUMNS)
        writer.writeheader()
        writer.writerows(rows)

    expected = {f"{b}{i}{j}" for b in "AB" for i in range(1, 9) for j in range(1, 9)}
    found = [r["program"] for r in rows]
    print(f"{len(rows)} rows, {len(set(found))} distinct")
    print("missing:", sorted(expected - set(found)) or "none")
    print("duplicates:", sorted({p for p in found if found.count(p) > 1}) or "none")
    print("empty cells:", [r["program"] for r in rows if not all(r.values())] or "none")
    print("names over 8 chars:", [(r["program"], r["name"]) for r in rows if len(r["name"]) > 8] or "none")


if __name__ == "__main__":
    main()
