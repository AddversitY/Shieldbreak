"""Cut the "Firing FPS (20 s)" report verbatim out of ShieldbreakImpactFXShots.cpp for the offline harness.

usage: python3 -I cut_impact.py <ShieldbreakSelfTest.h> <ShieldbreakImpactFXShots.cpp> <out_dir>

Writes <out_dir>/members_gen.inc (the header's own declarations of Value0/Value1/FpsStart*) and
<out_dir>/site_gen.inc (Begin_impact() / Report_impact() member functions whose bodies are the
source's own statements: the Begin assignments that read the frame counter or the clock, and the
report from 'const double|float Seconds =' through the FPS Lines.Add(...) statement).
Exits 3 if any anchor or statement is missing, so a renamed or restructured site cannot silently
drop out of the test.
"""
import re
import sys

ANCHOR = 'TEXT("Firing FPS (20 s)")'
MEMBER_RE = re.compile(r"^\s*(float|double|uint64)\s+(Value0|Value1|FpsStart\w*)\s*=\s*[^;]*;")
STEP_END_RE = re.compile(r"^\s*\}, \d+(\.\d*)?f \}\);")
REPORT_START_RE = re.compile(r"^\s*const (double|float) Seconds = ")


def die(msg):
    print("CUT ERROR: " + msg)
    sys.exit(3)


def main():
    header_path, cpp_path, out_dir = sys.argv[1:4]
    header = open(header_path, encoding="utf-8").read().replace("\r\n", "\n").split("\n")
    cpp = open(cpp_path, encoding="utf-8").read().replace("\r\n", "\n").split("\n")

    members = []
    for line in header:
        m = MEMBER_RE.match(line)
        if m:
            members.append((m.group(2), line.strip()))
    names = [n for n, _ in members]
    if "Value0" not in names or "Value1" not in names:
        die("Value0/Value1 declarations not found in header")
    begin_re = re.compile(r"(?<![\w.>])(" + "|".join(map(re.escape, names)) + r")\s*=\s*([^;=][^;]*);")

    starts = [i for i, l in enumerate(cpp) if ANCHOR in l]
    if len(starts) != 1:
        die("anchor found %d times" % len(starts))
    i0 = starts[0]
    i1 = next((i for i in range(i0, min(i0 + 200, len(cpp))) if STEP_END_RE.match(cpp[i])), None)
    if i1 is None:
        die("step end not found")
    block = cpp[i0:i1 + 1]

    begin = []
    for line in block:
        for m in begin_re.finditer(line):
            if "GFrameCounter" in m.group(2) or "FPlatformTime::Seconds()" in m.group(2):
                begin.append("%s = %s;" % (m.group(1), m.group(2).strip()))
    if len(begin) != 2:
        die("expected 2 begin assignments, got %r" % begin)

    r0 = next((k for k, l in enumerate(block) if REPORT_START_RE.match(l)), None)
    if r0 is None:
        die("report start not found")
    report = []
    depth = None
    for line in block[r0:]:
        report.append(line.rstrip())
        if depth is None and "Lines.Add(" in line:
            depth = 0
            line = line[line.index("Lines.Add("):]
        if depth is not None:
            depth += line.count("(") - line.count(")")
            if depth <= 0:
                break
    else:
        die("Lines.Add end not found")
    text = "\n".join(report)
    if "firing FPS" not in text or "sb.ImpactFX" not in text:
        die("report has no firing FPS line")

    with open(out_dir + "/members_gen.inc", "w", encoding="utf-8") as f:
        for _, decl in members:
            f.write("\t" + decl + "\n")
    with open(out_dir + "/site_gen.inc", "w", encoding="utf-8") as f:
        f.write("\t// impact: cut from %s, step at line %d\n" % (cpp_path, i0 + 1))
        f.write("\tvoid Begin_impact()\n\t{\n")
        for s in begin:
            f.write("\t\t" + s + "\n")
        f.write("\t}\n\tvoid Report_impact()\n\t{\n")
        for s in report:
            f.write(s + "\n")
        f.write("\t}\n")
    print("cut %d members %s; begin %s; report %d lines from step line %d" % (len(members), names, begin, len(report), i0 + 1))


if __name__ == "__main__":
    main()
