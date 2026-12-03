#!/usr/bin/env python3
"""Make the glTF file of the ARENA scene (issue #170): a round coliseum at sunset.

The geometry and the textures are new. The script makes them from numbers, so the repository contains no game assets.
Open the glTF file in Blender to change the scene. Then convert it with gltf_to_scene.py.

The parts of the scene, from the center to the outside:
- The floor: sandstone slabs, a dark stone dais in the center, and a bronze ring around the dais.
- The inner wall: 24 sides, with six barred gates.
- Twelve pillars, one at each side of a gate. Each pillar has a brazier with embers.
- Six banners between the gates, one for each temple, in the color of its medallion. The medallion on the banner is
  the texture of the game in oot.o2r, which the player makes. This repository has only its path.
- The stands: five steps up to the outer wall. The outer wall has merlons.
- The sky: a dome with the colors of a sunset, the sun, and a few stars.

The script bakes the shadow of the walls and the stands into the vertex colors. The sun is low in the west, so the
west part of the floor is in shadow. The converter adds the light of the sun to the vertex colors.
"""

import json
import math
import os
import random
import sys

from gltfwrite import GltfBuffer, write_png

# Sizes in meters. Adult Link is about 1.7 m. One meter is 40 units in the game.
SIDES = 24
STEP = 2.0 * math.pi / SIDES
# The corners of the inner wall are at this radius. The middle of each side is at R * cos(STEP / 2).
R = 13.0
WALL_HEIGHT = 3.2
COPING_HEIGHT = 0.3
COPING_OVERHANG = 0.15
LEDGE_DEPTH = 0.6
# The collision of the inner wall goes higher than the wall, so that Link cannot jump on the stands.
WALL_COLLISION_HEIGHT = 12.0
# The shop of ARENA stands on the dais, on a ring of 5 m (kShopRingRadius in ArenaRules.h).
DAIS_RADIUS = 5.6
RING_RADIUS = 6.2
# The radii of the rings of floor vertices. More rings give a smoother baked shadow.
FLOOR_RINGS = [0.0, 1.8, 3.6, DAIS_RADIUS, RING_RADIUS, 7.4, 8.6, 9.8, 11.0, 12.0, R]
STAND_STEPS = 5
STAND_DEPTH = 1.2
STAND_RISE = 0.8
OUTER_WALL_HEIGHT = 10.0
MERLON_HEIGHT = 0.8
GATE_WIDTH = 2.4
GATE_HEIGHT = 2.8
GATE_DEPTH = 1.6
GATE_SIDES = (0, 4, 8, 12, 16, 20)  # The sides with a gate. Side 0 is south (+Z), behind Link. Side 12 is north.
PILLAR_WIDTH = 0.9
PILLAR_DEPTH = 0.8
PILLAR_HEIGHT = 4.4
SKY_RADIUS = 60.0
SPAWN_Z = 9.0

# The sun: low in the west-south-west. Elevation and azimuth in degrees. Azimuth 0 is +Z, 90 is +X.
SUN_ELEVATION = 36.0
SUN_AZIMUTH = -110.0
SUN_COLOR = (1.0, 0.86, 0.66)
SUN_INTENSITY = 0.72
AMBIENT = (0.50, 0.45, 0.50)
# The vertex color in the shadow, as a part of the color in the sun.
SHADOW = 0.58

# One repeat of each texture, in meters.
FLOOR_REPEAT = (3.0, 1.5)
WALL_REPEAT = (2.4, 1.2)
TRIM_REPEAT = 1.2


def direction(azimuth_deg, elevation_deg=0.0):
    a, e = math.radians(azimuth_deg), math.radians(elevation_deg)
    return (math.sin(a) * math.cos(e), math.sin(e), math.cos(a) * math.cos(e))


SUN_DIR = direction(SUN_AZIMUTH, SUN_ELEVATION)


def sub(a, b):
    return (a[0] - b[0], a[1] - b[1], a[2] - b[2])


def add(a, b):
    return (a[0] + b[0], a[1] + b[1], a[2] + b[2])


def scale(a, s):
    return (a[0] * s, a[1] * s, a[2] * s)


def cross(a, b):
    return (a[1] * b[2] - a[2] * b[1], a[2] * b[0] - a[0] * b[2], a[0] * b[1] - a[1] * b[0])


def dot(a, b):
    return a[0] * b[0] + a[1] * b[1] + a[2] * b[2]


def normalize(v):
    length = math.sqrt(dot(v, v))
    return scale(v, 1.0 / length) if length else v


def mix(a, b, t):
    return tuple(x + (y - x) * t for x, y in zip(a, b))


def polar(radius, angle, y=0.0):
    """A point at the angle (radians, 0 is +Z, pi / 2 is +X) and the radius."""
    return (math.sin(angle) * radius, y, math.cos(angle) * radius)


def corner_angle(i):
    """The angle of corner i of the inner wall. Side i goes from corner i to corner i + 1. Its middle is at i * STEP."""
    return (i - 0.5) * STEP


# ---------------------------------------------------------------------------------------------------------------------
# Baked shadow


def stand_height(r):
    """The height of the top surface of the coliseum at the radius r, outside the floor."""
    if r < R - COPING_OVERHANG:
        return 0.0
    top = WALL_HEIGHT + COPING_HEIGHT
    if r < R + LEDGE_DEPTH:
        return top
    step = int((r - R - LEDGE_DEPTH) / STAND_DEPTH)
    if step < STAND_STEPS:
        return top + (step + 1) * STAND_RISE
    if r < R + LEDGE_DEPTH + STAND_STEPS * STAND_DEPTH + 0.6:
        return OUTER_WALL_HEIGHT + MERLON_HEIGHT * 0.5
    return 0.0


def in_shadow(p, normal):
    """True if the walls or the stands hide the sun from the point p. The test uses the round shape of the coliseum."""
    if dot(normal, SUN_DIR) <= 0.0:
        return False  # The converter already makes this side dark.
    start = add(p, scale(normal, 0.05))
    for i in range(1, 400):
        q = add(start, scale(SUN_DIR, i * 0.1))
        r = math.hypot(q[0], q[2])
        if r > R + 8.0:
            return False
        if q[1] < stand_height(r) - 0.01 and r > math.hypot(start[0], start[2]) + 0.05:
            return True
    return False


# ---------------------------------------------------------------------------------------------------------------------
# Meshes


class Mesh:
    """The triangles of one material. Each quad gets its own four vertices, so each face keeps its own color."""

    def __init__(self, name, material, shade=True):
        self.name = name
        self.material = material
        self.shade = shade
        self.positions, self.uvs, self.colors, self.indices = [], [], [], []

    def polygon(self, points, front, uvs=None, colors=None, tint=(1.0, 1.0, 1.0)):
        """A flat, convex polygon. front is a direction to the side that you see. The vertex order follows it."""
        normal = normalize(cross(sub(points[1], points[0]), sub(points[2], points[0])))
        uvs = list(uvs) if uvs else [(0.0, 0.0)] * len(points)
        colors = list(colors) if colors else [tint] * len(points)
        if dot(normal, front) < 0.0:
            points, uvs, colors = points[::-1], uvs[::-1], colors[::-1]
            normal = scale(normal, -1.0)
        base = len(self.positions)
        for p, uv, c in zip(points, uvs, colors):
            if self.shade and in_shadow(p, normal):
                c = scale(c, SHADOW)
            self.positions.append(tuple(p))
            self.uvs.append(tuple(uv))
            self.colors.append(tuple(min(1.0, x) for x in c) + (1.0,))
        for k in range(1, len(points) - 1):
            self.indices += [base, base + k, base + k + 1]

    def box(self, center, right, depth_dir, half_width, half_depth, y0, y1, uv_scale, tint=(1.0, 1.0, 1.0),
            skip_back=True):
        """A box that stands on y0. right and depth_dir are horizontal unit vectors. The back face is not drawn."""
        c = center
        corners = []
        for sx, sz in ((-1, -1), (1, -1), (1, 1), (-1, 1)):
            corners.append(add(add(c, scale(right, sx * half_width)), scale(depth_dir, sz * half_depth)))
        faces = [(0, 1, scale(depth_dir, -1.0)), (1, 2, right), (2, 3, depth_dir), (3, 0, scale(right, -1.0))]
        for a, b, front in faces:
            if skip_back and dot(front, depth_dir) > 0.5:
                continue
            pa, pb = corners[a], corners[b]
            w = math.dist(pa, pb)
            quad = [(pa[0], y0, pa[2]), (pb[0], y0, pb[2]), (pb[0], y1, pb[2]), (pa[0], y1, pa[2])]
            uv = [(0, y1 / uv_scale), (w / uv_scale, y1 / uv_scale), (w / uv_scale, y0 / uv_scale),
                  (0, y0 / uv_scale)]
            self.polygon(quad, front, uv, tint=tint)
        top = [(p[0], y1, p[2]) for p in corners]
        self.polygon(top, (0.0, 1.0, 0.0), [(p[0] / uv_scale, p[2] / uv_scale) for p in top], tint=tint)


# ---------------------------------------------------------------------------------------------------------------------
# Textures


def noise_grid(seed, w, h, amount):
    rng = random.Random(seed)
    return [[rng.randint(-amount, amount) for _ in range(w)] for _ in range(h)]


def clamp8(v):
    return max(0, min(255, int(v)))


def floor_texture(path):
    """Sandstone slabs of different widths in two rows. 64 x 32 pixels for 3 x 1.5 m."""
    noise = noise_grid(1701, 64, 32, 9)
    rng = random.Random(1702)
    rows = []
    for row in range(2):
        cuts, x = [], (0 if row == 0 else 13)
        while x < 64 + 13:
            cuts.append(x)
            x += rng.choice((14, 18, 22))
        tones = [rng.randint(-14, 14) for _ in cuts]
        rows.append((cuts, tones))

    def pixel(x, y):
        row = y // 16
        cuts, tones = rows[row]
        xs = x if x >= cuts[0] else x + 64
        slab = max(i for i, c in enumerate(cuts) if c <= xs)
        left = xs - cuts[slab]
        right = (cuts[slab + 1] if slab + 1 < len(cuts) else cuts[0] + 64) - xs
        top, bottom = y % 16, 15 - y % 16
        n = noise[y][x]
        if left == 0 or top == 0:
            v = 78 + n // 2
            return (v, v - 6, v - 14, 255)
        edge = min(left, right, top, bottom)
        light = 6 if edge == 1 and (left == 1 or top == 1) else (-8 if edge == 1 else 0)
        v = 168 + tones[slab] + n + light
        return (clamp8(v), clamp8(v - 18), clamp8(v - 44), 255)

    write_png(path, 64, 32, pixel)


def dais_texture(path):
    """Dark blue stone in diamond tiles. 32 x 32 pixels."""
    noise = noise_grid(1703, 32, 32, 7)

    def pixel(x, y):
        u, v = (x + y) % 16, (x - y) % 16
        n = noise[y][x]
        if u == 0 or v == 0:
            return (40 + n, 44 + n, 58 + n, 255)
        tone = 8 if ((x + y) // 16 + (x - y) // 16) % 2 else 0
        return (clamp8(78 + tone + n), clamp8(88 + tone + n), clamp8(112 + tone + n), 255)

    write_png(path, 32, 32, pixel)


def wall_texture(path):
    """Large stone blocks with a bevel. 64 x 32 pixels for 2.4 x 1.2 m."""
    noise = noise_grid(1704, 64, 32, 10)
    rng = random.Random(1705)
    tones = [[rng.randint(-12, 12) for _ in range(4)] for _ in range(2)]

    def pixel(x, y):
        row = y // 16
        bx = (x + (16 if row else 0)) % 64
        block = bx // 32
        lx, ly = bx % 32, y % 16
        n = noise[y][x]
        if lx == 0 or ly == 0:
            v = 70 + n // 2
            return (v, v - 4, v - 10, 255)
        bevel = 14 if lx == 1 or ly == 1 else (-16 if lx == 31 or ly == 15 else 0)
        v = 172 + tones[row][block] + n + bevel
        return (clamp8(v), clamp8(v - 20), clamp8(v - 48), 255)

    write_png(path, 64, 32, pixel)


def trim_texture(path):
    """Smooth light stone with one groove. 32 x 32 pixels."""
    noise = noise_grid(1706, 32, 32, 6)

    def pixel(x, y):
        n = noise[y][x]
        groove = -30 if y in (0, 16) else (10 if y in (1, 17) else 0)
        v = 172 + n + groove
        return (clamp8(v), clamp8(v - 10), clamp8(v - 24), 255)

    write_png(path, 32, 32, pixel)


def banner_texture(path, field):
    """A banner: a field color with folds, a gold border, and a light disc for the medallion. 32 x 64 pixels."""
    noise = noise_grid(1707, 32, 64, 5)
    gold = (226, 182, 78)

    def pixel(x, y):
        n = noise[y][x]
        if x in (1, 30) or y in (1, 4):
            c = gold
        elif x in (0, 31) or y == 0:
            c = tuple(v // 2 for v in field)
        else:
            d = math.hypot(x - 15.5, y - BANNER_DISC_Y)
            fold = int(8 * math.sin(x * 0.45))
            if d < 11.5:
                c = tuple(min(255, v + 60) for v in field)
            elif d < 13.0:
                c = gold
            else:
                c = tuple(v + fold for v in field)
        return tuple(clamp8(v + n) for v in c) + (255,)

    write_png(path, 32, 64, pixel)


# ---------------------------------------------------------------------------------------------------------------------
# The parts of the coliseum


def floor_parts(floor, dais, inlay):
    def ring_color(r):
        # The floor is darker near the wall, as in a corner.
        t = max(0.0, (r - (R - 2.5)) / 2.5)
        return (1.0 - 0.35 * t,) * 3

    for ring in range(len(FLOOR_RINGS) - 1):
        r0, r1 = FLOOR_RINGS[ring], FLOOR_RINGS[ring + 1]
        mesh = dais if r1 <= DAIS_RADIUS else (inlay if r1 <= RING_RADIUS else floor)
        for i in range(SIDES):
            a0, a1 = corner_angle(i), corner_angle(i + 1)
            pts = [polar(r0, a0), polar(r1, a0), polar(r1, a1), polar(r0, a1)]
            if r0 == 0.0:
                pts = pts[1:]
            if mesh is inlay:
                uvs = [(p[0] / TRIM_REPEAT, p[2] / TRIM_REPEAT) for p in pts]
            elif mesh is dais:
                uvs = [(p[0] / 1.6, p[2] / 1.6) for p in pts]
            else:
                uvs = [(p[0] / FLOOR_REPEAT[0], p[2] / FLOOR_REPEAT[1]) for p in pts]
            colors = [ring_color(math.hypot(p[0], p[2])) for p in pts]
            if mesh is inlay:
                colors = [(1.0, 0.78, 0.42)] * len(pts)
            mesh.polygon(pts, (0.0, 1.0, 0.0), uvs, colors)


def wall_parts(wall, trim, recess, wall_col):
    for i in range(SIDES):
        a0, a1 = corner_angle(i), corner_angle(i + 1)
        p0, p1 = polar(R, a0), polar(R, a1)
        mid = i * STEP
        inward = (-math.sin(mid), 0.0, -math.cos(mid))
        along = normalize(sub(p1, p0))
        width = math.dist(p0, p1)
        u0 = i * width / WALL_REPEAT[0]

        def wall_quad(t0, t1, y0, y1):
            a, b = add(p0, scale(along, t0)), add(p0, scale(along, t1))
            pts = [(a[0], y0, a[2]), (b[0], y0, b[2]), (b[0], y1, b[2]), (a[0], y1, a[2])]
            uvs = [(u0 + t0 / WALL_REPEAT[0], -y0 / WALL_REPEAT[1]), (u0 + t1 / WALL_REPEAT[0], -y0 / WALL_REPEAT[1]),
                   (u0 + t1 / WALL_REPEAT[0], -y1 / WALL_REPEAT[1]), (u0 + t0 / WALL_REPEAT[0], -y1 / WALL_REPEAT[1])]
            # The bottom of the wall is darker, as in a corner.
            colors = [(0.72,) * 3 if y == 0.0 else (1.0,) * 3 for y in (y0, y0, y1, y1)]
            wall.polygon(pts, inward, uvs, colors)

        if i in GATE_SIDES:
            g0, g1 = (width - GATE_WIDTH) / 2, (width + GATE_WIDTH) / 2
            for y0, y1 in ((0.0, GATE_HEIGHT), (GATE_HEIGHT, WALL_HEIGHT)):
                wall_quad(0.0, g0, y0, y1)
                wall_quad(g1, width, y0, y1)
            wall_quad(g0, g1, GATE_HEIGHT, WALL_HEIGHT)
            gate(recess, trim, add(p0, scale(along, g0)), add(p0, scale(along, g1)), inward)
        else:
            for y0, y1 in ((0.0, 1.2), (1.2, WALL_HEIGHT)):
                wall_quad(0.0, width / 2, y0, y1)
                wall_quad(width / 2, width, y0, y1)

        # The collision of the wall: one high quad for each side.
        wall_col.polygon([p0, p1, (p1[0], WALL_COLLISION_HEIGHT, p1[2]), (p0[0], WALL_COLLISION_HEIGHT, p0[2])],
                         inward)

        # The coping on the top of the wall: a front face, a top face, and an underside.
        c0, c1 = polar(R - COPING_OVERHANG, a0), polar(R - COPING_OVERHANG, a1)
        b0, b1 = polar(R + LEDGE_DEPTH, a0), polar(R + LEDGE_DEPTH, a1)
        y0, y1 = WALL_HEIGHT, WALL_HEIGHT + COPING_HEIGHT
        u = i * width / TRIM_REPEAT
        uw = width / TRIM_REPEAT
        trim.polygon([(c0[0], y0, c0[2]), (c1[0], y0, c1[2]), (c1[0], y1, c1[2]), (c0[0], y1, c0[2])], inward,
                     [(u, 0.5), (u + uw, 0.5), (u + uw, 0.25), (u, 0.25)])
        trim.polygon([(c0[0], y1, c0[2]), (c1[0], y1, c1[2]), (b1[0], y1, b1[2]), (b0[0], y1, b0[2])],
                     (0.0, 1.0, 0.0), [(u, 0.0), (u + uw, 0.0), (u + uw, 0.6), (u, 0.6)])
        trim.polygon([(c0[0], y0, c0[2]), (c1[0], y0, c1[2]), (p1[0], y0, p1[2]), (p0[0], y0, p0[2])],
                     (0.0, -1.0, 0.0), [(u, 0.0), (u + uw, 0.0), (u + uw, 0.1), (u, 0.1)], tint=(0.6,) * 3)


def gate(recess, trim, left, right, inward):
    """A dark passage behind the wall, with a frame and iron bars."""
    out = scale(inward, -1.0)
    along = normalize(sub(right, left))
    back_l, back_r = add(left, scale(out, GATE_DEPTH)), add(right, scale(out, GATE_DEPTH))
    dark, black = (0.45,) * 3, (0.04, 0.03, 0.03)
    h = GATE_HEIGHT
    # The sides and the ceiling of the passage go from the wall color to black.
    recess.polygon([left, back_l, (back_l[0], h, back_l[2]), (left[0], h, left[2])], along,
                   colors=[dark, black, black, dark])
    recess.polygon([right, back_r, (back_r[0], h, back_r[2]), (right[0], h, right[2])], scale(along, -1.0),
                   colors=[dark, black, black, dark])
    recess.polygon([(left[0], h, left[2]), (right[0], h, right[2]), (back_r[0], h, back_r[2]),
                    (back_l[0], h, back_l[2])], (0.0, -1.0, 0.0), colors=[dark, dark, black, black])
    recess.polygon([left, right, back_r, back_l], (0.0, 1.0, 0.0), colors=[dark, dark, black, black])
    recess.polygon([back_l, back_r, (back_r[0], h, back_r[2]), (back_l[0], h, back_l[2])], inward,
                   colors=[black] * 4)
    # The lintel, a little in front of the wall. The pillars at the two sides of the gate are its posts.
    c = add(add(left, scale(along, GATE_WIDTH / 2)), scale(inward, 0.08))
    trim.box((c[0], 0.0, c[2]), along, out, GATE_WIDTH / 2 + 0.3, 0.2, h, h + 0.4, TRIM_REPEAT)
    # The bars are not in the room: ARENA draws them in each gate, and moves them down when an enemy comes out.


# The bars of a gate are this far behind the front of the wall, in the passage.
BARS_DEPTH = 0.35
# An enemy comes out of a gate at this distance from the front of the wall, between the two pillars of the gate.
GATE_SPAWN_DISTANCE = 1.0


def gate_bars(bars):
    """The bars of one gate, at the origin: x along the gate, +z to the center of the arena, y up from the floor."""
    along, inward = (1.0, 0.0, 0.0), (0.0, 0.0, 1.0)
    iron = (0.30, 0.28, 0.27)
    for k in range(1, 7):
        c = (-GATE_WIDTH / 2 + GATE_WIDTH * k / 7, 0.0, 0.0)
        bars.box(c, along, inward, 0.04, 0.04, 0.0, GATE_HEIGHT, 1.0, tint=iron, skip_back=False)
    for y in (0.9, 2.0):
        bars.box((0.0, 0.0, 0.0), along, inward, GATE_WIDTH / 2, 0.04, y, y + 0.08, 1.0, tint=iron, skip_back=False)


def gate_positions(units_per_meter=40.0):
    """For each gate: the position of its bars, the yaw of the gate (0 to 0xFFFF, to the center), and the point where
    an enemy comes out. In units of the game."""
    out = []
    apothem = R * math.cos(STEP / 2)
    for side in GATE_SIDES:
        mid = side * STEP
        bars = polar(apothem + BARS_DEPTH, mid)
        spawn = polar(apothem - GATE_SPAWN_DISTANCE, mid)
        yaw = int(round((mid + math.pi) / (2 * math.pi) * 0x10000)) & 0xFFFF
        out.append((tuple(int(round(v * units_per_meter)) for v in (bars[0], bars[2])), yaw,
                    tuple(int(round(v * units_per_meter)) for v in (spawn[0], spawn[2]))))
    return out


def pillar_angles():
    angles = []
    for side in GATE_SIDES:
        angles += [corner_angle(side), corner_angle(side + 1)]
    return sorted(angles)


BRAZIER_BASE = PILLAR_HEIGHT + 0.25
BRAZIER_HEIGHT = 0.45


def pillar_center(angle):
    """The center of the pillar at this angle. The wall is at the middle of a side or at a corner."""
    wall_r = R * math.cos(STEP / 2) if abs(round(angle / STEP) * STEP - angle) < 1e-6 else R
    return polar(wall_r - PILLAR_DEPTH / 2, angle)


def flame_positions(units_per_meter=40.0):
    """The positions of the flames that ARENA spawns in the braziers, in units of the game."""
    out = []
    for angle in pillar_angles():
        c = pillar_center(angle)
        out.append(tuple(int(round(v * units_per_meter)) for v in (c[0], BRAZIER_BASE + BRAZIER_HEIGHT - 0.1, c[2])))
    return out


def pillar_parts(trim, brazier, embers):
    for angle in pillar_angles():
        inward = (-math.sin(angle), 0.0, -math.cos(angle))
        out = scale(inward, -1.0)
        right = (math.cos(angle), 0.0, -math.sin(angle))
        center = pillar_center(angle)
        trim.box(center, right, out, PILLAR_WIDTH / 2, PILLAR_DEPTH / 2 + 0.3, 0.0, PILLAR_HEIGHT, TRIM_REPEAT,
                 tint=(0.92, 0.9, 0.88))
        # The base and the capital are a little wider.
        trim.box(center, right, out, PILLAR_WIDTH / 2 + 0.1, PILLAR_DEPTH / 2 + 0.4, 0.0, 0.35, TRIM_REPEAT,
                 tint=(0.8,) * 3)
        trim.box(center, right, out, PILLAR_WIDTH / 2 + 0.12, PILLAR_DEPTH / 2 + 0.42, PILLAR_HEIGHT,
                 PILLAR_HEIGHT + 0.25, TRIM_REPEAT)
        brazier_at(brazier, embers, (center[0], BRAZIER_BASE, center[2]))


def brazier_at(brazier, embers, base):
    n = 8
    bottom_r, top_r, height = 0.22, 0.5, BRAZIER_HEIGHT
    iron = (0.42, 0.36, 0.32)
    for k in range(n):
        a0, a1 = k * 2 * math.pi / n, (k + 1) * 2 * math.pi / n
        b0, b1 = add(base, polar(bottom_r, a0)), add(base, polar(bottom_r, a1))
        t0, t1 = add(base, polar(top_r, a0, height)), add(base, polar(top_r, a1, height))
        mid = (a0 + a1) / 2
        brazier.polygon([b0, b1, t1, t0], (math.sin(mid), -0.4, math.cos(mid)), tint=iron)
        # The embers fill the top of the bowl. They glow, so they get no light.
        e0, e1 = add(base, polar(top_r * 0.9, a0, height - 0.06)), add(base, polar(top_r * 0.9, a1, height - 0.06))
        center = add(base, (0.0, height + 0.05, 0.0))
        embers.polygon([center, e0, e1], (0.0, 1.0, 0.0), colors=[(1.0, 0.92, 0.55), (1.0, 0.42, 0.1),
                                                                  (1.0, 0.42, 0.1)])


# The temples, in the order of the banners from the north-east, clockwise from above. Each one has the color of its
# banner and the texture of its medallion in oot.o2r.
TEMPLES = [
    ("forest", (34, 104, 48), "gQuestIconMedallionForestTex"),
    ("fire", (156, 38, 28), "gQuestIconMedallionFireTex"),
    ("water", (34, 72, 160), "gQuestIconMedallionWaterTex"),
    ("spirit", (184, 98, 30), "gQuestIconMedallionSpiritTex"),
    ("shadow", (88, 46, 118), "gQuestIconMedallionShadowTex"),
    ("light", (190, 160, 60), "gQuestIconMedallionLightTex"),
]
# The center of the disc on the banner texture, in pixels from the top.
BANNER_DISC_Y = 26.0
BANNER_TOP = WALL_HEIGHT - 0.1
BANNER_BOTTOM = 0.7
BANNER_TIP = 0.35
BANNER_HALF_WIDTH = 0.75
MEDALLION_HALF_SIZE = 0.5


def banner_sides():
    """The side in the middle between two gates, in the order of TEMPLES: north-east (side 10) and then clockwise from
    above. The forest banner and the light banner are at the two sides of the north gate, in front of Link."""
    return [10, 6, 2, 22, 18, 14]


def banner_parts(banners, medallions):
    for side, banner, medallion in zip(banner_sides(), banners, medallions):
        mid = side * STEP
        inward = (-math.sin(mid), 0.0, -math.cos(mid))
        right = (math.cos(mid), 0.0, -math.sin(mid))
        c = polar(R * math.cos(STEP / 2) - 0.06, mid)
        w, top, bottom, tip = BANNER_HALF_WIDTH, BANNER_TOP, BANNER_BOTTOM, BANNER_TIP
        l, rr = add(c, scale(right, -w)), add(c, scale(right, w))
        pts = [(rr[0], top, rr[2]), (l[0], top, l[2]), (l[0], bottom, l[2]), (c[0], bottom - tip, c[2]),
               (rr[0], bottom, rr[2])]
        # The texture shows the banner from its left edge (u = 0) to its right edge (u = 1), top at v = 0.
        span = top - (bottom - tip)
        uvs = [(1.0, 0.0), (0.0, 0.0), (0.0, (top - bottom) / span), (0.5, 1.0), (1.0, (top - bottom) / span)]
        banner.polygon(pts, inward, uvs)
        # The medallion: a square a little in front of the disc of the banner.
        y = top - span * BANNER_DISC_Y / 64.0
        m = add(c, scale(inward, 0.03))
        h = MEDALLION_HALF_SIZE
        ml, mr = add(m, scale(right, -h)), add(m, scale(right, h))
        medallion.polygon([(mr[0], y + h, mr[2]), (ml[0], y + h, ml[2]), (ml[0], y - h, ml[2]),
                           (mr[0], y - h, mr[2])], inward, [(1.0, 0.0), (0.0, 0.0), (0.0, 1.0), (1.0, 1.0)])


def stand_parts(stands, merlons):
    top = WALL_HEIGHT + COPING_HEIGHT
    for i in range(SIDES):
        a0, a1 = corner_angle(i), corner_angle(i + 1)
        mid = i * STEP
        inward = (-math.sin(mid), 0.0, -math.cos(mid))
        for s in range(STAND_STEPS):
            r0 = R + LEDGE_DEPTH + s * STAND_DEPTH
            r1 = r0 + STAND_DEPTH
            y0, y1 = top + s * STAND_RISE, top + (s + 1) * STAND_RISE
            w0 = math.dist(polar(r0, a0), polar(r0, a1)) / TRIM_REPEAT
            # The riser faces the center. The tread is the seat.
            stands.polygon([polar(r0, a0, y0), polar(r0, a1, y0), polar(r0, a1, y1), polar(r0, a0, y1)], inward,
                           [(0, 0.6), (w0, 0.6), (w0, 0.0), (0, 0.0)], tint=(0.66, 0.6, 0.56))
            stands.polygon([polar(r0, a0, y1), polar(r0, a1, y1), polar(r1, a1, y1), polar(r1, a0, y1)],
                           (0.0, 1.0, 0.0), [(0, 0), (w0, 0), (w0, 1.0), (0, 1.0)], tint=(0.95, 0.9, 0.84))
        # The outer wall, from the last step to the top.
        r = R + LEDGE_DEPTH + STAND_STEPS * STAND_DEPTH
        y = top + STAND_STEPS * STAND_RISE
        w = math.dist(polar(r, a0), polar(r, a1))
        uw = w / WALL_REPEAT[0]
        stands.polygon([polar(r, a0, y), polar(r, a1, y), polar(r, a1, OUTER_WALL_HEIGHT),
                        polar(r, a0, OUTER_WALL_HEIGHT)], inward,
                       [(0, 0), (uw, 0), (uw, -(OUTER_WALL_HEIGHT - y) / WALL_REPEAT[1]),
                        (0, -(OUTER_WALL_HEIGHT - y) / WALL_REPEAT[1])], tint=(0.85, 0.8, 0.76))
        r_out = r + 0.6
        stands.polygon([polar(r, a0, OUTER_WALL_HEIGHT), polar(r, a1, OUTER_WALL_HEIGHT),
                        polar(r_out, a1, OUTER_WALL_HEIGHT), polar(r_out, a0, OUTER_WALL_HEIGHT)], (0.0, 1.0, 0.0),
                       tint=(0.8,) * 3)
        # One merlon on each side.
        right = (math.cos(mid), 0.0, -math.sin(mid))
        c = polar((r + r_out) / 2 * math.cos(STEP / 2), mid)
        merlons.box(c, right, scale(inward, -1.0), w * 0.22, 0.3, OUTER_WALL_HEIGHT,
                    OUTER_WALL_HEIGHT + MERLON_HEIGHT, TRIM_REPEAT, tint=(0.85, 0.8, 0.76), skip_back=False)


def sky_color(d):
    """The color of the sky in the direction d: warm at the horizon and near the sun, dark blue above."""
    elevation = math.degrees(math.asin(max(-1.0, min(1.0, d[1]))))
    stops = [(-10, (0.98, 0.62, 0.42)), (4, (1.0, 0.66, 0.44)), (14, (0.93, 0.52, 0.50)), (30, (0.58, 0.38, 0.58)),
             (55, (0.25, 0.22, 0.46)), (90, (0.10, 0.11, 0.28))]
    color = stops[-1][1]
    for (e0, c0), (e1, c1) in zip(stops, stops[1:]):
        if e0 <= elevation <= e1:
            color = mix(c0, c1, (elevation - e0) / (e1 - e0))
            break
    glow = max(0.0, dot(normalize(d), SUN_DIR)) ** 6
    return tuple(min(1.0, c + g) for c, g in zip(color, scale((0.55, 0.38, 0.18), glow)))


def sky_parts(sky):
    elevations = [-12, 0, 6, 14, 24, 36, 50, 66, 80, 90]
    n = 24
    for j in range(len(elevations) - 1):
        e0, e1 = elevations[j], elevations[j + 1]
        for k in range(n):
            a0, a1 = 360.0 * k / n, 360.0 * (k + 1) / n
            dirs = [direction(a0, e0), direction(a1, e0), direction(a1, e1), direction(a0, e1)]
            if e1 == 90:
                dirs = dirs[:3]
            pts = [scale(d, SKY_RADIUS) for d in dirs]
            centroid = scale(add(add(pts[0], pts[1]), pts[2]), 1.0 / 3.0)
            sky.polygon(pts, scale(centroid, -1.0), colors=[sky_color(d) for d in dirs])
    # The sun: a disc in front of the dome.
    c = scale(SUN_DIR, SKY_RADIUS * 0.97)
    right = normalize(cross(SUN_DIR, (0.0, 1.0, 0.0)))
    up = cross(right, SUN_DIR)
    ring = [add(c, add(scale(right, math.cos(t) * 3.2), scale(up, math.sin(t) * 3.2)))
            for t in (2 * math.pi * k / 16 for k in range(16))]
    sky.polygon(ring, scale(SUN_DIR, -1.0), colors=[(1.0, 0.93, 0.72)] * 16)
    # A few stars in the east, where the sky is dark.
    rng = random.Random(1708)
    for _ in range(36):
        d = direction(rng.uniform(20, 160), rng.uniform(42, 85))
        c = scale(d, SKY_RADIUS * 0.98)
        right = normalize(cross(d, (0.0, 1.0, 0.0)))
        up = cross(right, d)
        s = rng.uniform(0.12, 0.25)
        b = rng.uniform(0.55, 0.95)
        pts = [add(c, scale(right, s)), add(c, scale(up, s)), add(c, scale(right, -s)), add(c, scale(up, -s))]
        sky.polygon(pts, scale(d, -1.0), colors=[(b, b, b * 1.05)] * 4)


# ---------------------------------------------------------------------------------------------------------------------
# glTF


def rotation_from_z(d):
    """The quaternion (x, y, z, w) that turns +Z to the direction d."""
    d = normalize(d)
    axis = (-d[1], d[0], 0.0)  # cross((0, 0, 1), d)
    axis_length = math.sqrt(axis[0] ** 2 + axis[1] ** 2)
    if axis_length == 0.0:
        return [0.0, 0.0, 0.0, 1.0] if d[2] > 0 else [1.0, 0.0, 0.0, 0.0]
    angle = math.acos(max(-1.0, min(1.0, d[2])))
    s = math.sin(angle / 2) / axis_length
    return [axis[0] * s, axis[1] * s, 0.0, math.cos(angle / 2)]


# The segment of the display list that sets the tint of the coliseum, and the tint of the sky. ARENA sets the two
# segments each frame (Arena.cpp), so the light changes with the waves.
WORLD_TINT_SEGMENT = 8
SKY_TINT_SEGMENT = 9


def materials():
    """Each material: the name, the texture file (or None), the base color, unlit, and the glTF extras."""
    world = {"tintSegment": WORLD_TINT_SEGMENT}
    out = [
        ("floor", "floor.png", None, False, world),
        ("dais", "dais.png", None, False, world),
        ("inlay", "trim.png", None, False, world),
        ("wall", "wall.png", None, False, world),
        ("trim", "trim.png", None, False, world),
        ("iron", None, [1.0, 1.0, 1.0, 1.0], False, world),
        ("embers", None, [1.0, 1.0, 1.0, 1.0], True, {}),
        ("sky", None, [1.0, 1.0, 1.0, 1.0], True, {"tintSegment": SKY_TINT_SEGMENT}),
    ]
    for name, _, _ in TEMPLES:
        out.append(("banner_" + name, "banner_%s.png" % name, None, False, world))
    for name, _, texture in TEMPLES:
        game_texture = {"path": "textures/icon_item_24_static/" + texture, "width": 24, "height": 24}
        out.append(("medallion_" + name, None, None, False, dict(world, gameTexture=game_texture)))
    return out


def build_meshes():
    m = {mat[0]: i for i, mat in enumerate(materials())}
    floor = Mesh("floor", m["floor"])
    dais = Mesh("dais", m["dais"])
    inlay = Mesh("inlay", m["inlay"])
    wall = Mesh("vis_wall", m["wall"])
    wall_col = Mesh("col_wall", m["wall"], shade=False)
    trim = Mesh("trim", m["trim"])
    trim_vis = Mesh("vis_trim", m["trim"])
    stands = Mesh("vis_stands", m["trim"])
    merlons = Mesh("vis_merlons", m["trim"])
    recess = Mesh("vis_gates", m["iron"])
    bars = Mesh("dl_gate_bars", m["iron"], shade=False)
    brazier = Mesh("vis_braziers", m["iron"])
    embers = Mesh("vis_embers", m["embers"], shade=False)
    banners = [Mesh("vis_banner_" + name, m["banner_" + name]) for name, _, _ in TEMPLES]
    medallions = [Mesh("vis_medallion_" + name, m["medallion_" + name]) for name, _, _ in TEMPLES]
    sky = Mesh("vis_sky", m["sky"], shade=False)

    floor_parts(floor, dais, inlay)
    wall_parts(wall, trim_vis, recess, wall_col)
    gate_bars(bars)
    pillar_parts(trim, brazier, embers)
    banner_parts(banners, medallions)
    stand_parts(stands, merlons)
    sky_parts(sky)
    return [floor, dais, inlay, wall, wall_col, trim, trim_vis, stands, merlons, recess, bars, brazier, embers] + \
        banners + \
        medallions + [sky]


def make_textures(out_dir):
    floor_texture(os.path.join(out_dir, "floor.png"))
    dais_texture(os.path.join(out_dir, "dais.png"))
    wall_texture(os.path.join(out_dir, "wall.png"))
    trim_texture(os.path.join(out_dir, "trim.png"))
    for name, color, _ in TEMPLES:
        banner_texture(os.path.join(out_dir, "banner_%s.png" % name), color)


def make(out_dir):
    os.makedirs(out_dir, exist_ok=True)
    make_textures(out_dir)

    images = sorted({mat[1] for mat in materials() if mat[1]})
    gltf_materials = []
    for name, tex, color, unlit, extras in materials():
        pbr = {"metallicFactor": 0.0}
        if tex:
            pbr["baseColorTexture"] = {"index": images.index(tex)}
        if color:
            pbr["baseColorFactor"] = color
        mat = {"name": name, "pbrMetallicRoughness": pbr}
        if unlit:
            mat["extensions"] = {"KHR_materials_unlit": {}}
        if extras:
            mat["extras"] = extras
        gltf_materials.append(mat)

    buf = GltfBuffer()
    meshes, nodes = [], []
    for mesh in build_meshes():
        if not mesh.indices:
            continue
        prim = {
            "attributes": {
                "POSITION": buf.add(mesh.positions, "fff", "VEC3", 5126, 34962),
                "TEXCOORD_0": buf.add(mesh.uvs, "ff", "VEC2", 5126, 34962),
                "COLOR_0": buf.add(mesh.colors, "ffff", "VEC4", 5126, 34962),
            },
            "indices": buf.add(mesh.indices, "H", "SCALAR", 5123, 34963),
            "material": mesh.material,
        }
        meshes.append({"name": mesh.name, "primitives": [prim]})
        nodes.append({"name": mesh.name, "mesh": len(meshes) - 1})

    # The light of a directional light goes along -Z of its node, so the node looks away from the sun.
    nodes.append({"name": "sun", "rotation": rotation_from_z(SUN_DIR),
                  "extensions": {"KHR_lights_punctual": {"light": 0}}})
    # Link starts near the south gate and looks to the center (-Z).
    nodes.append({"name": "spawn", "translation": [0.0, 0.0, SPAWN_Z], "rotation": [0.0, 1.0, 0.0, 0.0]})

    doc = {
        "asset": {"version": "2.0", "generator": "oot-vr make_arena_scene.py"},
        "extensionsUsed": ["KHR_lights_punctual", "KHR_materials_unlit"],
        "scene": 0,
        "scenes": [{
            "name": "arena_scene",
            "nodes": list(range(len(nodes))),
            "extras": {"ambient": list(AMBIENT), "fogColor": list(sky_color((0.0, 0.0, 1.0))), "fogNear": 996,
                       "fogFar": 12800},
        }],
        "nodes": nodes,
        "meshes": meshes,
        "materials": gltf_materials,
        "textures": [{"source": i} for i in range(len(images))],
        "images": [{"uri": tex} for tex in images],
        "extensions": {"KHR_lights_punctual": {"lights": [{"name": "sun", "type": "directional",
                                                           "color": list(SUN_COLOR),
                                                           "intensity": SUN_INTENSITY}]}},
    }
    buf.fill(doc)
    path = os.path.join(out_dir, "arena_scene.gltf")
    with open(path, "w") as f:
        json.dump(doc, f, indent=1)
        f.write("\n")
    return path


if __name__ == "__main__":
    print(make(sys.argv[1] if len(sys.argv) > 1 else os.path.join(os.path.dirname(__file__), "scene")))
    # sColiseumGates in Arena.cpp must have these values.
    for (bx, bz), yaw, (sx, sz) in gate_positions():
        print("    { { %d.0f, %d.0f }, 0x%04X, { %d.0f, %d.0f } }," % (bx, bz, yaw, sx, sz))
    # sColiseumFlames in Arena.cpp must have these positions.
    for p in flame_positions():
        print("    { %d.0f, %d.0f, %d.0f }," % p)
