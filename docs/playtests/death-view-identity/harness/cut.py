"""Cut the death-camera code out of a ShieldbreakSelfTest.cpp verbatim.

usage: python3 -I -B cut.py <ShieldbreakSelfTest.cpp> <out_dir>

Writes <out_dir>/steps.inc (the three death-camera steps, from the "Death camera" banner up to the
"Controller aim assist" banner) and <out_dir>/helper.inc (ShieldbreakSelfTestPrivate::IsOwnDeathView,
empty when the source has none, as at the base). Prints line ranges and sha256 so the evaluated code
is traceable to the exact source bytes.
"""
import hashlib
import pathlib
import sys

STEPS_BEGIN = "\t// ---- Death camera: killed from the front"
STEPS_END = "\t// ---- Controller aim assist"
HELPER_SIG = "\tbool IsOwnDeathView("


def one(lines, prefix):
    hits = [i for i, line in enumerate(lines) if line.startswith(prefix)]
    if len(hits) > 1:
        sys.exit(f"cut: {prefix!r} matched {len(hits)} lines")
    return hits[0] if hits else None


def main():
    src, out = pathlib.Path(sys.argv[1]), pathlib.Path(sys.argv[2])
    data = src.read_bytes()
    text = data.decode("utf-8")
    if "\r" in text:
        sys.exit("cut: expected LF source")
    lines = text.split("\n")
    b, e = one(lines, STEPS_BEGIN), one(lines, STEPS_END)
    if b is None or e is None or e <= b:
        sys.exit("cut: step anchors missing")
    steps = "\n".join(lines[b:e]) + "\n"
    h = one(lines, HELPER_SIG)
    helper = ""
    hrange = "none"
    if h is not None:
        end = next(i for i in range(h + 1, len(lines)) if lines[i] == "\t}")
        helper = "\n".join(lines[h:end + 1]) + "\n"
        hrange = f"{h + 1}-{end + 1}"
    out.mkdir(parents=True, exist_ok=True)
    (out / "steps.inc").write_text(steps, encoding="utf-8")
    (out / "helper.inc").write_text(helper, encoding="utf-8")
    print(f"source {src} sha256 {hashlib.sha256(data).hexdigest()}")
    print(f"steps lines {b + 1}-{e} sha256 {hashlib.sha256(steps.encode()).hexdigest()}")
    print(f"helper lines {hrange} sha256 {hashlib.sha256(helper.encode()).hexdigest()}")


if __name__ == "__main__":
    main()
