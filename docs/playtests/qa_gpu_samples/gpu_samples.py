"""QA-only, removable GPU-engine load adapter (stdlib only, no resident process).

Replaces fragile typeperf CSV parses and long-running Get-Counter streams used by
QA supervisors. Each sample is one bounded PowerShell ``Get-Counter`` call. The
wildcard is re-enumerated on every call, so a child launched later does appear.
Each call returns structured per-instance readings (instance, value, status)
with an explicit timestamp. Every snapshot and every window gets one verdict:

  QUIET    all readings valid, owner attributed when required, gate not exceeded   exit 0
  INVALID  telemetry cannot be trusted (fail closed; not a load claim)              exit 2
  BUSY     valid telemetry exceeds the gate                                         exit 3

INVALID takes precedence over BUSY. Busy readings inside an invalid snapshot are
still reported in ``busy_evidence``. Nothing defaults to quiet. Missing, short,
malformed, unknown, nonfinite, negative, >100, failed-status, duplicate, stale,
out-of-order, gapped, empty, owner-only and unattributed data are INVALID.
Windows that are reversed or contain no in-window sample are INVALID too.

Scored windows versus passive diagnostics (lead/QA #84): a window ``finish()`` is
QUIET or BUSY only when demonstrable provider intervals cover every instant of
[start, end]. An interval is demonstrable only for an sb-gpu-sample/2 sample whose
interval_start_utc equals the timestamp of the immediately preceding received
sample of the same query (seq + 1). Point readings (sb-gpu-sample/1, which the
single-shot Get-Counter collector emits) never establish what interval they
measured, so scoring is refused for them: the window is INVALID and the
per-sample results remain available under ``passive`` as diagnostics only.
External instances must stay continuous across each interval unless the
provider's independent live_pids list proves the process exited.

Gates are fixed, and the caller must pick one (no thresholds are configurable):
  keel  any single external engine instance > 10 %  (Keel supervisor quiet_validate)
  grip  math.fsum of all external engine instances > 10 %  (Grip run80 gpu_row)

Only the exact integer PID of a genuine live child (``OwnedChild`` wraps a
``subprocess.Popen`` started here and still running) is excluded in a scored
window, and only while ``poll() is None`` before and after collection
(``Monitor.sample``). A PID passed to ``Monitor.add`` or read from a journal is
caller-asserted: it never makes a window scoreable. With ``require_owner=True``
the PID must appear in every sample. An owned child that is missing from the
counters (startup, frozen instance set, or wrong PID) is INVALID, never a pass.
"""
import base64
import datetime as _dt
import hashlib
import json
import math
import os
import re
import subprocess
import sys
from fractions import Fraction

SCHEMA = "sb-gpu-sample/1"   # point readings from the single-shot collector (passive only)
SCHEMA2 = "sb-gpu-sample/2"  # interval-proving provider contract (no real collector yet)
LIMIT = 10.0  # percent; shared by both gates, applied per engine (keel) or to the sum (grip)
GATES = {"keel": "external engine instance > 10%", "grip": "sum of external engine instances > 10%"}
QUIET, BUSY, INVALID = "QUIET", "BUSY", "INVALID"
EXIT = {QUIET: 0, INVALID: 2, BUSY: 3}
# PDH_CSTATUS_VALID_DATA (0) and PDH_CSTATUS_NEW_DATA (1) are the only success codes.
OK_STATUS = (0, 1)
INSTANCE_RE = re.compile(
    r"pid_(0|[1-9][0-9]{0,9})_luid_0x[0-9a-f]{8}_0x[0-9a-f]{8}_phys_([0-9]+)_eng_([0-9]+)_engtype_([^\\()\x00-\x1f]*)",
    re.I)
VALUE_RE = re.compile(r"[0-9]+(\.[0-9]+)?([eE][-+]?[0-9]+)?")
QUERY_RE = re.compile(r"[A-Za-z0-9][A-Za-z0-9_.-]{7,63}")
PATH_SUFFIX = ")\\utilization percentage"
PATH_PREFIX = "\\gpu engine("
RAW_CAP = 4 * 1024 * 1024
LIVE_CHILD, ASSERTED = "live-child", "asserted"
JOURNAL_KEYS = {"start": {"kind", "utc", "gate", "require_owner"},
                "sample": {"kind", "received_utc", "own_pid", "own_alive", "collector_error", "raw"},
                "end": {"kind", "utc"}}

# One bounded sample per call: the wildcard is re-enumerated each time (no
# stream opened before launch). Host stripped from paths; values formatted
# invariantly as strings so NaN/Infinity/culture commas are judged here.
PS_SCRIPT = r"""$ErrorActionPreference='Stop'
$inv=[Globalization.CultureInfo]::InvariantCulture
$s=@(Get-Counter -Counter '\GPU Engine(*)\Utilization Percentage' -SampleInterval 1 -MaxSamples 1)
if($s.Count -ne 1){throw ('Get-Counter returned ' + $s.Count + ' sample sets')}
$r=@(foreach($c in $s[0].CounterSamples){[pscustomobject]@{path=($c.Path -replace '^\\\\[^\\]*','');instance=$c.InstanceName;value=$c.CookedValue.ToString('R',$inv);status=[int64]$c.Status}})
[pscustomobject]@{schema='sb-gpu-sample/1';timestamp_utc=$s[0].Timestamp.ToUniversalTime().ToString('o');collected_utc=[DateTime]::UtcNow.ToString('o');count=$r.Count;readings=$r}|ConvertTo-Json -Depth 3 -Compress
"""
POWERSHELL = r"C:\Windows\System32\WindowsPowerShell\v1.0\powershell.exe"


def powershell_argv(exe=POWERSHELL):
    # -EncodedCommand (UTF-16LE base64) keeps the script immune to command-line quoting.
    enc = base64.b64encode(PS_SCRIPT.encode("utf-16-le")).decode("ascii")
    return [exe, "-NoLogo", "-NoProfile", "-NonInteractive", "-ExecutionPolicy", "Bypass", "-EncodedCommand", enc]


def utc_now():
    return _dt.datetime.now(_dt.timezone.utc)


_EPOCH = _dt.datetime(1970, 1, 1, tzinfo=_dt.timezone.utc)
_US = _dt.timedelta(microseconds=1)
TICKS_PER_S = 10_000_000  # .NET 100 ns ticks


class UtcTicks(_dt.datetime):
    """A UTC datetime that keeps the seventh fractional digit of a .NET 'o' timestamp
    (one 100 ns tick below datetime's microsecond). Equality, ordering, hashing,
    isoformat and +/- timedelta are exact at 100 ns; a tick is never rounded away.
    Comparison decisions in this module use ``_ticks``/``_span`` (exact integers and
    fractions). Subtracting two datetimes still yields a microsecond timedelta, so it is
    used only for display, never for a decision."""
    tick = 0  # 0..9

    @classmethod
    def _of(cls, d, tick):
        r = cls(d.year, d.month, d.day, d.hour, d.minute, d.second, d.microsecond, d.tzinfo, fold=d.fold)
        r.tick = tick
        return r

    def _cmp(self, other, op):
        if not isinstance(other, _dt.datetime) or other.utcoffset() is None:
            return NotImplemented  # naive or foreign: let datetime decide (False / TypeError)
        return op(_ticks(self), _ticks(other))

    def __eq__(self, o): return self._cmp(o, lambda a, b: a == b)
    def __ne__(self, o): return self._cmp(o, lambda a, b: a != b)
    def __lt__(self, o): return self._cmp(o, lambda a, b: a < b)
    def __le__(self, o): return self._cmp(o, lambda a, b: a <= b)
    def __gt__(self, o): return self._cmp(o, lambda a, b: a > b)
    def __ge__(self, o): return self._cmp(o, lambda a, b: a >= b)

    def __hash__(self):
        base = _dt.datetime.__hash__(self)
        return hash((base, self.tick)) if self.tick else base

    def __add__(self, other):
        r = _dt.datetime.__add__(self, other)
        return r if r is NotImplemented else UtcTicks._of(r, self.tick)
    __radd__ = __add__

    def __sub__(self, other):
        if isinstance(other, _dt.timedelta):
            return UtcTicks._of(_dt.datetime.__sub__(self, other), self.tick)
        return _dt.datetime.__sub__(self, other)

    def isoformat(self, sep="T", timespec="auto"):
        if not self.tick or timespec != "auto":
            return _dt.datetime.isoformat(self, sep, timespec)
        s = _dt.datetime.isoformat(self, sep, "microseconds")
        return f"{s[:-6]}{self.tick}{s[-6:]}"  # always UTC here: insert the tick before '+00:00'

    def __str__(self):
        return self.isoformat(" ")

    def __repr__(self):
        return f"{_dt.datetime.__repr__(self)[:-1]}, tick={self.tick})" if self.tick else _dt.datetime.__repr__(self)


def _ticks(t):
    """Exact 100 ns ticks since 1970 for an aware datetime (UtcTicks keeps its seventh digit)."""
    if not isinstance(t, _dt.datetime) or t.utcoffset() is None:
        raise TypeError(f"need a timezone-aware datetime, got {t!r}")
    return _dt.datetime.__sub__(t, _EPOCH) // _US * 10 + (t.tick if isinstance(t, UtcTicks) else 0)


def _span(a, b):
    """Exact seconds from a to b as a Fraction (compares exactly with Limit, an exact Fraction)."""
    return Fraction(_ticks(b) - _ticks(a), TICKS_PER_S)


def _secs(x):
    """Seconds for a reason text: 3 decimals as before, 7 when 3 would hide a tick."""
    s = f"{float(x):.3f}"
    return s if Fraction(s) == x else f"{float(x):.7f}"


def parse_utc(text, what):
    """Strict ISO-8601 with explicit UTC offset; .NET 'o' has 7 fractional digits, all kept."""
    if not isinstance(text, str):
        raise ValueError(f"{what} missing or not a string")
    m = re.fullmatch(r"(\d{4}-\d\d-\d\dT\d\d:\d\d:\d\d)(?:\.(\d{1,7}))?(Z|[+-]\d\d:\d\d)", text)
    if not m:
        raise ValueError(f"{what} not ISO-8601 UTC: {text[:40]!r}")
    frac = (m[2] or "0").ljust(7, "0")
    tz = "+00:00" if m[3] == "Z" else m[3]
    d = _dt.datetime.fromisoformat(f"{m[1]}.{frac[:6]}{tz}").astimezone(_dt.timezone.utc)
    return UtcTicks._of(d, int(frac[6]))


def _unique_pairs(pairs):
    out = {}
    for k, v in pairs:
        if k in out:
            raise ValueError(f"duplicate JSON key {k!r}; contradictory document")
        out[k] = v
    return out


def _no_constant(c):
    raise ValueError(f"nonstandard JSON constant {c}")


def strict_json(text):
    """json.loads that rejects duplicate keys and NaN/Infinity tokens."""
    return json.loads(text, object_pairs_hook=_unique_pairs, parse_constant=_no_constant)


class Limit(Fraction):
    """A duration limit in exact rational seconds. Durations (exact 100 ns ticks) are compared
    with it exactly and inclusively: a duration equal to the limit is within it, one tick more
    is over it. No tolerance, no rounding. ``str``/f-string shows the limit as configured."""

    def __new__(cls, value, shown):
        self = super().__new__(cls, value)
        self.shown = shown
        return self

    def __str__(self):
        return self.shown

    def __format__(self, spec):
        return self.shown if not spec else format(float(self), spec)

    def __repr__(self):
        return f"Limit({self.shown})"


# CLI (and replay) limit text: ASCII digits, optional fraction, optional exponent of at most 3
# digits, at most 64 characters. Everything else (nan/inf, sign, whitespace, '.3', '3.', '_',
# hex, non-ASCII digits, longer exponents) is refused, so no input is guessed at or rounded.
LIMIT_TEXT_RE = re.compile(r"[0-9]+(?:\.[0-9]+)?(?:[eE][-+]?[0-9]{1,3})?")
_FLOAT_MAX = Fraction(sys.float_info.max)


# Longest exact digit string _shown writes. 640 is the smallest int-to-str limit Python allows
# (sys.int_info.str_digits_check_threshold), so display never depends on, or trips, that setting.
_SHOWN_DIGITS = 640


def _digits(n):
    """Decimal digit count of an int n > 0, without converting it to text."""
    d = max(1, (n.bit_length() - 1) * 30102 // 100000)  # 0.30102 < log10(2): never over the count
    while n >= 10 ** d:
        d += 1
    return d


def _shown(q):
    """Display text for exact seconds q: the shortest float repr when that is exactly q (so 15
    shows as 15.0 and 0.3 as 0.3, as before), else the exact decimal (scientific if long). A
    decimal over _SHOWN_DIGITS significant digits shows its leading digits, truncated (never
    rounded), marked '...' with its digit count. Display only: comparisons use the exact q."""
    r = repr(float(q))
    if Fraction(r) == q:
        return r
    den = q.denominator  # decimal text, float repr or int: always 2^a * 5^b
    a = (den & -den).bit_length() - 1
    d5, b = den >> a, 0
    while d5 % 5 == 0:
        d5, b = d5 // 5, b + 1
    k = max(a, b)
    n = q.numerator * 10 ** k // den
    count = _digits(n)  # with k > 0 n is not a multiple of 10, so these are all significant
    if count > _SHOWN_DIGITS:
        lead = n // 10 ** (count - 17)
        return f"{lead // 10 ** 16}.{lead % 10 ** 16:016d}...({count} digits)e{count - 1 - k}"
    plain = f"{n // 10 ** k}.{n % 10 ** k:0{k}d}".rstrip("0").rstrip(".") if k else str(n)
    if len(plain) <= 32:
        return plain
    z = len(str(n)) - len(str(n).rstrip("0"))
    return f"{n // 10 ** z}e{z - k}"


def _plain(value):
    """True for given values whose str()/repr() is safe and was always shown (CLI text, float, an
    int small enough for str(); Python refuses str() of ints over 4300 digits)."""
    return type(value) in (str, float) or (type(value) is int and value.bit_length() <= 4000)


def _given(value):
    """Bounded description of an untrusted non-plain value (huge int, Limit) for an error message.
    Never raises, and never shows a Limit's own display text, which is not trusted."""
    if type(value) is int:
        return f"<{'negative ' if value < 0 else ''}{value.bit_length()}-bit int>"
    n, d = value.numerator, value.denominator
    if max(n.bit_length(), d.bit_length()) > 200:
        return f"Limit(<{n.bit_length()}-bit numerator{', negative' if n < 0 else ''}>/<{d.bit_length()}-bit denominator>)"
    return f"Limit({n}/{d})"


def _exact_limit(name, q, given):
    """The one constructor of normalized limits: exact q with 0 < q <= largest double."""
    if q <= 0:
        raise ValueError(f"{name} must be a finite number > 0, got {repr(given) if _plain(given) else _given(given)}")
    if q > _FLOAT_MAX:
        raise ValueError(f"{name} must be a finite number > 0 no larger than {sys.float_info.max!r} s, "
                         f"got {repr(str(given)[:40]) if _plain(given) else _given(given)} (out of range)")
    return Limit(q, _shown(q))


def limit_from_text(name, text):
    """Exact limit from decimal text (CLI): '0.3' is exactly 3/10 s and '3e-1' the same; extra
    digits are kept, so '0.29999999999999999999' stays below 0.3 (float() would round it up)."""
    if type(text) is not str or len(text) > 64 or not LIMIT_TEXT_RE.fullmatch(text):
        raise ValueError(f"{name} must be a finite number > 0 written as plain decimal digits with an optional "
                         f"fraction and exponent (e.g. 0.3, 15, 3e-1; at most 64 characters, exponent at most 3 "
                         f"digits; no sign, spaces, '_', hex, nan or inf), got {str(text)[:40]!r}")
    return _exact_limit(name, Fraction(text), text)


def _decimal_den(d):
    """True if d = 2^a * 5^b, i.e. the value is an exact terminating decimal."""
    d >>= (d & -d).bit_length() - 1
    while d % 5 == 0:
        d //= 5
    return d == 1


def _limit(name, value):
    """THE public boundary for API limits (Monitor, its limit attributes, replay, evaluate_snapshot).
    Input is untrusted; the result is always a NEW normalized Limit, so nothing a caller passed in
    is kept by reference. Accepted: int; float, meaning the decimal of its shortest repr (the
    literal 0.3 means exactly 0.3 s, 0.1 + 0.2 means 0.30000000000000004 s); and an exact-type
    Limit, which is revalidated like any other value from its exact numerator/denominator (its
    display text is ignored and recomputed). Every accepted value is finite, > 0, no larger than
    the largest double and an exact decimal. bool, str, None, Fraction, Decimal, Limit subclasses
    and other types are rejected, as are nonfinite, zero, negative and out-of-range values. Errors
    are always ValueError."""
    if type(value) is Limit:
        try:
            n, d = value.numerator, value.denominator
        except AttributeError:
            raise ValueError(f"{name} must be a finite number > 0, got a Limit with no value") from None
        if type(n) is not int or type(d) is not int or d <= 0 or not _decimal_den(d):
            raise ValueError(f"{name} must be a finite number > 0 and an exact decimal, got a malformed or "
                             f"non-decimal Limit {_given(value) if type(n) is int and type(d) is int else ''}".rstrip())
        return _exact_limit(name, Fraction(n, d), value)
    if type(value) is float:
        if not math.isfinite(value) or value <= 0:
            raise ValueError(f"{name} must be a finite number > 0, got {value!r}")
        return _exact_limit(name, Fraction(repr(value)), value)
    if type(value) is int:
        return _exact_limit(name, Fraction(value), value)
    raise ValueError(f"{name} must be a finite number > 0, got {repr(value)[:60]}")


def _limit_property(name):
    """A limit attribute whose every assignment passes the _limit boundary; reads return the copy."""
    slot = "_" + name

    def get(self):
        return self.__dict__[slot]

    def put(self, value):
        self.__dict__[slot] = _limit(name, value)
    return property(get, put, doc=f"{name}: normalized exact Limit; each assignment is validated by _limit")


def _check_gate(gate):
    # Type first: an unhashable gate ([] or {}) would raise TypeError on the membership test.
    if type(gate) is not str or gate not in GATES:
        raise ValueError(f"gate must be one of {sorted(GATES)}, got {gate!r}")


class OwnedChild:
    """Exact owned PID of a genuine live child: a subprocess.Popen started by this
    process that is still running. Honoured only while it reports running."""

    def __init__(self, popen):
        if not isinstance(popen, subprocess.Popen):
            raise ValueError("OwnedChild needs the subprocess.Popen of a child started here, "
                             f"not {type(popen).__name__}")
        pid = popen.pid
        if type(pid) is not int or pid <= 0:
            raise ValueError(f"OwnedChild needs a started subprocess.Popen (pid {pid!r})")
        if popen.poll() is not None:
            raise ValueError(f"OwnedChild: child {pid} already exited (returncode {popen.returncode}); nothing to own")
        self.popen, self.pid = popen, pid

    def verified_pid(self):
        return self.pid if self.popen.poll() is None else None


def _verdict(reasons, busy, extra):
    out = dict(verdict=INVALID if reasons else (BUSY if busy else QUIET), reasons=reasons, busy_evidence=busy)
    out.update(extra)
    return out


def evaluate_snapshot(raw_text, received_utc, own_pid=None, *, gate, require_owner, max_age_s=5.0):
    """Judge one collector stdout. Trusted-call API: ``own_pid`` is asserted by the caller
    (int or None). A snapshot verdict is a diagnostic; it says nothing about a window."""
    return _judge(raw_text, received_utc, own_pid, gate, require_owner, _limit("max_age_s", max_age_s))[0]


def _judge(raw_text, received_utc, own_pid, gate, require_owner, max_age_s):
    _check_gate(gate)
    reasons, busy = [], []
    extra = dict(gate=gate, own_pid=own_pid, own_present=None, received_utc=received_utc.isoformat())
    meta = dict(schema=None, ts=None, istart=None, qid=None, seq=None, live=None, ext=None)
    if own_pid is not None and (type(own_pid) is not int or own_pid <= 0):
        return _verdict([f"own_pid {own_pid!r} is not a verified positive integer PID"], [], extra), meta
    if require_owner and own_pid is None:
        reasons.append("owner required but no verified running owned child for this sample; load not attributable")
    try:
        doc = strict_json(raw_text)
    except (ValueError, TypeError) as e:
        return _verdict(reasons + [f"collector output is not one JSON document ({e}); check PowerShell/Get-Counter output"],
                        [], extra), meta
    if not isinstance(doc, dict) or doc.get("schema") not in (SCHEMA, SCHEMA2):
        return _verdict(reasons + [f"schema is not {SCHEMA} or {SCHEMA2}; wrong or truncated collector output"], [], extra), meta
    meta["schema"] = doc["schema"]
    try:
        ts = parse_utc(doc.get("timestamp_utc"), "timestamp_utc")
        coll = parse_utc(doc.get("collected_utc"), "collected_utc")
    except ValueError as e:
        return _verdict(reasons + [f"{e}; sample time unknown, cannot prove coverage"], [], extra), meta
    meta["ts"] = ts
    extra.update(timestamp_utc=ts.isoformat(), schema=doc["schema"])
    age = _span(ts, received_utc)  # exact at 100 ns: a tick past a limit is past it
    if age > max_age_s:
        reasons.append(f"stale sample: timestamp {_secs(age)}s before receipt (limit {max_age_s}s)")
    if age < -1 or _span(ts, coll) < -1 or _span(coll, received_utc) < -1:
        reasons.append("sample timestamp is in the future relative to collection/receipt; clock or data invalid")
    live = None
    if doc["schema"] == SCHEMA2:
        try:
            ist = parse_utc(doc.get("interval_start_utc"), "interval_start_utc")
            if _ticks(ist) >= _ticks(ts):
                reasons.append(f"interval_start_utc {ist.isoformat()} is not before timestamp_utc; provider interval invalid")
            else:
                meta["istart"] = ist
            extra["interval_start_utc"] = ist.isoformat()
        except ValueError as e:
            reasons.append(f"{e}; provider interval unknown")
        qid, seq, lp = doc.get("query_id"), doc.get("seq"), doc.get("live_pids")
        if isinstance(qid, str) and QUERY_RE.fullmatch(qid):
            meta["qid"] = extra["query_id"] = qid
        else:
            reasons.append(f"query_id {str(qid)[:40]!r} missing or malformed; interval chain unprovable")
        if type(seq) is int and seq >= 1:
            meta["seq"] = extra["seq"] = seq
        else:
            reasons.append(f"seq {seq!r} is not an integer >= 1; interval chain unprovable")
        if isinstance(lp, list) and all(type(p) is int and 0 <= p <= 9999999999 for p in lp) and len(set(lp)) == len(lp):
            live = meta["live"] = frozenset(lp)
        else:
            reasons.append("live_pids missing or malformed (unique non-negative integer PIDs); process exits unprovable")
    rd, count = doc.get("readings"), doc.get("count")
    if not isinstance(rd, list) or type(count) is not int:
        return _verdict(reasons + ["readings/count missing or wrong type; incomplete sample"], [], extra), meta
    if count != len(rd):
        reasons.append(f"incomplete sample: count={count} but {len(rd)} readings received")
    if not rd:
        reasons.append("empty sample: no GPU engine readings; counters unavailable or filtered")
    bad, seen, ext, own_vals, ext_keys = [], set(), [], [], set()
    for i, r in enumerate(rd):
        where = f"reading[{i}]"
        if not isinstance(r, dict) or set(r) != {"path", "instance", "value", "status"}:
            bad.append(f"{where}: malformed reading (expected path/instance/value/status)")
            continue
        inst, path, val, st = r["instance"], r["path"], r["value"], r["status"]
        m = INSTANCE_RE.fullmatch(inst) if isinstance(inst, str) else None
        if not m:
            bad.append(f"{where}: unknown counter instance {str(inst)[:80]!r}")
            continue
        if not isinstance(path, str) or path.lower() != f"{PATH_PREFIX}{inst.lower()}{PATH_SUFFIX}":
            bad.append(f"{where}: counter path does not match instance {inst!r}")
            continue
        key = inst.lower()
        if key in seen:
            bad.append(f"{where}: duplicate instance {inst!r}")
            continue
        seen.add(key)
        if type(st) is not int or st not in OK_STATUS:
            bad.append(f"{where}: counter status {st!r} is not valid data for {inst!r}")
            continue
        if not isinstance(val, str) or not VALUE_RE.fullmatch(val):
            kind = "negative" if isinstance(val, str) and val.startswith("-") else "nonfinite/malformed"
            bad.append(f"{where}: {kind} value {str(val)[:24]!r} for {inst!r}")
            continue
        v = float(val)
        if not math.isfinite(v) or v > 100.0:
            bad.append(f"{where}: value {val!r} outside 0..100 for {inst!r}")
            continue
        pid = int(m[1])
        if live is not None and pid not in live:
            bad.append(f"{where}: PID {pid} has counters but is absent from live_pids; process list contradicts counters")
            continue
        if own_pid is not None and pid == own_pid:
            own_vals.append(v)
        else:
            ext.append((v, pid, m[4]))
            ext_keys.add(key)
    if len(bad) > 12:
        bad[12:] = [f"... and {len(bad) - 12} more invalid readings"]
    reasons += bad
    meta["ext"] = frozenset(ext_keys)
    if rd and not ext:
        reasons.append("no external engine readings (owner-only or filtered sample); external load unknown")
    if own_pid is not None:
        extra["own_present"] = bool(own_vals)
        if require_owner and not own_vals:
            reasons.append(f"owned PID {own_pid} absent from {len(seen)} counter instances (startup, frozen instance "
                           "set or wrong PID); load not attributable")
    ext_sum = math.fsum(v for v, _, _ in ext)
    peak = max(ext, default=None)
    if gate == "keel":
        busy = sorted((dict(pid=p, engtype=t, value=v) for v, p, t in ext if v > LIMIT), key=lambda b: -b["value"])
    elif ext_sum > LIMIT:
        busy = [dict(external_sum=ext_sum, top=[dict(pid=p, engtype=t, value=v) for v, p, t in sorted(ext, reverse=True)[:4]])]
    extra.update(engines=len(seen), external_engines=len(ext), external_sum=ext_sum,
                 peak_external=peak and dict(value=peak[0], pid=peak[1], engtype=peak[2]),
                 own_gpu_max=max(own_vals) if own_vals else None)
    return _verdict(reasons, busy, extra), meta


def redact(text):
    """Drop host and user identifiers from raw collector text before it is kept."""
    # UNC hosts start a token; '\\gpu engine(' and ')\\utilization' are the
    # host-stripped counter path as JSON-escaped text and stay intact.
    text = re.sub(r"(?i)([a-z]:\\+users\\+)[^\\\"'\s]+", r"\1<user>", text)
    text = re.sub(r"(?i)(?<![^\s\"'(=,])(\\{2,})(?!gpu engine\()[^\\\s\"']+", r"\1<host>", text)
    for var in ("COMPUTERNAME", "USERNAME", "USER", "USERDOMAIN"):
        val = os.environ.get(var)
        if val and len(val) >= 3:
            text = re.sub(r"(?<![A-Za-z0-9_])" + re.escape(val) + r"(?![A-Za-z0-9_])", f"<{var.lower()}>", text, flags=re.I)
    return text


def collect(argv=None, timeout_s=8.0):
    """Run the bounded collector once. Returns (stdout_text, error_or_None, received_utc)."""
    argv = argv or powershell_argv()
    try:
        p = subprocess.run(argv, stdin=subprocess.DEVNULL, capture_output=True, timeout=timeout_s)
    except subprocess.TimeoutExpired as e:
        out = (e.stdout or b"").decode("utf-8", "replace")
        return out, f"collector timed out after {timeout_s}s (Get-Counter hung); sample missing", utc_now()
    except OSError as e:
        return "", f"collector failed to start: {e.__class__.__name__} {e.strerror or ''}".strip(), utc_now()
    out = p.stdout.decode("utf-8", "replace")
    if p.returncode != 0:
        err = [x.strip() for x in redact(p.stderr.decode("utf-8", "replace")).splitlines() if x.strip()]
        detail = " | ".join(err[:1] + err[-1:] if len(err) > 1 else err) or "no stderr"
        return out, f"collector exit {p.returncode}: {detail[:300]}", utc_now()
    return out, None, utc_now()


class Monitor:
    """Sequential snapshots judged under one gate. ``gate`` and ``require_owner`` have no
    defaults: a scored render window should use require_owner=True and Monitor.sample.
    ``finish`` scores a window only from demonstrable provider intervals (module doc)."""

    def __init__(self, *, gate, require_owner, max_gap_s=15.0, max_age_s=5.0, max_interval_s=2.0, raw_dir=None):
        _check_gate(gate)
        if type(require_owner) is not bool:
            raise ValueError("require_owner must be True or False")
        self.gate, self.require_owner = gate, require_owner
        self.max_gap_s = max_gap_s  # each assignment goes through _limit (properties below)
        self.max_age_s = max_age_s
        self.max_interval_s = max_interval_s
        self.raw_dir = raw_dir
        self.samples, self.last_ts, self.reasons, self.busy, self.max_gap = [], None, [], [], 0.0
        self._meta = []

    # Limits are public attributes, so assigning one is a public input like the constructor
    # argument: it is normalized by _limit (ValueError if invalid) and only the copy is stored.
    max_gap_s = _limit_property("max_gap_s")
    max_age_s = _limit_property("max_age_s")
    max_interval_s = _limit_property("max_interval_s")

    def add(self, raw_text, received_utc, own_pid=None, collector_error=None):
        """Judge one collector output. An ``own_pid`` given here is ASSERTED by the caller:
        it is excluded from this sample's diagnostic verdict, but a window containing such
        a sample is never scored. Scored exclusion only comes from ``sample(OwnedChild)``."""
        return self._add(raw_text, received_utc, own_pid, collector_error, ASSERTED if own_pid is not None else None)

    def _add(self, raw_text, received_utc, own_pid, collector_error, proof):
        meta = dict(schema=None, ts=None, istart=None, qid=None, seq=None, live=None, ext=None)
        if collector_error:
            res = _verdict([collector_error], [], dict(gate=self.gate, own_pid=own_pid, own_present=None,
                                                       received_utc=received_utc.isoformat()))
        else:
            res, meta = _judge(raw_text, received_utc, own_pid, self.gate, self.require_owner, self.max_age_s)
        res["owner_proof"] = proof
        ts = res.get("timestamp_utc")
        t = meta["ts"]  # the parsed instant itself; re-parsing its isoformat text would drop the 7th digit
        if t is not None:
            if self.last_ts is not None:
                gap = _span(self.last_ts, t)
                if gap <= 0:
                    res["reasons"].append(f"duplicate/out-of-order timestamp {ts} (previous {self.last_ts.isoformat()})")
                else:
                    self.max_gap = max(self.max_gap, float(gap))
                    if gap > self.max_gap_s:
                        res["reasons"].append(f"coverage gap {_secs(gap)}s > {self.max_gap_s}s between samples")
            if self.last_ts is None or _ticks(t) > _ticks(self.last_ts):
                self.last_ts = t
        res["verdict"] = INVALID if res["reasons"] else (BUSY if res["busy_evidence"] else QUIET)
        self.reasons += [f"sample {len(self.samples) + 1}: {r}" for r in res["reasons"]]
        self.busy += [dict(b, timestamp_utc=ts) for b in res["busy_evidence"]]
        if res["verdict"] != QUIET:
            res["raw_kept"] = self._keep(raw_text, res)
        meta.update(valid=res["verdict"] != INVALID, own_pid=own_pid, own_present=res.get("own_present"), proof=proof)
        self._meta.append(meta)
        self.samples.append(res)
        return res

    def sample(self, owned=None, argv=None, timeout_s=8.0):
        """Collect and judge one snapshot. The owned PID is excluded only if the
        owning Popen reports the same PID running both before and after collection."""
        if owned is not None and not isinstance(owned, OwnedChild):
            raise ValueError("owned must be an OwnedChild wrapping a live subprocess.Popen")
        before = owned.verified_pid() if owned else None
        out, err, got = collect(argv, timeout_s)
        after = owned.verified_pid() if owned else None
        own = before if before is not None and before == after else None
        return self._add(out, got, own, err, LIVE_CHILD if own is not None else None)

    def _keep(self, raw_text, res):
        if not self.raw_dir:
            return None
        os.makedirs(self.raw_dir, exist_ok=True)
        body = redact(raw_text or "")[:RAW_CAP]
        digest = hashlib.sha256(body.encode("utf-8")).hexdigest()
        stamp = re.sub(r"[^0-9]", "", res["received_utc"])[:20]
        name = os.path.join(self.raw_dir, f"gpu-{res['verdict'].lower()}-{stamp}-{len(self.samples) + 1:04d}-{digest[:12]}.json")
        with open(name, "x", encoding="utf-8", newline="\n") as f:  # never overwrite earlier evidence
            json.dump(dict(verdict=res["verdict"], reasons=res["reasons"], received_utc=res["received_utc"],
                           sha256_redacted=digest, truncated=len(raw_text or "") > RAW_CAP, raw_redacted=body), f, indent=1)
        return name

    def _links(self, reasons):
        """Demonstrable provider intervals and external continuity across consecutive samples.
        Returns [(k, start, end)] for sample k whose interval is proven by sample k-1."""
        links, exits, unknown = [], 0, 0
        for k in range(1, len(self._meta)):
            p, m = self._meta[k - 1], self._meta[k]
            if p["ts"] is None or m["ts"] is None:
                continue
            linked = False
            if m["schema"] == SCHEMA2 and p["schema"] == SCHEMA2 and None not in (p["qid"], m["qid"], p["seq"], m["seq"]):
                if m["qid"] != p["qid"]:
                    pass  # a new query: its first sample is a priming sample with an unobserved interval start
                elif m["seq"] != p["seq"] + 1:
                    reasons.append(f"sample {k + 1}: seq {m['seq']} does not follow seq {p['seq']} of query "
                                   f"{m['qid']}; provider samples missing or replayed")
                elif m["istart"] is None or _ticks(m["istart"]) != _ticks(p["ts"]):  # exact to the 100 ns tick
                    reasons.append(f"sample {k + 1}: interval_start_utc "
                                   f"{m['istart'].isoformat() if m['istart'] else None} does not equal previous provider "
                                   f"timestamp {p['ts'].isoformat()}; interval not demonstrable")
                else:
                    length = _span(p["ts"], m["ts"])
                    if length > self.max_interval_s:
                        reasons.append(f"sample {k + 1}: provider interval {_secs(length)}s > max_interval "
                                       f"{self.max_interval_s}s; a short burst would be diluted")
                    linked = p["valid"] and m["valid"]
            if linked:
                links.append((k, p["ts"], m["ts"]))
            if p["ext"] is None or m["ext"] is None:
                continue
            owners = {x for x in (p["own_pid"], m["own_pid"]) if x is not None}
            gone = []
            for key in sorted(p["ext"] - m["ext"]):
                pid = int(INSTANCE_RE.fullmatch(key)[1])
                if pid in owners:
                    continue
                if m["live"] is not None and pid not in m["live"]:
                    exits += 1  # proven churn: the provider's live process list no longer has the PID
                else:
                    gone.append(key)
            if gone:
                unknown += len(gone)
                reasons.append(f"sample {k + 1}: {len(gone)} external instance(s) present at {p['ts'].isoformat()} "
                               f"missing at {m['ts'].isoformat()} with no proof the process exited (unknown churn; "
                               f"their load is unmeasured): {', '.join(gone[:3])}")
        return links, exits, unknown

    def finish(self, start_utc, end_utc):
        """Window verdict over [start_utc, end_utc]. QUIET/BUSY only if demonstrable provider
        intervals cover the whole window; every sample's faults count. ``passive`` summarises
        the per-sample diagnostics and is never a scored result."""
        reasons = list(self.reasons)
        # Every bound and coverage decision below is on exact 100 ns ticks (_ticks/_span), so a
        # one-tick hole, overlap or overrun is never rounded into eligibility.
        s0, e0 = _ticks(start_utc), _ticks(end_utc)
        window = _span(start_utc, end_utc)
        links, exits, unknown = self._links(reasons)
        stamped = [(m["ts"], k) for k, m in enumerate(self._meta) if m["ts"] is not None]
        inside = [(t, k) for t, k in stamped if s0 <= _ticks(t) <= e0]
        holes, demonstrated = [], Fraction(0)
        if window <= 0:
            reasons.append(f"window end is not after start ({_secs(window)}s); window empty or reversed")
        else:
            if not links and any(m["schema"] != SCHEMA2 for m in self._meta) or not self._meta:
                reasons.append("scoring refused: no demonstrable provider interval. sb-gpu-sample/1 point readings "
                               "(the single-shot Get-Counter collector) do not show which interval each value "
                               "measured, so they are passive diagnostics only")
            if not inside and not links:
                reasons.append(f"no sample timestamp inside window ({len(self.samples)} samples, "
                               f"{len(stamped)} timestamped, all outside); load unknown")
            cursor = start_utc
            for _, a, b in sorted(links, key=lambda x: _ticks(x[1])):
                lo, hi = max(_ticks(a), s0), min(_ticks(b), e0)
                if hi > lo:
                    demonstrated += Fraction(hi - lo, TICKS_PER_S)
                if _ticks(b) <= _ticks(cursor):
                    continue
                if _ticks(a) > _ticks(cursor):
                    if _ticks(a) >= e0:
                        break
                    holes.append((cursor, a))
                cursor = b
                if _ticks(cursor) >= e0:
                    break
            if _ticks(cursor) < e0:
                holes.append((cursor, end_utc))
            for a, b in holes[:5]:
                reasons.append(f"window uncovered from {a.isoformat()} to {b.isoformat()} ({_secs(_span(a, b))}s): "
                               "no demonstrable provider interval (gap, chain break, priming sample or endpoint "
                               "beyond the last provider timestamp)")
            if len(holes) > 5:
                reasons.append(f"... {len(holes) - 5} more uncovered segments")
        relevant = sorted({k for k, a, b in links if _ticks(a) < e0 and _ticks(b) > s0} | {k for _, k in inside})
        attributed = sum(1 for k in relevant if self._meta[k]["own_present"] is True)
        if self.require_owner and relevant and attributed < len(relevant):
            first = next((self._meta[k]["ts"].isoformat() for k in relevant if self._meta[k]["own_present"] is True), None)
            reasons.append(f"owned PID attributed in {attributed}/{len(relevant)} window samples "
                           f"(first attributed: {first}); startup or absence is not a pass")
        asserted = [k + 1 for k, m in enumerate(self._meta) if m["own_pid"] is not None and m["proof"] != LIVE_CHILD]
        if asserted:
            reasons.append(f"owner exclusion in sample(s) {asserted[:5]} was asserted by the caller (Monitor.add or a "
                           "journal), not proven by a live OwnedChild through Monitor.sample; scoring refused")
        valid_in = [k for _, k in inside if self.samples[k]["verdict"] != INVALID]
        span = float(_span(inside[0][0], inside[-1][0])) if inside else 0.0
        peak = max((dict(self.samples[k]["peak_external"], timestamp_utc=self.samples[k]["timestamp_utc"]) for k in relevant
                    if self.samples[k].get("peak_external")), key=lambda p: p["value"], default=None)
        peak_sum = max(((self.samples[k]["external_sum"], self.samples[k]["timestamp_utc"]) for k in relevant
                        if "external_sum" in self.samples[k]), default=None)
        lengths = [float(_span(a, b)) for _, a, b in links]
        # Reported seconds keep 7 decimals (one tick), so a 100 ns hole never displays as 0.
        uncovered = sum((_span(a, b) for a, b in holes), Fraction(0))
        coverage = dict(samples=len(self.samples), in_window=len(inside), outside_window=len(stamped) - len(inside),
                        valid_in_window=len(valid_in), owner_attributed=attributed if self.require_owner else None,
                        window_s=round(float(window), 7), in_window_span_s=round(span, 7), provider_intervals=len(links),
                        demonstrated_s=round(float(demonstrated), 7),
                        uncovered_s=round(float(uncovered), 7),
                        measured_fraction=round(float(min(demonstrated / window, 1)), 7) if window > 0 else None,
                        max_interval_s=round(max(lengths), 7) if lengths else None,
                        interval_limit_s=float(self.max_interval_s),  # JSON number; decisions use the exact Limit
                        max_gap_s=round(self.max_gap, 7), gap_limit_s=float(self.max_gap_s),
                        proven_exits=exits, unknown_churn=unknown)
        counts = {v: sum(1 for s in self.samples if s["verdict"] == v) for v in (QUIET, BUSY, INVALID)}
        passive = dict(verdict=INVALID if counts[INVALID] else (BUSY if self.busy else QUIET), samples=len(self.samples),
                       quiet=counts[QUIET], busy=counts[BUSY], invalid=counts[INVALID],
                       note="per-sample diagnostics only; not a scored window result")
        v = INVALID if reasons else (BUSY if self.busy else QUIET)
        return dict(verdict=v, scoring="refused" if reasons else "eligible", gate=self.gate, gate_rule=GATES[self.gate],
                    require_owner=self.require_owner,
                    reasons=reasons[:40] + ([f"... {len(reasons) - 40} more"] if len(reasons) > 40 else []),
                    busy_evidence=self.busy[:20], busy_count=len(self.busy), peak_external=peak,
                    peak_external_sum=peak_sum and dict(value=peak_sum[0], timestamp_utc=peak_sum[1]),
                    coverage=coverage, passive=passive, limit_percent=LIMIT)


def _refused(*reasons):
    return dict(verdict=INVALID, scoring="refused", reasons=list(reasons))


def replay(lines, max_gap_s=15.0, max_age_s=5.0, raw_dir=None, max_interval_s=2.0):
    """Replay a journal written by ``watch``. The start record fixes gate/owner rule and
    window start; the final record gives window end. A journal is untrusted: it can never
    grant owner exclusion, and owner-required windows cannot be scored from it."""
    try:
        limits = dict(max_gap_s=_limit("max_gap_s", max_gap_s), max_age_s=_limit("max_age_s", max_age_s),
                      max_interval_s=_limit("max_interval_s", max_interval_s))
    except ValueError as e:
        return _refused(f"configuration invalid: {e}")
    recs = []
    for n, line in enumerate(lines, 1):
        if not line.strip():
            continue
        try:
            r = strict_json(line)
        except ValueError as e:
            return _refused(f"journal line {n} unreadable: {e}")
        if not isinstance(r, dict):
            return _refused(f"journal line {n} is a JSON {type(r).__name__}, not a record object; malformed journal")
        recs.append((n, r))
    if len(recs) < 2 or recs[0][1].get("kind") != "start" or recs[-1][1].get("kind") != "end":
        return _refused("journal lacks start/end records; window boundaries unknown")
    for i, (n, r) in enumerate(recs):
        kind = r.get("kind")
        want = "start" if i == 0 else "end" if i == len(recs) - 1 else "sample"
        if kind != want:
            return _refused(f"unexpected journal record {kind!r} on line {n} (expected {want!r})")
        if set(r) != JOURNAL_KEYS[want]:
            return _refused(f"journal line {n}: {want} record keys {sorted(r)} != {sorted(JOURNAL_KEYS[want])}")
    head = recs[0][1]
    if type(head["gate"]) is not str or head["gate"] not in GATES or type(head["require_owner"]) is not bool:
        return _refused(f"journal line {recs[0][0]}: gate/require_owner invalid (gate must be one of "
                        f"{sorted(GATES)} as a JSON string, got {type(head['gate']).__name__})")
    trust = []
    if head["require_owner"]:
        trust.append("journal requires an owner: an owner-required window cannot be scored from a journal, because "
                     "owner exclusion needs a live OwnedChild held by the running supervisor")
    try:
        mon = Monitor(gate=head["gate"], require_owner=head["require_owner"], raw_dir=raw_dir, **limits)
        for n, r in recs[1:-1]:
            if not isinstance(r["raw"], str) or not (r["collector_error"] is None or isinstance(r["collector_error"], str)):
                return _refused(f"journal line {n}: raw/collector_error have the wrong type")
            if r["own_pid"] is not None or r["own_alive"] is not False:
                trust.append(f"journal line {n} claims own_pid={r['own_pid']!r} own_alive={r['own_alive']!r}; replay "
                             "cannot verify a live child, so journal ownership is not honoured")
            mon._add(r["raw"], parse_utc(r["received_utc"], f"line {n} received_utc"), None, r["collector_error"], None)
        res = mon.finish(parse_utc(head["utc"], "start utc"), parse_utc(recs[-1][1]["utc"], "end utc"))
    except ValueError as e:
        return _refused(f"journal invalid: {e}")
    if trust:
        res.update(verdict=INVALID, scoring="refused", reasons=trust[:10] + res["reasons"])
    return res


LIMIT_OPTIONS = {"--max-gap": ("max_gap_s", "15"), "--max-age": ("max_age_s", "5"),
                 "--max-interval": ("max_interval_s", "2")}


def take_limit_args(args, options):
    """CLI boundary for duration limits. ``args`` follow the subcommand; ``options`` are all of that
    subcommand's long option strings. Every --max-gap/--max-age/--max-interval occurrence, whether
    split ("--max-age -inf"), joined ("--max-age=-inf") or an unambiguous abbreviation as argparse
    allows ("--max-a"), is removed and its raw text validated here with limit_from_text, so a value
    that starts with '-' can never be mistaken for an option. Scanning stops at "--", as argparse
    does. A limit option needs a value: the next token, taken verbatim like any argparse option value.
    Returns (remaining args for argparse, {name: Limit}, last occurrence wins, defaults filled in).
    Raises ValueError, which the CLI reports as a structured configuration INVALID (exit 2)."""
    rest, texts, i = [], {}, 0
    while i < len(args):
        tok = args[i]
        i += 1
        if tok == "--":
            rest += args[i - 1:]
            break
        if not tok.startswith("--"):
            rest.append(tok)
            continue
        opt, eq, val = tok.partition("=")
        hits = [opt] if opt in options else [o for o in options if o.startswith(opt)]
        if len(hits) > 1 and any(h in LIMIT_OPTIONS for h in hits):
            raise ValueError(f"ambiguous option {opt[:40]!r} could match {', '.join(sorted(hits))}")
        if len(hits) != 1 or hits[0] not in LIMIT_OPTIONS:
            rest.append(tok)
            continue
        name = LIMIT_OPTIONS[hits[0]][0]
        if not eq:
            if i >= len(args):
                raise ValueError(f"{name} ({hits[0]}) needs a value: a finite number of seconds > 0")
            val, i = args[i], i + 1
        texts.setdefault(name, []).append(val)
    lim = {}
    for name, default in LIMIT_OPTIONS.values():
        for text in texts.get(name, [default]):  # every occurrence must be valid; the last one is used
            lim[name] = limit_from_text(name, text)
    return rest, lim


def _cli(argv):
    import argparse
    ap = argparse.ArgumentParser(description=__doc__.split("\n\n")[0])
    sub = ap.add_subparsers(dest="cmd", required=True)
    w = sub.add_parser("watch", help="bounded live sampling (no load generated, no writes except --journal/--raw-dir)")
    w.add_argument("--gate", choices=sorted(GATES), required=True)
    w.add_argument("--samples", type=int, default=1, help="1..30 snapshots")
    w.add_argument("--interval", type=float, default=4.0, help="seconds to wait between snapshots (0..10)")
    w.add_argument("--timeout", type=float, default=8.0, help="per-collector timeout, 2..20 s")
    w.add_argument("--journal", help="write a replayable JSONL journal here (must not exist)")
    w.add_argument("--powershell", default=POWERSHELL)
    longs = {"watch": ["--gate", "--samples", "--interval", "--timeout", "--journal", "--powershell"], "replay": []}
    for p, cmd in ((w, "watch"), (sub.add_parser("replay", help="re-judge a watch journal offline"), "replay")):
        # Help text only: limit options are taken and validated by take_limit_args before argparse runs.
        p.add_argument("--max-gap", default="15", help="finite seconds > 0 (default 15)")
        p.add_argument("--max-age", default="5", help="finite seconds > 0 (default 5)")
        p.add_argument("--max-interval", default="2", help="finite seconds > 0 per provider interval (default 2)")
        p.add_argument("--raw-dir", help="keep redacted raw text of BUSY/INVALID samples here")
        longs[cmd] += [*LIMIT_OPTIONS, "--raw-dir", "--help"]
    sub.choices["replay"].add_argument("journal")

    def emit(res):
        try:
            text = json.dumps(res, indent=1, allow_nan=False)
        except ValueError as e:
            res = _refused(f"result not representable as standard JSON ({e})")
            text = json.dumps(res, indent=1)
        print(text)
        return EXIT[res["verdict"]]

    # Duration limits are taken from the raw argv and validated BEFORE argparse, so any limit value,
    # including a split "-inf", gives a structured INVALID (exit 2) rather than an argparse usage
    # error. Exact decimal, never float(): float("0.29999999999999999999") is the double nearest 0.3.
    lim = None
    if argv and argv[0] in longs:
        try:
            rest, lim = take_limit_args(list(argv[1:]), longs[argv[0]])
        except ValueError as e:
            return emit(_refused(f"configuration invalid: {e}"))
        argv = [argv[0], *rest]
    a = ap.parse_args(argv)
    if lim is None:  # unreachable: argparse accepts only a subcommand in `longs` as the first token
        return emit(_refused("configuration invalid: duration limits were not validated"))
    if a.cmd == "replay":
        try:
            with open(a.journal, "rb") as f:
                text = f.read().decode("utf-8")
        except (OSError, UnicodeDecodeError) as e:
            return emit(_refused(f"journal unreadable: {e.__class__.__name__}: {redact(str(e))[:200]}"))
        return emit(replay(text.splitlines(), lim["max_gap_s"], lim["max_age_s"], a.raw_dir, lim["max_interval_s"]))
    if not (1 <= a.samples <= 30 and 0 <= a.interval <= 10 and 2 <= a.timeout <= 20):
        ap.error("--samples 1..30, --interval 0..10, --timeout 2..20")
    import time
    # The CLI owns no child, so nothing is excluded and no owner is required. Its wall-clock
    # window starts before the first sample, so the window is never scoreable: watch is a
    # passive diagnostic (see the per-sample lines and the "passive" block).
    mon = Monitor(gate=a.gate, require_owner=False, raw_dir=a.raw_dir, **lim)
    jr = open(a.journal, "x", encoding="utf-8", newline="\n") if a.journal else None
    start = utc_now()
    jr and jr.write(json.dumps(dict(kind="start", utc=start.isoformat(), gate=a.gate, require_owner=False)) + "\n")
    for i in range(a.samples):
        out, err, got = collect(powershell_argv(a.powershell), a.timeout)
        res = mon.add(out, got, None, err)
        jr and jr.write(json.dumps(dict(kind="sample", received_utc=got.isoformat(), own_pid=None,
                                        own_alive=False, collector_error=err, raw=redact(out))) + "\n")
        print(json.dumps(dict(sample=i + 1, verdict=res["verdict"], reasons=res["reasons"][:5],
                              engines=res.get("engines"), external_sum=res.get("external_sum"),
                              peak_external=res.get("peak_external"))), flush=True)
        if i + 1 < a.samples:
            time.sleep(a.interval)
    end = utc_now()
    jr and (jr.write(json.dumps(dict(kind="end", utc=end.isoformat())) + "\n"), jr.close())
    return emit(mon.finish(start, end))


if __name__ == "__main__":
    sys.exit(_cli(sys.argv[1:]))
