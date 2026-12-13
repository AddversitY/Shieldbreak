"""Report I/O fault layer around the pinned map-throw children (t_f9a9f4c2).

Usage: python3 -I -B child.py FAULT_JSON INNER_CHILD INNER_ARGS...
INNER_CHILD is docs/playtests/map-throw/import_child.py or nanite_child.py, run unmodified with runpy (they simulate
only the `unreal` module and run the product script byte for byte). This layer adds real-file faults on the report
"family" in Saved/Logs: the report itself (MapArtImport.txt / KeelShellNanite.txt) and any file in the same folder
whose name ends with "." + that name (the candidate's own temporary files). Every open of a family file for writing is
counted (1 = the start marker); FAULT_JSON selects which one and how it fails:
  {"at": N, "op": "open"}            the Nth open raises PermissionError (nothing is created or truncated)
  {"at": N, "op": "write", "keep": K} the Nth file's write really writes its first K characters to disk (flushed),
                                     then raises OSError(ENOSPC)
  {"at": N, "op": "flush", "keep": K} writes are held; the first flush (explicit, or the one close does) really writes
                                     K characters, then raises OSError(ENOSPC); the file is still closed afterwards
  {"at": N, "op": "close"}           everything is written and the real file closed, then close raises OSError(EIO)
  {"at": N, "op": "replace"}         os.replace(<that file>, <report>) raises PermissionError without renaming
  {"at": N, "op": "rlimit", "limit": L}  real kernel limit: RLIMIT_FSIZE is set to L bytes around every operation on
                                     the Nth file (SIGXFSZ ignored), so the kernel itself refuses bytes past L (EFBIG)
  {"collide": HEX, "pid": P}         os.getpid() returns P and os.urandom() returns bytes.fromhex(HEX) (to aim the
                                     candidate's temporary name at a pre-existing file)
Writes PROJECT/io.json: every family open/replace/remove with its path kind, the report's bytes at each fault, the
fault that fired (exactly once is expected) and whether the exception that ended the run is that fault object.
"""
import builtins
import errno
import hashlib
import json
import os
import resource
import runpy
import signal
import sys
import traceback
from pathlib import Path

fault = json.loads(sys.argv[1])
inner, inner_args = sys.argv[2], sys.argv[3:]
project = Path(inner_args[1])
logs = (project / "Saved" / "Logs").resolve()
REPORT = "MapArtImport.txt" if inner.endswith("import_child.py") else "KeelShellNanite.txt"
report = logs / REPORT
real_open, real_replace, real_remove = builtins.open, os.replace, os.remove
real_urandom, real_getpid = os.urandom, os.getpid
log = []      # ordered family operations
fired = []    # [record, exception object]
efbig = []    # kernel EFBIG records under the rlimit fault
opens = [0]
by_path = {}  # family path -> open index


def kind(path):
    p = Path(path)
    p = p.parent.resolve() / p.name if p.parent.exists() else p
    if p.parent != logs:
        return None
    if p.name == REPORT:
        return "report"
    if p.name.endswith("." + REPORT):
        return "temp"
    return None


def report_bytes():
    if not report.is_file():
        return None
    data = report.read_bytes()
    return dict(size=len(data), sha256=hashlib.sha256(data).hexdigest())


def fire(op, path, n, exc):
    rec = dict(op=op, at=n, path_kind=kind(path), name=Path(path).name, report_now=report_bytes())
    fired.append([rec, exc])
    log.append(["FAULT", op, n, kind(path)])
    raise exc


class Limited:
    """RLIMIT_FSIZE lowered only for the duration of one operation on one file; a kernel EFBIG raised inside it is
    recorded (as proof the limit hit this file) and propagates unchanged."""
    def __init__(self, limit, owner, what):
        self.limit, self.owner, self.what = limit, owner, what

    def __enter__(self):
        self.old = resource.getrlimit(resource.RLIMIT_FSIZE)
        resource.setrlimit(resource.RLIMIT_FSIZE, (self.limit, self.old[1]))

    def __exit__(self, et, ev, tb):
        resource.setrlimit(resource.RLIMIT_FSIZE, self.old)
        if isinstance(ev, OSError) and ev.errno == errno.EFBIG:
            rec = dict(op="rlimit", at=self.owner.n, path_kind=kind(self.owner.path),
                       name=Path(self.owner.path).name, during=self.what, report_now=report_bytes(),
                       on_disk=os.path.getsize(self.owner.path))
            log.append(["EFBIG", self.what, self.owner.n, rec["path_kind"], rec["on_disk"]])
            efbig.append(rec)
        return False


class Faulty:
    def __init__(self, f, path, n):
        self.f, self.path, self.n = f, path, n
        self.mine = fault.get("at") == n
        self.op = fault.get("op") if self.mine else None
        self.held = []
        self.flush_done = False

    def _limited(self, what):
        return Limited(fault["limit"], self, what) if self.op == "rlimit" else _Null()

    def __enter__(self):
        return self

    def __exit__(self, et, ev, tb):
        self.close()
        return False

    def write(self, text):
        log.append(["write", self.n, len(text)])
        if self.op == "write":
            self.f.write(text[:fault["keep"]])
            self.f.flush()
            fire("write", self.path, self.n, OSError(errno.ENOSPC, "injected: no space left after a partial write"))
        if self.op == "flush":
            self.held.append(text)
            return len(text)
        with self._limited("write"):
            return self.f.write(text)

    def flush(self):
        log.append(["flush", self.n])
        self._flush_held()
        with self._limited("flush"):
            self.f.flush()

    def _flush_held(self):
        if self.op == "flush" and not self.flush_done:
            self.flush_done = True
            data = "".join(self.held)
            self.f.write(data[:fault["keep"]])
            self.f.flush()
            fire("flush", self.path, self.n, OSError(errno.ENOSPC, "injected: no space left at flush"))

    def close(self):
        if self.f.closed:
            return
        log.append(["close", self.n])
        try:
            self._flush_held()
        except BaseException:
            self.f.close()
            raise
        with self._limited("close"):
            self.f.close()
        if self.op == "close":
            fire("close", self.path, self.n, OSError(errno.EIO, "injected: error reported at close"))

    @property
    def closed(self):
        return self.f.closed


class _Null:
    def __enter__(self):
        return None

    def __exit__(self, *a):
        return False


def open_hook(file, mode="r", *args, **kwargs):
    k = kind(file) if isinstance(file, (str, os.PathLike)) else None
    if k is None or not any(c in mode for c in "wax+"):
        return real_open(file, mode, *args, **kwargs)
    opens[0] += 1
    n = opens[0]
    log.append(["open", n, k, mode, Path(file).name if k == "temp" else REPORT, os.path.exists(file)])
    if fault.get("at") == n and fault.get("op") == "open":
        fire("open", file, n, PermissionError(errno.EACCES, "injected: open refused", str(file)))
    f = Faulty(real_open(file, mode, *args, **kwargs), str(file), n)
    by_path[os.path.abspath(file)] = n
    return f


def replace_hook(src, dst, *a, **kw):
    if kind(dst) == "report" or kind(src):
        n = by_path.get(os.path.abspath(src))
        log.append(["replace", n, kind(src), kind(dst)])
        if fault.get("op") == "replace" and fault.get("at") == n:
            fire("replace", src, n, PermissionError(errno.EACCES, "injected: replace refused (report in use)"))
    return real_replace(src, dst, *a, **kw)


def remove_hook(path, *a, **kw):
    if kind(path):
        log.append(["remove", by_path.get(os.path.abspath(path)), kind(path), os.path.exists(path)])
    return real_remove(path, *a, **kw)


builtins.open = open_hook
os.replace = replace_hook
os.remove = remove_hook
if "collide" in fault:
    os.urandom = lambda n: bytes.fromhex(fault["collide"])[:n]
    os.getpid = lambda: fault["pid"]
if fault.get("op") == "rlimit":
    signal.signal(signal.SIGXFSZ, signal.SIG_IGN)

ending = None
try:
    sys.argv = [inner] + inner_args
    runpy.run_path(inner, run_name="__main__")
except BaseException as e:
    ending = e
    raise
finally:
    builtins.open, os.replace, os.remove = real_open, real_replace, real_remove
    os.urandom, os.getpid = real_urandom, real_getpid
    frames = [[f.filename, f.name] for f in traceback.extract_tb(ending.__traceback__)] if ending else []
    out = dict(log=log, fired=[r for r, _ in fired], efbig=efbig, opens=opens[0],
               ended_by_fault=bool(fired) and ending is fired[-1][1],
               ending="%s: %s" % (type(ending).__name__, ending) if ending else None,
               ending_errno=getattr(ending, "errno", None), frames=frames)
    (project / "io.json").write_text(json.dumps(out, sort_keys=True))
