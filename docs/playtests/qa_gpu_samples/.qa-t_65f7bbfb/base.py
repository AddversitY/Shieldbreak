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

Gates are fixed, and the caller must pick one (no thresholds are configurable):
  keel  any single external engine instance > 10 %  (Keel supervisor quiet_validate)
  grip  math.fsum of all external engine instances > 10 %  (Grip run80 gpu_row)

Only the exact integer PID of a verified owned child (``OwnedChild`` wraps a
``subprocess.Popen``) is excluded, and only while ``poll() is None`` before and
after collection. With ``require_owner=True`` that PID must appear in every
sample. An owned child that is missing from the counters (startup, frozen
instance set, or wrong PID) is INVALID, never a pass.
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

SCHEMA = "sb-gpu-sample/1"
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
PATH_SUFFIX = ")\\utilization percentage"
PATH_PREFIX = "\\gpu engine("
RAW_CAP = 4 * 1024 * 1024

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


def parse_utc(text, what):
    """Strict ISO-8601 with explicit UTC offset; .NET 'o' has 7 fractional digits."""
    if not isinstance(text, str):
        raise ValueError(f"{what} missing or not a string")
    m = re.fullmatch(r"(\d{4}-\d\d-\d\dT\d\d:\d\d:\d\d)(?:\.(\d{1,7}))?(Z|[+-]\d\d:\d\d)", text)
    if not m:
        raise ValueError(f"{what} not ISO-8601 UTC: {text[:40]!r}")
    frac = (m[2] or "0").ljust(7, "0")
    tz = "+00:00" if m[3] == "Z" else m[3]
    return _dt.datetime.fromisoformat(f"{m[1]}.{frac[:6]}{tz}").astimezone(_dt.timezone.utc)


def _check_gate(gate):
    if gate not in GATES:
        raise ValueError(f"gate must be one of {sorted(GATES)}, got {gate!r}")


class OwnedChild:
    """Exact owned PID, honoured only while the owning Popen reports it running."""

    def __init__(self, popen):
        pid = getattr(popen, "pid", None)
        if type(pid) is not int or pid <= 0 or not callable(getattr(popen, "poll", None)):
            raise ValueError("OwnedChild needs a started subprocess.Popen")
        self.popen, self.pid = popen, pid

    def verified_pid(self):
        return self.pid if self.popen.poll() is None else None


def _verdict(reasons, busy, extra):
    out = dict(verdict=INVALID if reasons else (BUSY if busy else QUIET), reasons=reasons, busy_evidence=busy)
    out.update(extra)
    return out


def evaluate_snapshot(raw_text, received_utc, own_pid=None, *, gate, require_owner, max_age_s=5.0):
    """Judge one collector stdout. ``own_pid`` must already be verified (int or None)."""
    _check_gate(gate)
    reasons, busy = [], []
    extra = dict(gate=gate, own_pid=own_pid, own_present=None, received_utc=received_utc.isoformat())
    if own_pid is not None and (type(own_pid) is not int or own_pid <= 0):
        return _verdict([f"own_pid {own_pid!r} is not a verified positive integer PID"], [], extra)
    if require_owner and own_pid is None:
        reasons.append("owner required but no verified running owned child for this sample; load not attributable")
    try:
        doc = json.loads(raw_text, parse_constant=lambda c: (_ for _ in ()).throw(ValueError(f"JSON constant {c}")))
    except (ValueError, TypeError) as e:
        return _verdict(reasons + [f"collector output is not one JSON document ({e}); check PowerShell/Get-Counter output"], [], extra)
    if not isinstance(doc, dict) or doc.get("schema") != SCHEMA:
        return _verdict(reasons + [f"schema is not {SCHEMA}; wrong or truncated collector output"], [], extra)
    try:
        ts = parse_utc(doc.get("timestamp_utc"), "timestamp_utc")
        coll = parse_utc(doc.get("collected_utc"), "collected_utc")
    except ValueError as e:
        return _verdict(reasons + [f"{e}; sample time unknown, cannot prove coverage"], [], extra)
    extra.update(timestamp_utc=ts.isoformat())
    age = (received_utc - ts).total_seconds()
    if age > max_age_s:
        reasons.append(f"stale sample: timestamp {age:.3f}s before receipt (limit {max_age_s}s)")
    if age < -1.0 or (coll - ts).total_seconds() < -1.0 or (received_utc - coll).total_seconds() < -1.0:
        reasons.append("sample timestamp is in the future relative to collection/receipt; clock or data invalid")
    rd, count = doc.get("readings"), doc.get("count")
    if not isinstance(rd, list) or type(count) is not int:
        return _verdict(reasons + ["readings/count missing or wrong type; incomplete sample"], [], extra)
    if count != len(rd):
        reasons.append(f"incomplete sample: count={count} but {len(rd)} readings received")
    if not rd:
        reasons.append("empty sample: no GPU engine readings; counters unavailable or filtered")
    bad, seen, ext, own_vals = [], set(), [], []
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
        if own_pid is not None and pid == own_pid:
            own_vals.append(v)
        else:
            ext.append((v, pid, m[4]))
    if len(bad) > 12:
        bad[12:] = [f"... and {len(bad) - 12} more invalid readings"]
    reasons += bad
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
    return _verdict(reasons, busy, extra)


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
    """Sequential snapshots judged under one gate. Gaps, repeats, unattributed or
    out-of-window coverage make the window INVALID. ``gate`` and ``require_owner``
    have no defaults: a scored render window should use require_owner=True."""

    def __init__(self, *, gate, require_owner, max_gap_s=15.0, max_age_s=5.0, raw_dir=None):
        _check_gate(gate)
        if type(require_owner) is not bool:
            raise ValueError("require_owner must be True or False")
        self.gate, self.require_owner = gate, require_owner
        self.max_gap_s, self.max_age_s, self.raw_dir = max_gap_s, max_age_s, raw_dir
        self.samples, self.last_ts, self.reasons, self.busy, self.max_gap = [], None, [], [], 0.0

    def add(self, raw_text, received_utc, own_pid=None, collector_error=None):
        if collector_error:
            res = _verdict([collector_error], [], dict(gate=self.gate, own_pid=own_pid, own_present=None,
                                                       received_utc=received_utc.isoformat()))
        else:
            res = evaluate_snapshot(raw_text, received_utc, own_pid, gate=self.gate,
                                    require_owner=self.require_owner, max_age_s=self.max_age_s)
        ts = res.get("timestamp_utc")
        if ts:
            t = _dt.datetime.fromisoformat(ts)
            if self.last_ts is not None:
                gap = (t - self.last_ts).total_seconds()
                if gap <= 0:
                    res["reasons"].append(f"duplicate/out-of-order timestamp {ts} (previous {self.last_ts.isoformat()})")
                else:
                    self.max_gap = max(self.max_gap, gap)
                    if gap > self.max_gap_s:
                        res["reasons"].append(f"coverage gap {gap:.3f}s > {self.max_gap_s}s between samples")
            if self.last_ts is None or t > self.last_ts:
                self.last_ts = t
        res["verdict"] = INVALID if res["reasons"] else (BUSY if res["busy_evidence"] else QUIET)
        self.reasons += [f"sample {len(self.samples) + 1}: {r}" for r in res["reasons"]]
        self.busy += [dict(b, timestamp_utc=ts) for b in res["busy_evidence"]]
        if res["verdict"] != QUIET:
            res["raw_kept"] = self._keep(raw_text, res)
        self.samples.append(res)
        return res

    def sample(self, owned=None, argv=None, timeout_s=8.0):
        """Collect and judge one snapshot. The owned PID is excluded only if the
        owning Popen reports the same PID running both before and after collection."""
        before = owned.verified_pid() if owned else None
        out, err, got = collect(argv, timeout_s)
        after = owned.verified_pid() if owned else None
        return self.add(out, got, before if before is not None and before == after else None, err)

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

    def finish(self, start_utc, end_utc):
        """Window verdict over [start_utc, end_utc]. Coverage counts only samples
        whose timestamps fall inside the window; every sample's faults still count."""
        reasons = list(self.reasons)
        window = (end_utc - start_utc).total_seconds()
        stamped = [(_dt.datetime.fromisoformat(s["timestamp_utc"]), s) for s in self.samples if s.get("timestamp_utc")]
        inside = [(t, s) for t, s in stamped if start_utc <= t <= end_utc]
        if window <= 0:
            reasons.append(f"window end is not after start ({window:.3f}s); window empty or reversed")
        elif not inside:
            reasons.append(f"no sample timestamp inside window ({len(self.samples)} samples, "
                           f"{len(stamped)} timestamped, all outside); load unknown")
        else:
            head = (inside[0][0] - start_utc).total_seconds()
            tail = (end_utc - inside[-1][0]).total_seconds()
            if head > self.max_gap_s:
                reasons.append(f"window start uncovered: first in-window sample {head:.3f}s after start")
            if tail > self.max_gap_s:
                reasons.append(f"window end uncovered: last in-window sample {tail:.3f}s before end")
        attributed = sum(1 for _, s in inside if s.get("own_present") is True)
        if self.require_owner and inside and attributed < len(inside):
            first = next((t.isoformat() for t, s in inside if s.get("own_present") is True), None)
            reasons.append(f"owned PID attributed in {attributed}/{len(inside)} in-window samples "
                           f"(first attributed: {first}); startup or absence is not a pass")
        valid_in = [s for _, s in inside if s["verdict"] != INVALID]
        span = (inside[-1][0] - inside[0][0]).total_seconds() if inside else 0.0
        peak = max((dict(s["peak_external"], timestamp_utc=s["timestamp_utc"]) for _, s in inside
                    if s.get("peak_external")), key=lambda p: p["value"], default=None)
        peak_sum = max(((s["external_sum"], s["timestamp_utc"]) for _, s in inside if "external_sum" in s), default=None)
        # Each Get-Counter sample measures a 1 s interval.
        coverage = dict(samples=len(self.samples), in_window=len(inside), outside_window=len(stamped) - len(inside),
                        valid_in_window=len(valid_in), owner_attributed=attributed if self.require_owner else None,
                        window_s=round(window, 3), in_window_span_s=round(span, 3), measured_s=len(valid_in) * 1.0,
                        measured_fraction=round(min(len(valid_in) / window, 1.0), 4) if window > 0 else None,
                        max_gap_s=round(self.max_gap, 3), gap_limit_s=self.max_gap_s)
        v = INVALID if reasons else (BUSY if self.busy else QUIET)
        return dict(verdict=v, gate=self.gate, gate_rule=GATES[self.gate], require_owner=self.require_owner,
                    reasons=reasons[:40] + ([f"... {len(reasons) - 40} more"] if len(reasons) > 40 else []),
                    busy_evidence=self.busy[:20], busy_count=len(self.busy), peak_external=peak,
                    peak_external_sum=peak_sum and dict(value=peak_sum[0], timestamp_utc=peak_sum[1]),
                    coverage=coverage, limit_percent=LIMIT)


def replay(lines, max_gap_s=15.0, max_age_s=5.0, raw_dir=None):
    """Replay a journal written by ``watch``. The start record fixes gate/owner rule and
    window start; the final record gives window end."""
    recs = []
    for n, line in enumerate(lines, 1):
        if line.strip():
            try:
                recs.append(json.loads(line))
            except ValueError as e:
                return dict(verdict=INVALID, reasons=[f"journal line {n} unreadable: {e}"])
    if len(recs) < 2 or recs[0].get("kind") != "start" or recs[-1].get("kind") != "end":
        return dict(verdict=INVALID, reasons=["journal lacks start/end records; window boundaries unknown"])
    try:
        mon = Monitor(gate=recs[0].get("gate"), require_owner=recs[0].get("require_owner"),
                      max_gap_s=max_gap_s, max_age_s=max_age_s, raw_dir=raw_dir)
        for r in recs[1:-1]:
            if r.get("kind") != "sample":
                return dict(verdict=INVALID, reasons=[f"unexpected journal record {r.get('kind')!r}"])
            own = r.get("own_pid") if r.get("own_alive") is True else None
            mon.add(r.get("raw", ""), parse_utc(r.get("received_utc"), "received_utc"), own, r.get("collector_error"))
        return mon.finish(parse_utc(recs[0].get("utc"), "start utc"), parse_utc(recs[-1].get("utc"), "end utc"))
    except ValueError as e:
        return dict(verdict=INVALID, reasons=[f"journal invalid: {e}"])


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
    for p in (w, sub.add_parser("replay", help="re-judge a watch journal offline")):
        p.add_argument("--max-gap", type=float, default=15.0)
        p.add_argument("--max-age", type=float, default=5.0)
        p.add_argument("--raw-dir", help="keep redacted raw text of BUSY/INVALID samples here")
    sub.choices["replay"].add_argument("journal")
    a = ap.parse_args(argv)
    if a.cmd == "replay":
        with open(a.journal, encoding="utf-8") as f:
            res = replay(f.read().splitlines(), a.max_gap, a.max_age, a.raw_dir)
    else:
        if not (1 <= a.samples <= 30 and 0 <= a.interval <= 10 and 2 <= a.timeout <= 20):
            ap.error("--samples 1..30, --interval 0..10, --timeout 2..20")
        import time
        # The CLI owns no child, so nothing is excluded and no owner is required.
        mon = Monitor(gate=a.gate, require_owner=False, max_gap_s=a.max_gap, max_age_s=a.max_age, raw_dir=a.raw_dir)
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
        res = mon.finish(start, end)
    print(json.dumps(res, indent=1))
    return EXIT[res["verdict"]]


if __name__ == "__main__":
    sys.exit(_cli(sys.argv[1:]))
