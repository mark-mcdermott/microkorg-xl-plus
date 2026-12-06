"""Add playing-context columns to preset_segments.csv and separation_report.csv.

The same program appears in several videos played in different roles (a bass
patch played high as a lead, or with the arpeggiator switched on). Run after
build_segments.py and separate.py:  .venv/bin/python -I add_context.py
"""
import csv, sys
from pathlib import Path
HERE = Path(__file__).resolve().parent
CAT = {"1": "poly", "2": "bass", "3": "lead", "4": "arp", "5": "pad", "6": "keys", "7": "fx", "8": "vocoder"}

def context(idx, start, prog):
    """Return (context, arp_forced, role_matches_category)."""
    cat = CAT[prog[2]]
    i = int(idx)
    if i == 3:
        if start < 204: return "lead category demo", False, cat == "lead"
        if start < 797: return "played as a lead, with bend/mod", False, cat == "lead"
        if start < 945: return "played as a lead, no bend/mod", False, cat == "lead"
        return "cosmic chaos outro", False, False
    if i == 4: return "played as a lead (top 10)", False, cat == "lead"
    if i == 8:
        if start < 327: return "arp/motion category demo", False, cat == "arp"
        return "arpeggiator switched on by player", True, False
    fixed = {1: ("vintage keys demo", "keys"), 2: ("poly/keys demo", None), 6: ("bass demo", "bass"),
             7: ("pad/strings demo", "pad"), 9: ("clav demo", "keys"), 10: ("fx/hits demo", "fx"),
             11: ("piano demo", "keys"), 12: ("rhodes demo", "keys"), 13: ("wurly demo", "keys"),
             14: ("single-preset noodle", None), 15: ("single-preset noodle", None)}
    name, want = fixed[i]
    if i == 2: ok = cat in ("poly", "keys")
    elif want is None: ok = True
    else: ok = cat == want
    return name, False, ok

def patch(fname, progcol):
    p = HERE / fname
    rows = list(csv.DictReader(p.open(newline="")))
    fields = [f for f in rows[0].keys() if f not in ("context", "arp_forced", "native_role")] + ["context", "arp_forced", "native_role"]
    for r in rows:
        c, a, n = context(r["playlist_index"], float(r["start_s"]), r[progcol])
        r["context"], r["arp_forced"], r["native_role"] = c, str(a), str(n)
    with p.open("w", newline="") as f:
        w = csv.DictWriter(f, fieldnames=fields); w.writeheader(); w.writerows(rows)
    return rows

patch("preset_segments.csv", "program_by_name")
rows = patch("separation_report.csv", "program")
rank = {"good": 0, "usable": 1, "poor": 2}
best, nonnative = {}, []
for r in rows:
    key = (r["native_role"] != "True", rank[r["grade"]], -float(r["duration_s"]))
    if r["program"] not in best or key < best[r["program"]][0]:
        best[r["program"]] = (key, r)
lines = ["", "## Preferred clip per program (native role first)", "",
         "A clip is native when the video plays the preset in its own category and the arpeggiator is as stored.",
         "", "| program | name | clip | context | native | grade |", "|---|---|---|---|---|---|"]
for prog in sorted(best):
    r = best[prog][1]
    lines.append(f"| {prog} | {r['name_official']} | {r['clip_synth']} | {r['context']} | {r['native_role']} | {r['grade']} |")
    if r["native_role"] != "True": nonnative.append(f"{prog} {r['name_official']}")
lines += ["", f"Programs with no native-role clip ({len(nonnative)}): " + ", ".join(nonnative), ""]
s = HERE / "SUMMARY.md"
text = s.read_text()
mark = "\n## Preferred clip per program (native role first)"
if mark in text: text = text[:text.index(mark)]
s.write_text(text.rstrip("\n") + "\n" + "\n".join(lines))
n = sum(r["native_role"] == "True" for r in rows); a = sum(r["arp_forced"] == "True" for r in rows)
print(f"segments {len(rows)} native {n} arp_forced {a} programs {len(best)} no-native {len(nonnative)}")
print("no native:", ", ".join(nonnative))
for prog in ("A12", "B52", "A14"): print(prog, best[prog][1]["clip_synth"], best[prog][1]["context"], best[prog][1]["grade"])
cats = {}
for prog, (k, r) in best.items():
    if prog[2] == "8": continue
    c = cats.setdefault((r["native_role"], r["grade"]), 0); cats[(r["native_role"], r["grade"])] = c + 1
print(sorted(cats.items()))
