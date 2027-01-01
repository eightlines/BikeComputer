"""Lays trails out like an underground map, for the bike computer's Tube page.

The browser map does the same in maps/trail-map.js. Trails are lines, junctions are stations, and
everything runs level, upright or at 45 degrees. Positions are in grid squares, not to scale.
"""
import math, re

LENGTH = 3.2        # grid squares between neighbouring bends and stations
MERGE_M = 20        # junctions this close together share a station
LABEL_PX = 24       # pixels in a grid square on the screen, see TUBE_NEAR in ui.c


def rounded(v):
    return math.floor(v + 0.5)


def sign(v):
    return (v > 0) - (v < 0)


def cross(ax, ay, bx, by, cx, cy, dx, dy):
    a = (bx - ax) * (cy - ay) - (by - ay) * (cx - ax)
    b = (bx - ax) * (dy - ay) - (by - ay) * (dx - ax)
    if not (a > 0 > b or a < 0 < b):
        return False
    a = (dx - cx) * (ay - cy) - (dy - cy) * (ax - cx)
    b = (dx - cx) * (by - cy) - (dy - cy) * (bx - cx)
    return a > 0 > b or a < 0 < b


def off(px, py, ax, ay, bx, by):
    """How far a point is from the middle part of a line."""
    dx, dy = bx - ax, by - ay
    size = dx * dx + dy * dy or 1
    t = ((px - ax) * dx + (py - ay) * dy) / size
    return 9 if t <= 0 or t >= 1 else abs((px - ax) * dy - (py - ay) * dx) / math.sqrt(size)


def main_network(edges, count):
    """The edges of the connected group with the most named trail."""
    at = [[] for _ in range(count)]
    for i, e in enumerate(edges):
        at[e["from"]].append(i)
        at[e["to"]].append(i)
    seen, best, most = set(), [], 0
    for n in range(count):
        if n in seen:
            continue
        stack, found = [n], {}
        seen.add(n)
        while stack:
            for i in at[stack.pop()]:
                found[i] = 1
                for o in (edges[i]["from"], edges[i]["to"]):
                    if o not in seen:
                        seen.add(o)
                        stack.append(o)
        size = sum(edges[i]["length"] for i in found if edges[i]["name"])
        if size > most:
            most, best = size, list(found)
    return best


def along(p, t):
    steps = [math.dist(a, b) for a, b in zip(p, p[1:])]
    left = sum(steps) * t
    for a, b, d in zip(p, p[1:], steps):
        if left <= d and d:
            return a[0] + (b[0] - a[0]) * left / d, a[1] + (b[1] - a[1]) * left / d
        left -= d
    return p[-1]


class Line:
    def __init__(self, i, e, xy):
        self.a, self.b, self.name, self.level = e["from"], e["to"], e["name"], e["level"]
        self.one, self.size, self.p = e["oneway"], e["length"], [xy(q) for q in e["line"]]
        self.parts = [(i, False, e["length"])]  # map edges along it, and whether they run backwards
        self.gone, self.points = False, []

    def turn(self):
        self.a, self.b, self.one = self.b, self.a, -self.one
        self.p = self.p[::-1]
        self.parts = [(i, not r, s) for i, r, s in self.parts[::-1]]


def layout(edges, nodes):
    """Returns the lines, the stations, and the group of merged map nodes that each node is in."""
    k = math.cos(math.radians(nodes[0][0]))
    xy = lambda q: ((q[1] - nodes[0][1]) * 111319.5 * k, (nodes[0][0] - q[0]) * 111319.5)
    spots = [xy(n) for n in nodes]
    lines = [Line(i, edges[i], xy) for i in main_network(edges, len(nodes))]
    own = {}
    for l in lines:
        own[l.name] = own.get(l.name, 0) + 1

    up = list(range(len(nodes)))

    def root(x):
        while up[x] != x:
            up[x] = up[up[x]]
            x = up[x]
        return x

    crowd = [[i] for i in range(len(nodes))]
    for l in sorted(lines, key=lambda l: l.size):
        a, b = root(l.a), root(l.b)
        if (l.size < 25 and (not l.name or own[l.name] > 1) and a != b and
                all(math.dist(spots[i], spots[j]) < MERGE_M for i in crowd[a] for j in crowd[b])):
            crowd[b] += crowd[a]
            up[a] = b
            own[l.name] -= 1
            l.gone = True
    lines = [l for l in lines if not l.gone]
    for l in lines:
        l.a, l.b = root(l.a), root(l.b)
    lines = [l for l in lines if l.a != l.b or (l.name and (l.size > 80 or own[l.name] == 1))]

    # Leave out unnamed paths that go nowhere, and stops where nothing happens.
    again = True
    while again:
        again = False
        at = {}
        for l in lines:
            at.setdefault(l.a, []).append(l)
            at.setdefault(l.b, []).append(l)
        keep = [l for l in lines if l.name or (len(at[l.a]) > 1 and len(at[l.b]) > 1 and l.a != l.b)]
        if len(keep) < len(lines):
            lines, again = keep, True
            continue
        for v, here in at.items():
            if len(here) != 2 or here[0] is here[1]:
                continue
            x, y = here
            if (x.name, x.level) != (y.name, y.level) or x.a == x.b or y.a == y.b:
                continue
            if x.b != v:
                x.turn()
            if y.a != v:
                y.turn()
            x.p, x.b, x.size, x.parts = x.p + y.p, y.b, x.size + y.size, x.parts + y.parts
            x.one = x.one if x.one == y.one else 0
            lines.remove(y)
            again = True
            break

    # Stations, then the bends that keep a trail's rough shape and keep neighbours apart.
    X, Y, stations, ident = [], [], [], {}
    for l in lines:
        for v in (l.a, l.b):
            if v not in ident:
                ident[v] = len(X)
                group = sorted(crowd[v])
                X.append(sum(spots[i][0] for i in group) / len(group))
                Y.append(sum(spots[i][1] for i in group) / len(group))
                stations.append(v)
    real = len(X)
    pairs = {}
    for l in lines:
        key = tuple(sorted((l.a, l.b)))
        pairs[key] = pairs.get(key, 0) + 1
    A, B, owner = [], [], []
    for l in lines:
        bends = 3 if l.a == l.b else 1 if l.size > 120 or pairs[tuple(sorted((l.a, l.b)))] > 1 else 0
        l.v = [ident[l.a]]
        for j in range(1, bends + 1):
            x, y = along(l.p, j / (bends + 1))
            X.append(x)
            Y.append(y)
            l.v.append(len(X) - 1)
        l.v.append(ident[l.b])
        for a, b in zip(l.v, l.v[1:]):
            A.append(a)
            B.append(b)
            owner.append(l)
    count, legs = len(X), len(A)
    inc = [[] for _ in range(count)]
    for s in range(legs):
        inc[A[s]].append(s)
        inc[B[s]].append(s)
    sizes = sorted(math.hypot(X[a] - X[b], Y[a] - Y[b]) for a, b in zip(A, B))
    scale = LENGTH / (sizes[legs // 2] or 1)
    X, Y = [x * scale for x in X], [y * scale for y in Y]

    # Spread crowded parts out and pull empty parts in.
    for _ in range(260):
        fx, fy = [0.0] * count, [0.0] * count
        for a, b in zip(A, B):
            dx, dy = X[b] - X[a], Y[b] - Y[a]
            d = math.hypot(dx, dy) or 0.01
            p = (d - LENGTH) / d * 0.12
            fx[a] += dx * p
            fy[a] += dy * p
            fx[b] -= dx * p
            fy[b] -= dy * p
        order = sorted(range(count), key=X.__getitem__)
        for n, i in enumerate(order):
            for j in order[n + 1:]:
                dx = X[j] - X[i]
                if dx > 3.3:
                    break
                dy = Y[j] - Y[i]
                d = math.hypot(dx, dy)
                if d > 3.3:
                    continue
                if d < 0.05:
                    dx, dy, d = 0.05 * math.cos(i), 0.05 * math.sin(i), 0.05
                p = (3.3 - d) / d * 0.1
                fx[i] -= dx * p
                fy[i] -= dy * p
                fx[j] += dx * p
                fy[j] += dy * p
        for i in range(count):
            m = math.hypot(fx[i], fy[i])
            c = 0.4 / m if m > 0.4 else 1
            X[i] += fx[i] * c
            Y[i] += fy[i] * c

    # Onto the grid, then nudge each point about while it makes the picture tidier.
    HX, HY, taken = X[:], Y[:], set()
    for i in sorted(range(count), key=lambda i: -len(inc[i])):
        spot = None
        for r in range(12):
            near = [(math.hypot(x - X[i], y - Y[i]), x, y)
                    for x in range(rounded(X[i]) - r, rounded(X[i]) + r + 1)
                    for y in range(rounded(Y[i]) - r, rounded(Y[i]) + r + 1) if (x, y) not in taken]
            if near:
                spot = min(near)
                break
        if spot is None:
            raise ValueError("too crowded")
        X[i], Y[i] = spot[1:]
        taken.add((X[i], Y[i]))
    same = lambda s, t: owner[s] is owner[t] or (owner[s].name and owner[s].name == owner[t].name)
    turns = [[(s, t, same(s, t)) for n, s in enumerate(l) for t in l[n + 1:]] for l in inc]

    def corner(i):
        if not turns[i]:
            return 0
        way = {}
        for s in inc[i]:
            o = B[s] if A[s] == i else A[s]
            way[s] = math.atan2(Y[o] - Y[i], X[o] - X[i])
        c = 0
        for s, t, one in turns[i]:
            d = abs(way[s] - way[t])
            if d > math.pi:
                d = 2 * math.pi - d
            if one:
                c += (0, 1, 4, 12, 30)[rounded((math.pi - d) / (math.pi / 4))] * (0.6 if i < real else 1)
            if d < 0.7:
                c += (0.7 - d) * 45
        return c

    def cost(i, most=1e9):
        vx, vy = X[i], Y[i]
        c = 0.05 * ((vx - HX[i]) ** 2 + (vy - HY[i]) ** 2) + corner(i)
        for s in inc[i]:
            o = B[s] if A[s] == i else A[s]
            dx, dy = X[o] - vx, Y[o] - vy
            c += (2 * (math.hypot(dx, dy) / LENGTH - 1) ** 2
                  + 7 * abs(math.sin(4 * math.atan2(dy, dx))) + corner(o))
            if c >= most:
                return c
        for s in inc[i]:
            sa, sb = A[s], B[s]
            o = sb if sa == i else sa
            ox, oy = X[o], Y[o]
            left, right = (vx, ox) if vx < ox else (ox, vx)
            top, bottom = (vy, oy) if vy < oy else (oy, vy)
            for ta, tb in zip(A, B):
                tx, ux = X[ta], X[tb]
                if (tx < left and ux < left) or (tx > right and ux > right):
                    continue
                ty, uy = Y[ta], Y[tb]
                if (ty < top and uy < top) or (ty > bottom and uy > bottom):
                    continue
                if ta == sa or ta == sb or tb == sa or tb == sb:
                    continue
                if cross(vx, vy, ox, oy, tx, ty, ux, uy):
                    c += 22
            if c >= most:
                return c
            for j in range(count):
                x = X[j]
                if x < left - 1 or x > right + 1 or j == sa or j == sb:
                    continue
                y = Y[j]
                if top - 1 <= y <= bottom + 1 and off(x, y, vx, vy, ox, oy) < 0.95:
                    c += 14
        for ta, tb in zip(A, B):
            tx, ux = X[ta], X[tb]
            if (tx < vx - 1 and ux < vx - 1) or (tx > vx + 1 and ux > vx + 1) or ta == i or tb == i:
                continue
            if off(vx, vy, tx, Y[ta], ux, Y[tb]) < 0.95:
                c += 14
        return c

    for t in range(26):
        r, moved = 4 if t < 8 else 3 if t < 16 else 2 if t < 22 else 1, False
        for i in range(count):
            x0, y0 = X[i], Y[i]
            best, bx, by = cost(i), x0, y0
            for x in range(x0 - r, x0 + r + 1):
                for y in range(y0 - r, y0 + r + 1):
                    if (x, y) in taken:
                        continue
                    X[i], Y[i] = x, y
                    c = cost(i, best)
                    if c < best - 1e-6:
                        best, bx, by = c, x, y
            X[i], Y[i] = bx, by
            if (bx, by) != (x0, y0):
                taken.discard((x0, y0))
                taken.add((bx, by))
                moved = True
        if not moved and t > 21:
            break

    route(lines, X, Y)
    return lines, [(X[i], Y[i], sorted(crowd[v])) for i, v in enumerate(stations)], [root(i) for i in range(len(nodes))]


def route(lines, X, Y):
    """Gives anything still off the eight directions a bend, on the side that runs over least."""
    legs, busy = [], {}
    for l in lines:
        for i, j in zip(l.v, l.v[1:]):
            a, b = (X[i], Y[i]), (X[j], Y[j])
            dx, dy = b[0] - a[0], b[1] - a[1]
            m = min(abs(dx), abs(dy))
            u = (sign(dx) * m, sign(dy) * m)
            ways = [[a, b]]
            if m and abs(dx) != abs(dy):
                h = ((dx - u[0]) / 2, (dy - u[1]) / 2)
                ways = [[a, (a[0] + u[0], a[1] + u[1]), b], [a, (b[0] - u[0], b[1] - u[1]), b],
                        [a, (a[0] + h[0], a[1] + h[1]), (b[0] - h[0], b[1] - h[1]), b]]
            options = []
            for w in ways:
                dots = []
                for p, q in zip(w, w[1:]):
                    n = math.ceil(math.dist(p, q) * 2)
                    dots += [(p[0] + (q[0] - p[0]) * s / n, p[1] + (q[1] - p[1]) * s / n) for s in range(n + 1)]
                dots = [d for d in dots if math.dist(d, a) > 0.6 and math.dist(d, b) > 0.6]
                close = sum(3 for d in dots for v in range(len(X)) if v != i and v != j
                            and abs(X[v] - d[0]) < 0.6 and abs(Y[v] - d[1]) < 0.6)
                options.append((w, [(rounded(d[0] * 2), rounded(d[1] * 2)) for d in dots], close))
            legs.append([l, options, 0])

    def mark(leg, by):
        for d in leg[1][leg[2]][1]:
            busy[d] = busy.get(d, 0) + by

    for leg in legs:
        mark(leg, 1)
    for _ in range(4):
        for leg in legs:
            if len(leg[1]) < 2:
                continue
            mark(leg, -1)
            costs = [i * 0.2 + (0.8 if i == 2 else 0) + close + 2 * sum(busy.get(d, 0) for d in dots)
                     for i, (_, dots, close) in enumerate(leg[1])]
            leg[2] = costs.index(min(costs))
            mark(leg, 1)
    for l, options, pick in legs:
        l.points += options[pick][0][1 if l.points else 0:]


def widths(font_file):
    """Each letter's width in the font that labels are drawn in."""
    block = re.search(r"font_map_glyphs\[\] = \{(.*?)\n\};", font_file.read_text(), re.S).group(1)
    rows = [[int(v) for v in r.split(",")] for r in re.findall(r"\{(.*?)\}", block)]
    return {chr(r[0]): r[5] for r in rows}


def labels(lines, stations, names, letter):
    """Puts each trail's name beside its clearest stretch. Returns name, left and middle."""
    dots, boxes, found = [], [], []
    for l in lines:
        for a, b in zip(l.points, l.points[1:]):
            n = max(1, math.ceil(math.dist(a, b) * 4))
            dots += [(a[0] + (b[0] - a[0]) * s / n, a[1] + (b[1] - a[1]) * s / n) for s in range(n + 1)]
    by = {}
    for l in lines:
        if l.name:
            by.setdefault(l.name, []).append(l)

    def hits(x, y, w, h):
        return (sum(1 for d in dots if x - .2 < d[0] < x + w + .2 and y - .12 < d[1] < y + h + .12)
                + sum(60 for b in boxes if b[0] < x + w + .25 and b[0] + b[2] + .25 > x and b[1] < y + h and b[1] + b[3] > y)
                + sum(9 for s in stations if x - .5 < s[0] < x + w + .5 and y - .45 < s[1] < y + h + .45))

    for name in sorted(by, key=lambda n: -sum(l.size for l in by[n])):
        w, h, best = sum(letter.get(c, 0) for c in names[name]) / LABEL_PX, 0.85, None
        for l in by[name]:
            for a, b in zip(l.points, l.points[1:]):
                d = math.dist(a, b)
                if d < 0.7:
                    continue
                for t in (.5, .3, .7):
                    x, y = a[0] + (b[0] - a[0]) * t, a[1] + (b[1] - a[1]) * t
                    for X, Y in ((x + .45, y - h / 2), (x - .45 - w, y - h / 2), (x - w / 2, y - h - .3),
                                 (x - w / 2, y + .3), (x + .35, y + .2), (x + .35, y - h - .2),
                                 (x - w - .35, y + .2), (x - w - .35, y - h - .2)):
                        c = hits(X, Y, w, h) * 3 - d * .4 + (t != .5) * .3
                        if best is None or c < best[0]:
                            best = (c, X, Y)
        if best:
            boxes.append((best[1], best[2], w, h))
            found.append((name, best[1], best[2] + h / 2))
    return found
