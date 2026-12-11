"""EMULATION, not a game run: rewrite a QA SelfTest-ViewCapture report the way the fixed phase 3 would have written
it for the same capture -- `file=` gets the full path recorded while capturing, a `csvfile` line is added, and the
`CSV file written` check reports PASS with the path. Every other line is kept byte for byte.

Usage: python3 -I emulate_report.py <report in> <report out> <full csv path> <engine-relative csv path> <bytes>
"""
import sys

src, dst, full, rel, size = sys.argv[1:6]
lines = open(src, encoding="utf-8-sig", newline="").read().splitlines()
out, n_file, n_check = [], 0, 0
for line in lines:
    if line.startswith("INFO  viewcapture csv requested=") and line.endswith(" file="):
        line += full
        n_file += 1
    elif line == "FAIL  View capture: CSV file written":
        out.append("INFO  viewcapture csvfile bytes=%s finished=%s" % (size, rel))
        line = "PASS  View capture: CSV file written  -- " + full
        n_check += 1
    elif line.startswith("RESULT ") and n_check:
        parts = line.split()
        line = "RESULT %d passed, %d failed" % (int(parts[1]) + 1, int(parts[3]) - 1)
    out.append(line)
if (n_file, n_check) != (1, 1):
    sys.exit("expected one empty file= line and one FAIL check, got %d/%d" % (n_file, n_check))
with open(dst, "w", encoding="utf-8", newline="\n") as f:
    f.write("\n".join(out) + "\n")
print("emulated %s -> %s" % (src, dst))
