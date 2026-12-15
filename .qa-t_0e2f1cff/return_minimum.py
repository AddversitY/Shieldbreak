"""Compare the same finite positive API duration on the exact parent and candidate."""
import importlib.util
from fractions import Fraction
from pathlib import Path
import sys

for path in sys.argv[1:]:
    spec = importlib.util.spec_from_file_location('gpuqa', Path(path).resolve())
    assert spec is not None and spec.loader is not None
    m = importlib.util.module_from_spec(spec)
    spec.loader.exec_module(m)
    d = 10**sys.int_info.default_max_str_digits
    for label, f in [('control', Fraction(1)), ('extended', Fraction(d+1, d))]:
        try:
            monitor = m.Monitor(gate='keel', require_owner=False, max_interval_s=m.Limit(f, 'valid exact seconds'))
        except ValueError as e:
            print(label, type(e).__name__, str(e))
        else:
            print(label, 'accepted; exact=', monitor.max_interval_s == f)
