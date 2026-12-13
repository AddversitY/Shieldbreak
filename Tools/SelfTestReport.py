"""Verdict for a full self-test report (Saved/Logs/SelfTest.txt), used by Tools/SelfTest.bat.

Usage: python -I -B SelfTestReport.py <path-to-SelfTest.txt>
Exit 0 and "REPORT=PASS <n> passed, 0 failed" only for a complete, consistent, all-pass report of
the default full suite; otherwise exit 1 and "REPORT=FAIL <reason>". Output never repeats report
text. Stdlib only, Python 3.8+ (Tools/SelfTest.bat runs it with the engine's bundled Python).

Report format (Source/Shieldbreak/Test/ShieldbreakSelfTest.cpp, AShieldbreakSelfTest::Finish):
the lines are joined with "\n" plus a final "\n", and FFileHelper::SaveStringToFile's default
AutoDetect encoding writes plain ASCII, or UTF-16LE with a BOM when any character is non-ASCII.
CRLF line endings (a copy through Git or an editor) are accepted when used consistently.
"""
import re
import sys

MAX_BYTES = 16 * 1024 * 1024

HEADER = re.compile(r"Shieldbreak self-test, [0-9]{4}\.[0-9]{2}\.[0-9]{2}-[0-9]{2}\.[0-9]{2}\.[0-9]{2}")
# Counts are int32 in the game; more than 9 digits is not a real count (and keeps str() bounded).
RESULT = re.compile(r"RESULT (0|[1-9][0-9]{0,8}) passed, (0|[1-9][0-9]{0,8}) failed")
FIRST_SECTION = "-- Settle"
# Added only by the default Slayer suite on the Crucible test arena (ModeTag "Bot", the one that
# writes SelfTest.txt). Map tours, objective modes, -SBPresentationTest and shot modes do not add it.
FULL_SUITE_SECTION = "-- Main menu launch rules"
# BeginPlay's check when -SBTestFilter= is given (filtered runs write SelfTest-Filtered.txt).
FILTER_CHECK = "Requested test filter matches a step"
# Finish() records this global check last, after every step, in every run.
CAMERA_CHECK = "The camera never sits inside a character or draws the viewer's own body"
CAMERA_PASS = "PASS  " + CAMERA_CHECK + "  -- checked every frame"


class Refused(Exception):
    pass


def read_report(path):
    try:
        with open(path, "rb") as f:
            data = f.read(MAX_BYTES + 1)
    except FileNotFoundError:
        raise Refused("report missing")
    except OSError:
        raise Refused("report unreadable (or not a file)")
    if len(data) > MAX_BYTES:
        raise Refused("report larger than %d bytes" % MAX_BYTES)
    return data


def decode(data):
    try:
        if data[:2] == b"\xff\xfe":
            text = data[2:].decode("utf-16-le")
        else:
            text = data.decode("ascii")
    except UnicodeDecodeError:
        raise Refused("report encoding is not what the game writes (ASCII, or UTF-16LE with BOM)")
    if "\x00" in text or "\ufeff" in text:
        raise Refused("report contains NUL or a stray BOM")
    return text


def split_lines(text):
    lines = text.split("\n")
    if lines.pop() != "":
        raise Refused("report does not end with a newline (partial write)")
    if lines and all(ln.endswith("\r") for ln in lines):
        lines = [ln[:-1] for ln in lines]
    for n, ln in enumerate(lines, 1):
        if "\r" in ln:
            raise Refused("stray carriage return on line %d (mixed or broken line endings)" % n)
    return lines


def verdict(lines):
    if not lines or not HEADER.fullmatch(lines[0]):
        raise Refused("line 1 is not the self-test header")
    if len(lines) < 2 or lines[1] != FIRST_SECTION:
        raise Refused("line 2 is not the Settle section")

    m = RESULT.fullmatch(lines[-1])
    if not m:
        raise Refused("last line is not a well-formed RESULT line (partial report or trailing text)")
    passed, failed = int(m.group(1)), int(m.group(2))

    body = lines[1:-1]
    pass_rows = fail_rows = 0
    sections = set()
    for n, ln in enumerate(body, 2):
        if ln.startswith("PASS  "):
            pass_rows += 1
        elif ln.startswith("FAIL  "):
            fail_rows += 1
        elif ln.startswith("-- ") and len(ln) > 3:
            sections.add(ln)
        elif ln.startswith("INFO  "):
            pass
        else:
            raise Refused("line %d is not a PASS/FAIL/INFO row or section" % n)

    if pass_rows != passed or fail_rows != failed:
        raise Refused("RESULT says %d passed, %d failed but the report has %d PASS and %d FAIL rows"
                      % (passed, failed, pass_rows, fail_rows))
    if failed != 0:
        raise Refused("%d checks failed" % failed)
    # Also implied by the camera row below; kept so a zero-check report gets its own message.
    if passed == 0:
        raise Refused("no checks ran")

    # From here every check row is a PASS row.
    if any(ln.startswith("PASS  " + FILTER_CHECK) for ln in body):
        raise Refused("filtered run (-SBTestFilter), not the full suite")
    if FULL_SUITE_SECTION not in sections:
        raise Refused("full-suite section missing (not the default full run)")

    camera = [ln for ln in body if ln.startswith("PASS  " + CAMERA_CHECK)]
    if len(camera) != 1:
        raise Refused("%d final camera checks (expected 1)" % len(camera))
    if body[-1] != CAMERA_PASS:
        raise Refused("final camera check is not the last row before RESULT")
    return passed


def main(argv):
    if len(argv) != 2:
        print("REPORT=FAIL usage: SelfTestReport.py <SelfTest.txt>")
        return 1
    try:
        passed = verdict(split_lines(decode(read_report(argv[1]))))
    except Refused as e:
        print("REPORT=FAIL %s" % e)
        return 1
    print("REPORT=PASS %d passed, 0 failed" % passed)
    return 0


if __name__ == "__main__":
    sys.exit(main(sys.argv))
