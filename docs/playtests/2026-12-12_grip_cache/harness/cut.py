"""Cut FPistolGrip + MeasurePistolGrip verbatim from ShieldbreakBodyAnimator.cpp by text anchors.

Usage: python3 -I cut.py <ShieldbreakBodyAnimator.cpp> <out.inc>
Start: the doc comment line of struct FPistolGrip. End: the first line that is exactly a tab and "}" after the
MeasurePistolGrip signature (the function's closing brace). Exits 1 if an anchor is missing or ambiguous.
"""
import sys

src, out = sys.argv[1], sys.argv[2]
lines = open(src, encoding="utf-8", newline="").read().replace("\r\n", "\n").split("\n")
starts = [i for i, l in enumerate(lines) if l.strip().startswith("/** The pistol grip in the gun mesh's own space")]
sigs = [i for i, l in enumerate(lines) if l.strip() == "const FPistolGrip& MeasurePistolGrip(UStaticMeshComponent* Gun)"]
if len(starts) != 1 or len(sigs) != 1 or sigs[0] < starts[0]:
    sys.exit(f"anchor error: starts={starts} sigs={sigs}")
end = next((i for i in range(sigs[0] + 1, len(lines)) if lines[i] == "\t}"), None)
if end is None:
    sys.exit("end anchor missing")
body = lines[starts[0]:end + 1]
open(out, "w", encoding="utf-8").write(f"// cut from {src} lines {starts[0] + 1}-{end + 1}\n" + "\n".join(body) + "\n")
print(f"cut {src} lines {starts[0] + 1}-{end + 1} ({len(body)} lines) -> {out}")
