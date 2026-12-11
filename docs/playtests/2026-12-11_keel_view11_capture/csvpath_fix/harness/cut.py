"""Cut WrittenCsvProblem + LastCsvLine (and the Instrumentation constant) verbatim out of
ShieldbreakViewCapture.cpp by text anchors. Usage: python3 -I cut.py <ShieldbreakViewCapture.cpp> <out.inc>"""
import sys

src = open(sys.argv[1], encoding="utf-8", newline="").read().replace("\r\n", "\n").split("\n")


def one(prefix):
    hits = [i for i, line in enumerate(src) if line.startswith(prefix)]
    if len(hits) != 1:
        sys.exit("anchor %r matched %d times" % (prefix, len(hits)))
    return hits[0]


inst = one("\tconst TCHAR* const Instrumentation = ")
start = one("\t * Empty when the profile on disk is the one this capture asked for") - 1
end = one("\tstruct FState")
assert src[start] == "\t/**", src[start]
body = [src[inst], ""] + src[start:end]
with open(sys.argv[2], "w", encoding="utf-8") as f:
    f.write("// cut from %s lines %d and %d-%d\n" % (sys.argv[1].split("/")[-1], inst + 1, start + 1, end))
    f.write("namespace ShieldbreakViewCapturePrivate\n{\n" + "\n".join(body) + "\n}\n")
print("cut lines %d, %d-%d" % (inst + 1, start + 1, end))
