"""Build the fitted patches named in patches/approved.txt into
src/model/FittedPrograms.inc, so they ship as the factory programs. A program
goes on that list once someone has listened and agreed it beats the stand-in.
Run after editing the list, then rebuild."""
from pathlib import Path

ROOT = Path(__file__).resolve().parents[2]
lines = []
approved = (ROOT / "patches/approved.txt").read_text().split()
for name in sorted(approved):
    path = ROOT / "patches/fitted" / f"{name}.txt"
    index = (ord(name[0]) - ord("A")) * 64 + (int(name[1]) - 1) * 8 + int(name[2]) - 1
    lines.append(f"{{ {index}, {{ {', '.join(path.read_text().split())} }} }},   // {name}")
(ROOT / "src/model/FittedPrograms.inc").write_text("\n".join(lines) + "\n")
print(f"{len(lines)} fitted programs embedded")
