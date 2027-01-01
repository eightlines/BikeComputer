"""Contour lines and shaded hills for the browser map, for make_map.py --terrain.

Uses the same laser scans as heights.py, so it's for Canada and the United States.
Needs two packages: pip install rasterio contourpy
"""
import base64, json, math, sys, warnings

import heights

CELLS = (5, 10, 20, 30)  # metres between the heights used: the first that isn't too much for a web page
MOST = 3.5e6    # cells
MARGIN = 250    # metres of land to show around the trails
SHAPE = 1.2     # at least this much wider than tall, to fill a computer screen
STEPS = ((150, 2), (400, 5), (1000, 10), (9999, 20))  # metres between contour lines, by how hilly it is
                # Every fifth line is heavier
SHORTEST = 90   # metres; smaller rings are mostly bumps
DEGREE = 111319.5
LAND = ((16, 52, 46), (30, 68, 50), (58, 80, 50), (92, 90, 56))  # low to high


def simplify(line, tolerance):
    """Douglas-Peucker, on points in metres."""
    keep, jobs = {0, len(line) - 1}, [(0, len(line) - 1)]
    while jobs:
        a, b = jobs.pop()
        (ax, ay), (bx, by) = line[a], line[b]
        dx, dy = bx - ax, by - ay
        size, worst, at = math.hypot(dx, dy), tolerance, 0
        for i in range(a + 1, b):
            px, py = line[i][0] - ax, line[i][1] - ay
            far = abs(px * dy - py * dx) / size if size > 1 else math.hypot(px, py)
            if far > worst:
                worst, at = far, i
        if at:
            keep.add(at)
            jobs += [(a, at), (at, b)]
    return [line[i] for i in sorted(keep)]


def soften(land, numpy, times):
    for _ in range(times):
        p = numpy.pad(land, 1, mode="edge")
        p = (p[:-2] + 2 * p[1:-1] + p[2:]) / 4
        land = (p[:, :-2] + 2 * p[:, 1:-1] + p[:, 2:]) / 4
    return land


def get(edges, store, download):
    """The terrain for the page: saved earlier, or downloaded if asked. None if there isn't any."""
    if download:
        store.parent.mkdir(parents=True, exist_ok=True)
        store.write_text(json.dumps(make(edges), separators=(",", ":")), encoding="utf-8", newline="\n")
    return json.loads(store.read_text(encoding="utf-8")) if store.exists() else None


def make(edges):
    try:
        import numpy, rasterio
        from contourpy import contour_generator
        from rasterio.enums import Resampling
        from rasterio.transform import from_origin
        from rasterio.warp import reproject, transform_bounds
        from rasterio.windows import Window, intersect
    except ImportError:
        sys.exit("The terrain needs two packages. Install them with: python -m pip install rasterio contourpy")
    lats = [p[0] for e in edges for p in e["line"]]
    lons = [p[1] for e in edges for p in e["line"]]
    wide = DEGREE * math.cos(math.radians((min(lats) + max(lats)) / 2))
    south, north = min(lats) - MARGIN / DEGREE, max(lats) + MARGIN / DEGREE
    west, east = min(lons) - MARGIN / wide, max(lons) + MARGIN / wide
    more = ((north - south) * DEGREE * SHAPE - (east - west) * wide) / 2 / wide
    if more > 0:
        west, east = west - more, east + more
    for cell in CELLS:
        rows, cols = round((north - south) * DEGREE / cell), round((east - west) * wide / cell)
        if rows * cols <= MOST:
            break
    else:
        sys.exit("That area is too big for --terrain. Choose a smaller one.")
    # Rows and columns follow latitude and longitude, so the page can lay it straight under the trails
    grid = from_origin(west, north, (east - west) / cols, (north - south) / rows)
    land, rough, lands = numpy.full((rows, cols), numpy.nan, "float32"), 0.0, set()
    print("Downloading the terrain...")
    with rasterio.Env(GDAL_DISABLE_READDIR_ON_OPEN="EMPTY_DIR", GDAL_HTTP_TIMEOUT="60", GDAL_HTTP_MAX_RETRY="3"):
        for name, href in heights.files((south, west, north, east)):
            if not numpy.isnan(land).any():
                break
            with rasterio.open("/vsicurl/" + href) as source:
                box = source.window(*transform_bounds("EPSG:4326", source.crs, west, south, east, north))
                whole = Window(0, 0, source.width, source.height)
                if not intersect(box, whole):
                    continue
                area = box.intersection(whole).round_offsets().round_lengths()
                if area.width < 1 or area.height < 1:
                    continue
                # Metres across each square. The rougher U.S. map counts in degrees
                down, across = source.res if source.crs.is_projected else (source.res[0] * DEGREE, source.res[1] * wide)
                shape = tuple(max(1, round(size * each / max(each, cell * 0.8)))
                              for size, each in ((area.height, down), (area.width, across)))
                raw = source.read(1, window=area, out_shape=shape, resampling=Resampling.average, masked=True)
                place = source.window_transform(area) * rasterio.Affine.scale(area.width / shape[1], area.height / shape[0])
                new = numpy.full_like(land, numpy.nan)
                reproject(raw.astype("float32").filled(numpy.nan), new, src_transform=place, src_crs=source.crs,
                          src_nodata=numpy.nan, dst_transform=grid, dst_crs="EPSG:4326", dst_nodata=numpy.nan,
                          resampling=Resampling.bilinear)
                filled = numpy.isnan(land) & ~numpy.isnan(new)
                if filled.any():
                    lands.add(heights.country(name))
                if name in heights.ROUGH:
                    rough += float(filled.mean())
                land = numpy.where(numpy.isnan(land), new, land)
            print(f"  {name}: {100 * (1 - numpy.isnan(land).mean()):.1f}% of the area so far")
    if numpy.isnan(land).all():
        sys.exit("There are no heights for this area, so --terrain can't be used here. It only works in Canada and the United States.")
    low, high = float(numpy.nanmin(land)), float(numpy.nanmax(land))
    gaps = numpy.isnan(land)
    full = numpy.where(gaps, numpy.nanmean(land), land).astype(float)

    step = next(s for most, s in STEPS if high - low <= most)
    # Light from the north-west, as on printed maps. Gentle land gets its slopes doubled so they show
    boost = 2 if high - low < 300 else 1
    shaped = soften(full, numpy, 1)
    down, across = numpy.gradient(shaped, cell)
    across, down = -boost * across, boost * down  # the way the surface faces: east, and north
    light = (-across * 0.5 + down * 0.5 + 0.7071) / numpy.sqrt(across ** 2 + down ** 2 + 1)
    light = numpy.clip(light / 0.7071, 0.35, 1.5)
    floor, roof = numpy.nanpercentile(land, (2, 98))
    tall = numpy.clip((full - floor) / max(1, roof - floor), 0, 1)
    marks = numpy.linspace(0, 1, len(LAND))
    paint = numpy.stack([numpy.interp(tall, marks, [c[i] for c in LAND]) * light for i in range(3)])
    for i in range(3):
        paint[i][gaps] = (33, 34, 38)[i]  # like the page
    warnings.simplefilter("ignore", rasterio.errors.NotGeoreferencedWarning)  # it's only a picture
    with rasterio.MemoryFile() as file:
        with file.open(driver="JPEG", width=cols, height=rows, count=3, dtype="uint8", quality=78,
                       photometric="YCBCR") as image:
            image.write(numpy.clip(paint, 0, 255).astype("uint8"))
        picture = base64.b64encode(file.read()).decode()

    # Each line is its height, then its first point and the steps from there, in metres from the north-west
    lines = []
    smooth = numpy.where(gaps, numpy.nan, soften(full, numpy, 3))
    find = contour_generator(z=numpy.ma.masked_invalid(smooth))
    for level in range(math.ceil(low / step) * step, int(high) + 1, step):
        for line in find.lines(level):
            points = [((x + 0.5) * cell, (y + 0.5) * cell) for x, y in line.tolist()]
            if sum(math.dist(a, b) for a, b in zip(points, points[1:])) < SHORTEST * cell / CELLS[0]:
                continue
            points = [(round(x), round(y)) for x, y in simplify(points, 0.3 * cell)]
            lines.append([level, *points[0]] + [v for a, b in zip(points, points[1:]) for v in (b[0] - a[0], b[1] - a[1])])
    return {"box": [round(v, 7) for v in (north, west, south, east)], "size": [cols * cell, rows * cell],
            "low": round(low), "high": round(high), "step": step, "rough": round(rough, 2), "from": sorted(lands), "picture": picture, "lines": lines}
