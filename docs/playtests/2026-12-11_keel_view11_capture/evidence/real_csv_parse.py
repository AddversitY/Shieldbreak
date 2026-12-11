import sys
sys.path.insert(0, sys.argv[1])
import validate_view_capture as v

for path, want in zip(sys.argv[2::2], sys.argv[3::2]):
    header, data, meta = v.parse_csv(path)
    ft = v.column(header, data, "FrameTime")
    acc, i = 0.0, 0
    while i < len(ft) and acc < 30000.0:
        acc += ft[i]
        i += 1
    rest = sorted(ft[i:])
    med = v.percentile(rest, 0.5)
    print(path.rsplit('/', 1)[-1], "rows", len(data), "cols", len(header), "meta keys", len(meta),
          "res", meta.get("systemresolution.resx"), meta.get("systemresolution.resy"),
          "median(after 30 s) %.4f" % med, "published", want, "match" if abs(med - float(want)) < 0.00006 else "MISMATCH")
