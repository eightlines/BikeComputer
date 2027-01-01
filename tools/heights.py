"""Looks up ground heights along each trail or road, for make_map.py --heights.

In Canada they come from Natural Resources Canada's HRDEM Mosaic: laser scans from aircraft, in 1 m squares
(2 m where that's all there is). Places that haven't been scanned use the rougher MRDEM, a 30 m map of the
ground across the whole country. In the United States they come from the U.S. Geological Survey's 3D Elevation
Program: 1 m laser scans, then its 10 m map. Nowhere else yet. Needs the rasterio package: pip install rasterio
Contains information licensed under the Open Government Licence - Canada. The U.S. data is public domain.
"""
import collections, json, math, sys, time, urllib.error, urllib.parse, urllib.request

SEARCH = "https://datacube.services.geo.ca/stac/api/search"
SETS = ("hrdem-mosaic-1m", "hrdem-mosaic-2m", "mrdem-30")
US_SEARCH = "https://tnmaccess.nationalmap.gov/api/v1/products"
US_LASER = "Digital Elevation Model (DEM) 1 meter"
US_ROUGH = "https://prd-tnm.s3.amazonaws.com/StagedProducts/Elevation/13/TIFF/current/{0}/USGS_13_{0}.tif"
ROUGH = {"mrdem-30", "usgs-10m"}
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


def american(box):
    """The U.S. laser scans that cover an area. They come as separate surveys in 10 km squares. The survey with
    the most squares here goes first, then the newest, so that there are as few seams as possible."""
    south, west, north, east = box
    ask = urllib.parse.urlencode({"datasets": US_LASER, "bbox": f"{west},{south},{east},{north}",
                                  "prodFormats": "GeoTIFF", "max": 500})
    for wait in (5, 15, 30, 60, 0):  # it's often too busy to answer
        try:
            with urllib.request.urlopen(f"{US_SEARCH}?{ask}", timeout=90) as reply:
                items = json.load(reply)["items"]
            break
        except (OSError, ValueError, KeyError) as err:
            if not wait:
                raise OSError(f"the U.S. Geological Survey's search isn't answering: {err}") from err
            print(f"  The U.S. search is busy ({err}). Trying again in {wait} seconds...", flush=True)
            time.sleep(wait)
    surveys = collections.defaultdict(list)
    for item in items:
        surveys[item["downloadURL"].split("/")[-3]].append(item)
    order = sorted(surveys.values(), key=lambda s: (len(s), max(i["publicationDate"] for i in s)), reverse=True)
    return [item["downloadURL"] for survey in order for item in survey]


def files(box):
    """The elevation files that cover an area, the most detailed first. The U.S. ones are only looked up
    if the Canadian ones leave gaps."""
    south, west, north, east = box
    for name in SETS:
        ask = urllib.parse.urlencode({"collections": name, "bbox": f"{west},{south},{east},{north}", "limit": 20})
        with urllib.request.urlopen(f"{SEARCH}?{ask}", timeout=60) as reply:
            for item in json.load(reply)["features"]:
                if "dtm" in item["assets"]:
                    yield name, item["assets"]["dtm"]["href"]
    if not (17 < north and south < 72 and -180 <= west and east < -64):
        return
    for href in american(box):
        yield "usgs-1m", href
    for lat in range(math.ceil(south), math.ceil(north) + 1):  # named after their north-west corners
        for lon in range(math.floor(west), math.floor(east) + 1):
            href = US_ROUGH.format(f"n{lat:02d}w{-lon:03d}")
            try:
                urllib.request.urlopen(urllib.request.Request(href, method="HEAD"), timeout=60).close()
            except urllib.error.HTTPError as err:
                if err.code in (403, 404):  # no such square: sea, or another country
                    continue
                raise
            yield "usgs-10m", href


def country(name):
    return "us" if name.startswith("usgs") else "ca"


def add(edges, store, download):
    """Gives every edge its "heights", from the saved file and, if asked, from the internet.
    Returns how many edges have them, what share of the length uses the rougher map, and the countries
    whose data it is."""
    saved = json.loads(store.read_text(encoding="utf-8")) if store.exists() else {}
    need = [e for e in edges if key(e) not in saved]
    if need and download:
        new, coarse, lands = look_up(need)
        saved.update(new)
        if lands:
            saved["from"] = sorted({*saved.get("from", []), *lands})
        saved["rough"] = sorted({*saved.get("rough", []), *coarse} & saved.keys())
        store.parent.mkdir(parents=True, exist_ok=True)
        store.write_text(json.dumps(saved, separators=(",", ":")), encoding="utf-8", newline="\n")
    for e in edges:
        h = e["heights"] = saved.get(key(e))
        if h and e.get("span"):  # the ground isn't what you ride on in a tunnel or on a bridge
            e["heights"] = [round(h[0] + (h[-1] - h[0]) * i / (len(h) - 1), 1) for i in range(len(h))]
    rough = set(saved.get("rough", []))
    return (sum(1 for e in edges if e["heights"]),
            sum(e["length"] for e in edges if key(e) in rough) / sum(e["length"] for e in edges),
            saved.get("from", ["ca"]))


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
    found, coarse, lands = numpy.full(len(spots), numpy.nan), numpy.zeros(len(spots), bool), set()
    print("Looking up heights...")
    with rasterio.Env(GDAL_DISABLE_READDIR_ON_OPEN="EMPTY_DIR", GDAL_HTTP_TIMEOUT="60",
                      GDAL_HTTP_MAX_RETRY="3"):
        for name, href in files((min(lats), min(lons), max(lats), max(lons))):
            lost = numpy.isnan(found)
            if name in ROUGH:  # all or nothing for each stretch, so none has a false step along it
                for e, (start, keep, each) in zip(edges, parts):
                    if lost[start:start + keep * each + 1].any():
                        lost[start:start + keep * each + 1] = True
            left = numpy.flatnonzero(lost)
            if not len(left):
                break
            with rasterio.open("/vsicurl/" + href) as grid:
                xs, ys = transform("EPSG:4326", grid.crs, [lons[i] for i in left], [lats[i] for i in left])
                # Columns and rows counted from the middle of the first square
                cols = (numpy.array(xs) - grid.transform.c) / grid.transform.a - 0.5
                rows = (numpy.array(ys) - grid.transform.f) / grid.transform.e - 0.5
                # Other files have the ones past this file's edges
                inside = (rows >= 0) & (cols >= 0) & (rows <= grid.height - 1) & (cols <= grid.width - 1)
                left, rows, cols = left[inside], rows[inside], cols[inside]
                size = 2048
                blocks = {}
                for n, where in enumerate(zip((rows // size).astype(int), (cols // size).astype(int))):
                    blocks.setdefault(where, []).append(n)
                for (r, c), which in blocks.items():
                    area = Window(c * size, r * size, min(size + 1, grid.width - c * size),
                                  min(size + 1, grid.height - r * size))
                    land = grid.read(1, window=area, masked=True).astype(float).filled(numpy.nan)
                    y, x = rows[which] - r * size, cols[which] - c * size
                    y0, x0 = y.astype(int), x.astype(int)
                    y1, x1 = numpy.minimum(y0 + 1, land.shape[0] - 1), numpy.minimum(x0 + 1, land.shape[1] - 1)
                    fy, fx = y - y0, x - x0
                    high = ((land[y0, x0] * (1 - fx) + land[y0, x1] * fx) * (1 - fy)
                            + (land[y1, x0] * (1 - fx) + land[y1, x1] * fx) * fy)
                    good = ~numpy.isnan(high)
                    spot = left[which][good]
                    found[spot], coarse[spot] = high[good], name in ROUGH
                    if len(spot):
                        lands.add(country(name))
                print(f"  {name}: {numpy.count_nonzero(~numpy.isnan(found))} of {len(found)} points so far")
    out, rough = {}, set()
    for e, (start, keep, each) in zip(edges, parts):
        raw = found[start:start + keep * each + 1]
        if not numpy.isnan(raw).any():
            fine = smooth([float(v) for v in raw], e["length"] / keep / each)
            out[key(e)] = [round(v, 1) for v in fine[::each]]
            if coarse[start:start + keep * each + 1].any():
                rough.add(key(e))
    return out, rough, lands
