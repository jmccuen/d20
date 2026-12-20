"""
gen_dice.py — generate the polyhedron tables used by src/c/dice3d.c.

Writes src/c/dice_tables.h (do not hand-edit that file; re-run this).

  D12 — regular dodecahedron, 20 verts, 12 pentagonal faces, values 1..12
        with opposite-pair faces summing to 13.
  D10 — pentagonal trapezohedron, 12 verts, 10 kite faces, values 0..9.
  D20 — regular icosahedron, 12 verts, 20 triangular faces, base labels
        0..19 with opposite pairs summing to 19. The 24-hour die shows
        hours 20..23 by relabelling faces at draw time (see dice3d.c).

Vertex coords are scaled so the circumradius = UNIT_FP (4096) and quantized
to int16. Besides vertices and CCW face loops, every face carries a frame:

  normal  unit outward normal        (shading; rest pose looks down it)
  center  numeral anchor on the face (incircle centre)
  right / up   in-plane unit axes    (numeral orientation)

The rest pose for a value is the rotation whose rows are (right, up,
normal) of that value's face: it turns the face flat-on to the camera
with its numeral upright. dice3d.c builds that matrix at runtime from the
frame, so there are no per-value angle tables any more.

Validated here:
  - All pentagon edges have the same length.
  - Kite edges fall in two length classes; kite faces are planar.
  - Every face loop is CCW seen from outside, and every directed edge
    a->b has exactly one matching b->a in a neighbouring face. dice3d.c
    relies on that to tell silhouette edges from interior ones.
  - Opposite pairs sum to 13 (D12).
  - Each frame is orthonormal and right-handed.

Run: `python tools/gen_dice.py` from the repo root.
"""

from __future__ import annotations

import math
import os
from dataclasses import dataclass


UNIT_FP = 4096
PHI = (1.0 + math.sqrt(5.0)) / 2.0


@dataclass
class Vec3:
    x: float
    y: float
    z: float

    def __add__(self, o: "Vec3") -> "Vec3":
        return Vec3(self.x + o.x, self.y + o.y, self.z + o.z)

    def __sub__(self, o: "Vec3") -> "Vec3":
        return Vec3(self.x - o.x, self.y - o.y, self.z - o.z)

    def __mul__(self, k: float) -> "Vec3":
        return Vec3(self.x * k, self.y * k, self.z * k)

    __rmul__ = __mul__

    def dot(self, o: "Vec3") -> float:
        return self.x * o.x + self.y * o.y + self.z * o.z

    def cross(self, o: "Vec3") -> "Vec3":
        return Vec3(
            self.y * o.z - self.z * o.y,
            self.z * o.x - self.x * o.z,
            self.x * o.y - self.y * o.x,
        )

    def length(self) -> float:
        return math.sqrt(self.dot(self))

    def normalized(self) -> "Vec3":
        L = self.length()
        return Vec3(self.x / L, self.y / L, self.z / L)


def rx(v: Vec3, t: float) -> Vec3:
    c, s = math.cos(t), math.sin(t)
    return Vec3(v.x, c * v.y - s * v.z, s * v.y + c * v.z)


def ry(v: Vec3, t: float) -> Vec3:
    c, s = math.cos(t), math.sin(t)
    return Vec3(c * v.x + s * v.z, v.y, -s * v.x + c * v.z)


def rz(v: Vec3, t: float) -> Vec3:
    c, s = math.cos(t), math.sin(t)
    return Vec3(c * v.x - s * v.y, s * v.x + c * v.y, v.z)


def order_face_ccw(verts: list[Vec3], indices: list[int], normal: Vec3) -> list[int]:
    """Order the given indices CCW around the face centroid as seen from
    outside the polyhedron (looking down the +normal toward the center).
    """
    pts = [verts[i] for i in indices]
    centroid = Vec3(0, 0, 0)
    for p in pts:
        centroid = centroid + p
    centroid = centroid * (1.0 / len(pts))

    n = normal.normalized()
    # Build an orthonormal 2D basis on the face plane.
    seed = Vec3(1, 0, 0)
    if abs(n.dot(seed)) > 0.9:
        seed = Vec3(0, 1, 0)
    u = (seed - n * n.dot(seed)).normalized()
    v = n.cross(u)

    def angle(i: int) -> float:
        d = verts[i] - centroid
        return math.atan2(d.dot(v), d.dot(u))

    return sorted(indices, key=angle)


def quantize(verts: list[Vec3], target_radius: float = float(UNIT_FP)) -> list[tuple[int, int, int]]:
    """Scale verts so the max radius = target_radius, then round to int."""
    rmax = max(v.length() for v in verts)
    scale = target_radius / rmax
    return [
        (
            int(round(v.x * scale)),
            int(round(v.y * scale)),
            int(round(v.z * scale)),
        )
        for v in verts
    ]


# ---------------------------------------------------------------------------
# D12 — regular dodecahedron
# ---------------------------------------------------------------------------

def build_d12() -> tuple[list[Vec3], list[tuple[list[int], int]]]:
    """Return (verts, faces) where each face is (vertex_indices_ccw, value).

    Construction: 8 cube corners (±1, ±1, ±1) and 12 rectangle corners
    (0, ±1/phi, ±phi) etc. All 20 sit on the sphere of radius sqrt(3).
    """
    a = 1.0
    b = 1.0 / PHI
    c = PHI

    cube = [
        Vec3( a,  a,  a), Vec3( a,  a, -a), Vec3( a, -a,  a), Vec3( a, -a, -a),
        Vec3(-a,  a,  a), Vec3(-a,  a, -a), Vec3(-a, -a,  a), Vec3(-a, -a, -a),
    ]
    rects = [
        Vec3( 0,  b,  c), Vec3( 0,  b, -c), Vec3( 0, -b,  c), Vec3( 0, -b, -c),
        Vec3( b,  c,  0), Vec3( b, -c,  0), Vec3(-b,  c,  0), Vec3(-b, -c,  0),
        Vec3( c,  0,  b), Vec3( c,  0, -b), Vec3(-c,  0,  b), Vec3(-c,  0, -b),
    ]
    verts = cube + rects

    # The 12 face directions are the icosahedron vertices: (±1, 0, ±phi) and
    # cyclic permutations. For each direction, the face is the 5 dodecahedron
    # vertices with maximum dot product (they share the same max).
    directions = [
        Vec3( 1,  0,  c), Vec3(-1,  0, -c),
        Vec3( 1,  0, -c), Vec3(-1,  0,  c),
        Vec3( 0,  c,  1), Vec3( 0, -c, -1),
        Vec3( 0,  c, -1), Vec3( 0, -c,  1),
        Vec3( c,  1,  0), Vec3(-c, -1,  0),
        Vec3( c, -1,  0), Vec3(-c,  1,  0),
    ]
    # Pair value assignment: index i and i^1 are opposite (above is arranged
    # that way), with values that sum to 13.
    pair_values = [1, 12, 2, 11, 3, 10, 4, 9, 5, 8, 6, 7]

    faces: list[tuple[list[int], int]] = []
    for direction, value in zip(directions, pair_values):
        scored = sorted(range(len(verts)), key=lambda i: -direction.dot(verts[i]))
        face_indices = scored[:5]
        face_indices = order_face_ccw(verts, face_indices, direction)
        faces.append((face_indices, value))

    return verts, faces


# ---------------------------------------------------------------------------
# D10 — pentagonal trapezohedron
# ---------------------------------------------------------------------------

def build_d10() -> tuple[list[Vec3], list[tuple[list[int], int]]]:
    """Return (verts, faces). Apex height h chosen so kite faces are planar.

    Planarity solves to z_belt = h * (2 - phi) / (2 + phi).
    """
    h = 1.0
    z_belt = h * (2.0 - PHI) / (2.0 + PHI)
    r = math.sqrt(h * h - z_belt * z_belt)

    # vertex layout: indices 0=top apex, 1=bottom apex,
    # 2..6 = upper belt at angles 0, 72, 144, 216, 288 (deg)
    # 7..11 = lower belt at angles 36, 108, 180, 252, 324 (deg)
    verts: list[Vec3] = [Vec3(0, 0, h), Vec3(0, 0, -h)]
    for k in range(5):
        ang = math.radians(72 * k)
        verts.append(Vec3(r * math.cos(ang), r * math.sin(ang), z_belt))
    for k in range(5):
        ang = math.radians(36 + 72 * k)
        verts.append(Vec3(r * math.cos(ang), r * math.sin(ang), -z_belt))

    # 5 top kites: (apex, upper[i], lower[i], upper[i+1])
    # 5 bottom kites: (-apex, lower[i], upper[i+1], lower[i+1])
    faces: list[tuple[list[int], int]] = []
    for k in range(5):
        upper_i  = 2 + k
        upper_i1 = 2 + (k + 1) % 5
        lower_i  = 7 + k
        face_indices = [0, upper_i, lower_i, upper_i1]
        c = Vec3(0, 0, 0)
        for i in face_indices:
            c = c + verts[i]
        c = c * 0.25
        ordered = order_face_ccw(verts, face_indices, c)
        faces.append((ordered, k))
    for k in range(5):
        upper_i1 = 2 + (k + 1) % 5
        lower_i  = 7 + k
        lower_i1 = 7 + (k + 1) % 5
        face_indices = [1, lower_i, upper_i1, lower_i1]
        c = Vec3(0, 0, 0)
        for i in face_indices:
            c = c + verts[i]
        c = c * 0.25
        ordered = order_face_ccw(verts, face_indices, c)
        faces.append((ordered, 5 + k))

    return verts, faces


# ---------------------------------------------------------------------------
# D20 — regular icosahedron
# ---------------------------------------------------------------------------

def build_d20() -> tuple[list[Vec3], list[tuple[list[int], int]]]:
    """Return (verts, faces). Vertices are the cyclic permutations of
    (0, +-1, +-phi). Faces are the triangles of mutually adjacent vertices
    (edge length 2). Labels 0..19 are assigned so opposite faces sum to 19
    and consecutive labels are spread around the solid."""
    verts: list[Vec3] = []
    for a in (1, -1):
        for b in (PHI, -PHI):
            verts += [Vec3(0, a, b), Vec3(a, b, 0), Vec3(b, 0, a)]
    n = len(verts)
    adj = lambda i, j: abs((verts[i] - verts[j]).length() - 2.0) < 1e-9
    tris = []
    for i in range(n):
        for j in range(i + 1, n):
            for k in range(j + 1, n):
                if adj(i, j) and adj(j, k) and adj(i, k):
                    tris.append([i, j, k])
    assert len(tris) == 20, len(tris)

    def centroid(t):
        c = Vec3(0, 0, 0)
        for i in t:
            c = c + verts[i]
        return c * (1.0 / 3)

    # Pair faces with their opposites, then order the 10 "upper" faces by
    # longitude so labels 0..9 wind around the die; opposites get 19 - v.
    cents = [centroid(t).normalized() for t in tris]
    upper = [i for i in range(20) if (cents[i].z, cents[i].y, cents[i].x) > (0, 0, 0)]
    assert len(upper) == 10
    upper.sort(key=lambda i: (-round(cents[i].z, 6), math.atan2(cents[i].y, cents[i].x)))
    labels = [0] * 20
    for v, i in enumerate(upper):
        opp = min(range(20), key=lambda j: cents[i].dot(cents[j]))
        labels[i] = v
        labels[opp] = 19 - v
    faces = []
    for t, v in zip(tris, labels):
        faces.append((order_face_ccw(verts, t, centroid(t)), v))
    return verts, faces


def validate_d20(verts, faces) -> None:
    assert sorted(v for _, v in faces) == list(range(20))
    cents = {}
    for idx, v in faces:
        c = Vec3(0, 0, 0)
        for i in idx:
            c = c + verts[i]
        cents[v] = c.normalized()
    for v in range(20):
        assert cents[v].dot(cents[19 - v]) < -0.999, f"D20 {v} not opposite {19 - v}"
    print("  D20: 20 faces, opposite pairs sum to 19")


# ---------------------------------------------------------------------------
# Validation
# ---------------------------------------------------------------------------

def face_normal(verts: list[Vec3], indices: list[int]) -> Vec3:
    """Outward-pointing face normal (un-normalized)."""
    a = verts[indices[0]]
    b = verts[indices[1]]
    c = verts[indices[2]]
    n = (b - a).cross(c - a)
    centroid = Vec3(0, 0, 0)
    for i in indices:
        centroid = centroid + verts[i]
    centroid = centroid * (1.0 / len(indices))
    if n.dot(centroid) < 0:
        n = Vec3(-n.x, -n.y, -n.z)
    return n


def validate_d12(verts: list[Vec3], faces: list[tuple[list[int], int]]) -> None:
    # Pentagon edge length should be uniform.
    edge_lengths = []
    for indices, _ in faces:
        for k in range(5):
            a = verts[indices[k]]
            b = verts[indices[(k + 1) % 5]]
            edge_lengths.append((a - b).length())
    avg = sum(edge_lengths) / len(edge_lengths)
    spread = max(edge_lengths) - min(edge_lengths)
    assert spread / avg < 1e-9, f"D12 edge lengths inconsistent: spread={spread} over avg={avg}"

    # Opposite faces sum to 13.
    seen_sums = set()
    centroids = []
    for indices, value in faces:
        c = Vec3(0, 0, 0)
        for i in indices:
            c = c + verts[i]
        centroids.append((c * 0.2, value))
    used = [False] * 12
    for i, (ci, vi) in enumerate(centroids):
        if used[i]:
            continue
        best = -1
        best_dot = float("inf")
        for j, (cj, vj) in enumerate(centroids):
            if i == j or used[j]:
                continue
            # Opposite face: centroid points in the opposite direction.
            d = ci.normalized().dot(cj.normalized())
            if d < best_dot:
                best_dot = d
                best = j
        used[i] = True
        used[best] = True
        assert best_dot < -0.99, f"D12 face {i} has no clear opposite (best dot {best_dot})"
        assert vi + faces[best][1] == 13, f"D12 opposite pair {vi}+{faces[best][1]} != 13"
    print(f"  D12: 12 faces, edge length {avg:.6f} (spread {spread:.2e}), opposite pairs sum to 13")


def validate_d10(verts: list[Vec3], faces: list[tuple[list[int], int]]) -> None:
    # Kite edges fall into two classes: long (apex-to-belt) and short (belt-to-belt).
    edges = []
    for indices, _ in faces:
        for k in range(4):
            a = verts[indices[k]]
            b = verts[indices[(k + 1) % 4]]
            edges.append((a - b).length())
    edges_sorted = sorted(edges)
    n_long = sum(1 for e in edges if e > (edges_sorted[0] + edges_sorted[-1]) / 2)
    # Each kite has 2 long edges (apex sides) and 2 short edges (belt). 10 kites → 20 long, 20 short.
    assert n_long == 20, f"D10 long-edge count {n_long} != 20"

    # Planarity: face vertices all on the same plane.
    for indices, value in faces:
        a = verts[indices[0]]
        b = verts[indices[1]]
        c = verts[indices[2]]
        n = (b - a).cross(c - a).normalized()
        d_max = 0.0
        for i in indices[3:]:
            d_max = max(d_max, abs((verts[i] - a).dot(n)))
        assert d_max < 1e-9, f"D10 face value {value} non-planar (offset {d_max:.2e})"

    print(f"  D10: 10 faces, planar to <1e-9")


# ---------------------------------------------------------------------------
# Winding / adjacency validation (both polyhedra)
# ---------------------------------------------------------------------------

def validate_winding(name: str, verts: list[Vec3], faces: list[tuple[list[int], int]]) -> None:
    directed = set()
    for indices, value in faces:
        n = len(indices)
        # CCW seen from outside: the loop normal must point away from origin.
        a, b, c = (verts[indices[0]], verts[indices[1]], verts[indices[2]])
        loop_n = (b - a).cross(c - a)
        assert loop_n.dot(a) > 0, f"{name} face {value} is wound clockwise"
        for k in range(n):
            e = (indices[k], indices[(k + 1) % n])
            assert e not in directed, f"{name} directed edge {e} appears twice"
            directed.add(e)
    for (a, b) in directed:
        assert (b, a) in directed, f"{name} edge {a}->{b} has no reverse twin"
    print(f"  {name}: {len(directed) // 2} edges, all faces CCW, every edge twinned")


# ---------------------------------------------------------------------------
# Face frames
# ---------------------------------------------------------------------------

# Which way a D10 numeral reads: True puts the kite's sharp (pole) corner
# at the top of the digit.
D10_APEX_UP = False


def point_line_dist(p: Vec3, a: Vec3, b: Vec3) -> float:
    d = (b - a).normalized()
    w = p - a
    return (w - d * w.dot(d)).length()


def frame_d12(verts, indices):
    """(normal, center, right, up, inradius) for a regular pentagon face."""
    c = Vec3(0, 0, 0)
    for i in indices:
        c = c + verts[i]
    c = c * (1.0 / len(indices))
    n = c.normalized()
    up = (verts[indices[0]] - c).normalized()
    right = up.cross(n)
    inr = point_line_dist(c, verts[indices[0]], verts[indices[1]])
    return n, c, right, up, inr


def frame_d10(verts, indices):
    """Frame for a kite face. The anchor is the kite's incircle centre,
    found by bisection along the symmetry axis (apex -> far corner)."""
    pos = next(k for k, i in enumerate(indices) if i in (0, 1))
    apex = verts[indices[pos]]
    side = verts[indices[(pos + 1) % 4]]
    far = verts[indices[(pos + 2) % 4]]
    n = face_normal(verts, indices).normalized()
    lo, hi = 0.0, 1.0
    for _ in range(60):
        mid = (lo + hi) / 2
        p = apex + (far - apex) * mid
        if point_line_dist(p, apex, side) < point_line_dist(p, side, far):
            lo = mid
        else:
            hi = mid
    center = apex + (far - apex) * lo
    inr = point_line_dist(center, apex, side)
    up = (apex - far).normalized()
    if not D10_APEX_UP:
        up = up * -1.0
    right = up.cross(n)
    return n, center, right, up, inr


def frame_tri(verts, indices):
    """Triangle face: anchor at the centroid (= incentre for an equilateral
    triangle); numeral up points at the first vertex."""
    c = Vec3(0, 0, 0)
    for i in indices:
        c = c + verts[i]
    c = c * (1.0 / 3)
    n = c.normalized()
    up = (verts[indices[0]] - c).normalized()
    right = up.cross(n)
    inr = point_line_dist(c, verts[indices[1]], verts[indices[2]])
    return n, c, right, up, inr


def check_frame(name, value, n, c, right, up):
    for a, b in ((n, right), (n, up), (right, up)):
        assert abs(a.dot(b)) < 1e-9, f"{name} face {value}: frame not orthogonal"
    assert (right.cross(up) - n).length() < 1e-9, f"{name} face {value}: frame not right-handed"


# ---------------------------------------------------------------------------
# Emit C source
# ---------------------------------------------------------------------------

def q(v: Vec3, scale: float) -> str:
    return "{ %5d, %5d, %5d }" % (round(v.x * scale), round(v.y * scale), round(v.z * scale))


def emit(prefix, verts, faces, frame_fn):
    rmax = max(v.length() for v in verts)
    s = UNIT_FP / rmax
    out = [f"static const DVec {prefix}_verts[{len(verts)}] = {{"]
    for i, v in enumerate(verts):
        out.append(f"  {q(v, s)}, /* {i:2d} */")
    out.append("};")
    out.append("")
    out.append(f"static const DFace {prefix}_faces[{len(faces)}] = {{")
    inr_q = None
    for indices, value in faces:
        n, c, right, up, inr = frame_fn(verts, indices)
        check_frame(prefix, value, n, c, right, up)
        idx = ", ".join(f"{i:2d}" for i in indices)
        out.append(f"  {{ {{ {idx} }}, {len(indices)}, {value:2d},")
        out.append(f"    {q(n, UNIT_FP)}, {q(c, s)},")
        out.append(f"    {q(right, UNIT_FP)}, {q(up, UNIT_FP)} }},")
        inr_q = round(inr * s)
    out.append("};")
    out.append("")
    out.append(f"/* Face incircle radius (same units as the vertices). */")
    out.append(f"#define {prefix.upper()}_FACE_INRADIUS {inr_q}")
    return "\n".join(out)


def main() -> None:
    print("Building D12...")
    d12_verts, d12_faces = build_d12()
    validate_d12(d12_verts, d12_faces)
    validate_winding("D12", d12_verts, d12_faces)

    print("Building D10...")
    d10_verts, d10_faces = build_d10()
    validate_d10(d10_verts, d10_faces)
    validate_winding("D10", d10_verts, d10_faces)

    print("Building D20...")
    d20_verts, d20_faces = build_d20()
    validate_d20(d20_verts, d20_faces)
    validate_winding("D20", d20_verts, d20_faces)

    text = "\n".join([
        "/*",
        " * dice_tables.h — GENERATED by tools/gen_dice.py. Do not edit by hand;",
        " * change the generator and re-run it.",
        " *",
        " * Included only by dice3d.c, which defines DVec and DFace first.",
        " * Coordinates use 4096 = 1.0 (the circumradius). Normals and frame",
        " * axes are unit vectors in the same scale.",
        " */",
        "",
        "/* ---- D12: regular dodecahedron ---------------------------------- */",
        emit("d12", d12_verts, d12_faces, frame_d12),
        "",
        "/* ---- D10: pentagonal trapezohedron ------------------------------ */",
        emit("d10", d10_verts, d10_faces, frame_d10),
        "",
        "/* ---- D20: regular icosahedron ----------------------------------- */",
        emit("d20", d20_verts, d20_faces, frame_tri),
        "",
    ])
    path = os.path.join(os.path.dirname(os.path.abspath(__file__)),
                        "..", "src", "c", "dice_tables.h")
    with open(path, "w", encoding="utf-8", newline="\n") as f:
        f.write(text)
    print(f"Wrote {os.path.normpath(path)}")


if __name__ == "__main__":
    main()
