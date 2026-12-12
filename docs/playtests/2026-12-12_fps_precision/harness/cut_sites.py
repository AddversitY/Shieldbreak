"""Cut the four aggregate-FPS sites verbatim out of ShieldbreakSelfTest.cpp/.h for the offline harness.

usage: python3 -I cut_sites.py <ShieldbreakSelfTest.h> <ShieldbreakSelfTest.cpp> <out_dir>

Writes <out_dir>/members_gen.inc (the header's own declarations of the FPS start state) and
<out_dir>/sites_gen.inc (Begin_<site>() / Report_<site>() member functions whose bodies are the
source's own statements). Exits 3 if any anchor or statement is missing, so a renamed or
restructured site cannot silently drop out of the test.
"""
import re
import sys

SITES = [
    # (id, anchor text)
    ("bot", 'TEXT("Bot match sanity (75 s)")'),
    ("look", "auto LookFPS = [this](const FString& What)"),
    ("fixed", 'TEXT("Fixed-view FPS (20 s)")'),
    ("fp", 'TEXT("First-person fixed-view FPS (20 s)")'),
]
MEMBER_RE = re.compile(r"^\s*(float|double|uint64)\s+(Value0|Value1|FpsStart\w*)\s*=\s*[^;]*;")
STEP_END_RE = re.compile(r"^\s*\}, \d+(\.\d*)?f \}\);")
REPORT_START_RE = re.compile(r"^\s*const (double|float) (Seconds|RealSeconds) = ")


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

    out_sites = []
    for site, anchor in SITES:
        starts = [i for i, l in enumerate(cpp) if anchor in l]
        if len(starts) != 1:
            die("%s: anchor found %d times" % (site, len(starts)))
        i0 = starts[0]
        i1 = next((i for i in range(i0, min(i0 + 400, len(cpp))) if STEP_END_RE.match(cpp[i])), None)
        if i1 is None:
            die("%s: step end not found" % site)
        block = cpp[i0:i1 + 1]

        # Begin: every assignment to an FPS-state member whose value reads the frame counter or the clock.
        begin = []
        for line in block:
            for m in begin_re.finditer(line):
                if "GFrameCounter" in m.group(2) or "FPlatformTime::Seconds()" in m.group(2):
                    begin.append("%s = %s;" % (m.group(1), m.group(2).strip()))
        if len(begin) != 2:
            die("%s: expected 2 begin assignments, got %r" % (site, begin))

        # Report: from 'const double|float Seconds/RealSeconds =' through the FPS Lines.Add(...) statement.
        r0 = next((k for k, l in enumerate(block) if REPORT_START_RE.match(l)), None)
        if r0 is None:
            die("%s: report start not found" % site)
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
            die("%s: Lines.Add end not found" % site)
        if "FPS" not in "\n".join(report):
            die("%s: report has no FPS line" % site)
        out_sites.append((site, begin, report, i0 + 1))

    with open(out_dir + "/members_gen.inc", "w", encoding="utf-8") as f:
        for _, decl in members:
            f.write("\t" + decl + "\n")
    with open(out_dir + "/sites_gen.inc", "w", encoding="utf-8") as f:
        for site, begin, report, line_no in out_sites:
            f.write("\t// %s: cut from %s near line %d\n" % (site, cpp_path, line_no))
            f.write("\tvoid Begin_%s()\n\t{\n" % site)
            for s in begin:
                f.write("\t\t" + s + "\n")
            f.write("\t}\n")
            f.write("\tvoid Report_%s()\n\t{\n" % site)
            for s in report:
                f.write(s + "\n")
            f.write("\t}\n")
    print("cut %d members %s; sites %s" % (len(members), names, [s[0] for s in out_sites]))


if __name__ == "__main__":
    main()
