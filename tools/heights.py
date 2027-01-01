"""Looks up ground heights along each trail or road, for make_map.py --heights.

Heights come from Natural Resources Canada's HRDEM Mosaic: laser scans from aircraft, in 1 m squares
(2 m where that's all there is). Places that haven't been scanned use the rougher MRDEM, a 30 m map of the
ground across the whole country. Canada only. Needs the rasterio package: pip install rasterio
Contains information licensed under the Open Government Licence - Canada.
"""
import json, math, sys, urllib.parse, urllib.request

SEARCH = "https://datacube.services.geo.ca/stac/api/search"
SETS = ("hrdem-mosaic-1m", "hrdem-mosaic-2m", "mrdem-30")
ROUGH = "mrdem-30"
LOOK = 2     # metres between look-ups
KEEP = 10    # metres between the heights kept, about
SMOOTH = 15  # metres either side to average over


def metres(a, b):
    return math.hypot((b[0] - a[0]) * 111319.5,
                      (b[1] - a[1]) * 111319.5 * math.cos(math.radians((a[0] + b[0]) / 2)))


def key(edge):
    """A name for a stretch that stays the same as long as its shape does."""
    line = edge["line"]
    mid = line[len(line) // 2]
    return ",".join(f"{v:.6f}" for p in (line[0], mid, line[-1]) for v in p) + f",{edge['length']:.0f}"


def walk(line, count):
    """count + 1 evenly spaced points along a line."""
    sizes = [metres(a, b) for a, b in zip(line, line[1:])]
    total, out, i, done = sum(sizes), [], 0, 0.0
    for n in range(count + 1):
        want = total * n / count
        while i < len(sizes) - 1 and done + sizes[i] < want:
            done += sizes[i]
            i += 1
        t = min(1.0, max(0.0, (want - done) / sizes[i])) if sizes[i] else 0.0
        a, b = line[i], line[i + 1]
        out.append((a[0] + (b[0] - a[0]) * t, a[1] + (b[1] - a[1]) * t))
    return out


def smooth(raw, step):
    """Averages nearby heights. The reach shrinks towards the ends, so stretches still meet there."""
    out, last = [], len(raw) - 1
    for i in range(len(raw)):
        r = min(i, last - i, max(1, round(SMOOTH / step)))
        parts = [(r + 1 - abs(d), raw[i + d]) for d in range(-r, r + 1)]
        out.append(sum(w * h for w, h in parts) / sum(w for w, _ in parts))
    return out


def files(box):
    """The elevation files that cover an area, the most detailed first."""
    south, west, north, east = box
    for name in SETS:
        ask = urllib.parse.urlencode({"collections": name, "bbox": f"{west},{south},{east},{north}", "limit": 20})
        with urllib.request.urlopen(f"{SEARCH}?{ask}", timeout=60) as reply:
            for item in json.load(reply)["features"]:
                if "dtm" in item["assets"]:
                    yield name, item["assets"]["dtm"]["href"]


def add(edges, store, download):
    """Gives every edge its "heights", from the saved file and, if asked, from the internet.
    Returns how many edges have them, and what share of the length uses the rougher map."""
    saved = json.loads(store.read_text(encoding="utf-8")) if store.exists() else {}
    need = [e for e in edges if key(e) not in saved]
    if need and download:
        new, coarse = look_up(need)
        saved.update(new)
        saved["rough"] = sorted({*saved.get("rough", []), *coarse} & saved.keys())
        store.parent.mkdir(parents=True, exist_ok=True)
        store.write_text(json.dumps(saved, separators=(",", ":")), encoding="utf-8", newline="\n")
    for e in edges:
        h = e["heights"] = saved.get(key(e))
        if h and e.get("span"):  # the ground isn't what you ride on in a tunnel or on a bridge
            e["heights"] = [round(h[0] + (h[-1] - h[0]) * i / (len(h) - 1), 1) for i in range(len(h))]
    rough = set(saved.get("rough", []))
    return (sum(1 for e in edges if e["heights"]),
            sum(e["length"] for e in edges if key(e) in rough) / sum(e["length"] for e in edges))


def look_up(edges):
    try:
        import numpy, rasterio
        from rasterio.warp import transform
        from rasterio.windows import Window
    except ImportError:
        sys.exit("Heights need the rasterio package. Install it with: python -m pip install rasterio")
    spots, parts = [], []
    for e in edges:
        # A whole number of look-ups for each height that's kept
        keep = max(1, round(e["length"] / KEEP))
        each = max(1, math.ceil(e["length"] / keep / LOOK))
        parts.append((len(spots), keep, each))
        spots += walk(e["line"], keep * each)
    lats, lons = [p[0] for p in spots], [p[1] for p in spots]
    found, coarse = numpy.full(len(spots), numpy.nan), set()
    print("Looking up heights from Natural Resources Canada...")
    with rasterio.Env(GDAL_DISABLE_READDIR_ON_OPEN="EMPTY_DIR", GDAL_HTTP_TIMEOUT="60",
                      GDAL_HTTP_MAX_RETRY="3"):
        for name, href in files((min(lats), min(lons), max(lats), max(lons))):
            lost = numpy.isnan(found)
            if name == ROUGH:  # all or nothing for each stretch, so none has a false step along it
                for e, (start, keep, each) in zip(edges, parts):
                    if lost[start:start + keep * each + 1].any():
                        lost[start:start + keep * each + 1] = True
                        coarse.add(key(e))
            left = numpy.flatnonzero(lost)
            if not len(left):
                break
            with rasterio.open("/vsicurl/" + href) as grid:
                xs, ys = transform("EPSG:4326", grid.crs, [lons[i] for i in left], [lats[i] for i in left])
                # Columns and rows counted from the middle of the first square
                cols = (numpy.array(xs) - grid.transform.c) / grid.transform.a - 0.5
                rows = (numpy.array(ys) - grid.transform.f) / grid.transform.e - 0.5
                size = 2048
                blocks = {}
                for n, where in enumerate(zip((rows // size).astype(int), (cols // size).astype(int))):
                    blocks.setdefault(where, []).append(n)
                for (r, c), which in blocks.items():
                    if r < 0 or c < 0 or r * size >= grid.height or c * size >= grid.width:
                        continue
                    area = Window(c * size, r * size, min(size + 1, grid.width - c * size),
                                  min(size + 1, grid.height - r * size))
                    land = grid.read(1, window=area, masked=True).astype(float).filled(numpy.nan)
                    y, x = rows[which] - r * size, cols[which] - c * size
                    y0, x0 = y.astype(int), x.astype(int)
                    y1, x1 = numpy.minimum(y0 + 1, land.shape[0] - 1), numpy.minimum(x0 + 1, land.shape[1] - 1)
                    fy, fx = y - y0, x - x0
                    found[left[which]] = ((land[y0, x0] * (1 - fx) + land[y0, x1] * fx) * (1 - fy)
                                          + (land[y1, x0] * (1 - fx) + land[y1, x1] * fx) * fy)
                print(f"  {name}: {numpy.count_nonzero(~numpy.isnan(found))} of {len(found)} points so far")
    out = {}
    for e, (start, keep, each) in zip(edges, parts):
        raw = found[start:start + keep * each + 1]
        if not numpy.isnan(raw).any():
            fine = smooth([float(v) for v in raw], e["length"] / keep / each)
            out[key(e)] = [round(v, 1) for v in fine[::each]]
    return out, coarse
