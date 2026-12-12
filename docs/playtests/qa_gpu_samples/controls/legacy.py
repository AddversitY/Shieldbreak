"""Legacy typeperf parse/judge, cut verbatim (CR stripped) from the Keel #76 supervisor.

Source (read-only, never executed): .../20261212-071704-485435/supervisor.py
sha256 ee30ccb44595c0a8b1566e4aea06bf24ea6276be6f5de96f4629d49105438a84,
lines 28-35 (parse inside sample()) and line 55 (external GPU check in
quiet_validate()). The cut lives in legacy_cut.txt; its sha256 is pinned below
and, when the source file is reachable, re-derived from it.
"""
import csv, hashlib, io, os, re, textwrap

HERE = os.path.dirname(os.path.abspath(__file__))
CUT = os.path.join(HERE, "legacy_cut.txt")
CUT_SHA256 = "8fdbe0117068620a9b44de9525fcfa47bbf19afae31158185f56faaf51790464"
SOURCE = ("/mnt/c/Users/addve/Documents/ChatGPT/Shieldbreak-qa-c91559e/Saved/QA/"
          "c91559ef1c7d29367ad0064d3cd1bf9396abd9c8/20261212-071704-485435/supervisor.py")
SOURCE_SHA256 = "ee30ccb44595c0a8b1566e4aea06bf24ea6276be6f5de96f4629d49105438a84"


def check_cut():
    data = open(CUT, "rb").read()
    assert hashlib.sha256(data).hexdigest() == CUT_SHA256, "legacy_cut.txt changed"
    if os.path.exists(SOURCE):
        src = open(SOURCE, "rb").read()
        assert hashlib.sha256(src).hexdigest() == SOURCE_SHA256, "reference supervisor changed"
        lines = src.replace(b"\r", b"").split(b"\n")
        assert b"\n".join(lines[27:35] + [lines[54]]) + b"\n" == data, "cut differs from source lines 28-35,55"
        return "cut verified against source"
    return "cut verified by pinned hash only (source not reachable)"


def _build():
    lines = open(CUT, encoding="ascii").read().splitlines()
    parse = textwrap.dedent("\n".join(lines[:8]))
    judge = textwrap.dedent(lines[8])
    body = ("def legacy(text, own_pid=None):\n" + textwrap.indent(parse, "    ") +
            "\n    row={'external_gpu':ext}\n" + textwrap.indent(judge, "    ") + "\n    return ext\n")
    ns = dict(csv=csv, io=io, re=re)
    exec(compile(body, CUT, "exec"), ns)
    return ns["legacy"]


_legacy = _build()


def legacy_verdict(text, own_pid=None):
    """QUIET/BUSY from the legacy code, else INVALID(msg) or BLANK(exception type) when it raised."""
    try:
        _legacy(text, own_pid)
        return "QUIET", ""
    except RuntimeError as e:
        if str(e) == "external GPU engine above 10 percent":
            return "BUSY", str(e)
        return ("INVALID", str(e)) if str(e) else ("BLANK", type(e).__name__)
    except Exception as e:  # noqa: BLE001 - mirror what the supervisor's except BaseException saw
        return ("INVALID", f"{type(e).__name__}: {e}") if str(e) else ("BLANK", type(e).__name__)
