#!/usr/bin/env python3
"""Generate the DBroot boot animation GLB.

Scene: a rotating 3D VR headset (matching the site's ASCII headset shape)
above a static ASCII-art "DBroot" wordmark. Site colors: orange + off-white.
"""
import json
import math
import struct
import sys

ORANGE = [1.0, 0.42, 0.11]
WHITE = [0.91, 0.91, 0.89]
DARK = [0.035, 0.04, 0.05]

MATERIALS = [
    ('DBrootOrange', ORANGE, [0.55, 0.20, 0.04]),
    ('DBrootWhite', WHITE, [0.38, 0.38, 0.36]),
    ('DBrootDark', DARK, [0.0, 0.0, 0.0]),
]
MAT_INDEX = {name: i for i, (name, _, _) in enumerate(MATERIALS)}


def box(cx, cy, cz, sx, sy, sz):
    """Axis-aligned box as (positions, normals, indices)."""
    hx, hy, hz = sx / 2.0, sy / 2.0, sz / 2.0
    faces = [
        ([(hx, -hy, -hz), (hx, hy, -hz), (hx, hy, hz), (hx, -hy, hz)], (1, 0, 0)),
        ([(-hx, -hy, hz), (-hx, hy, hz), (-hx, hy, -hz), (-hx, -hy, -hz)], (-1, 0, 0)),
        ([(-hx, hy, -hz), (-hx, hy, hz), (hx, hy, hz), (hx, hy, -hz)], (0, 1, 0)),
        ([(-hx, -hy, hz), (-hx, -hy, -hz), (hx, -hy, -hz), (hx, -hy, hz)], (0, -1, 0)),
        ([(-hx, -hy, hz), (hx, -hy, hz), (hx, hy, hz), (-hx, hy, hz)], (0, 0, 1)),
        ([(hx, -hy, -hz), (-hx, -hy, -hz), (-hx, hy, -hz), (hx, hy, -hz)], (0, 0, -1)),
    ]
    pos, nrm, idx = [], [], []
    for verts, n in faces:
        base = len(pos)
        for (x, y, z) in verts:
            pos.append((x + cx, y + cy, z + cz))
            nrm.append(n)
        idx += [base, base + 1, base + 2, base, base + 2, base + 3]
    return pos, nrm, idx


class Mesh:
    def __init__(self):
        self.buckets = {}

    def bucket(self, mat):
        if mat not in self.buckets:
            self.buckets[mat] = {'pos': [], 'nrm': [], 'idx': []}
        return self.buckets[mat]

    def add_box(self, mat, cx, cy, cz, sx, sy, sz):
        b = self.bucket(mat)
        p, n, ix = box(cx, cy, cz, sx, sy, sz)
        base = len(b['pos'])
        b['pos'] += p
        b['nrm'] += n
        b['idx'] += [base + i for i in ix]


# ---------------------------------------------------------------------------
# 1. Headset mesh (rotates around Y)
# ---------------------------------------------------------------------------
def build_headset():
    m = Mesh()
    # Main headset body: orange shell with a dark front face plate.
    m.add_box('DBrootOrange', 0.0, 0.0, 0.0, 2.80, 1.45, 0.72)
    m.add_box('DBrootDark', 0.0, 0.0, 0.385, 2.46, 1.14, 0.05)
    # Front edge trim (slim orange frame around the dark face).
    m.add_box('DBrootWhite', 0.0, 0.70, 0.41, 2.50, 0.045, 0.05)
    m.add_box('DBrootWhite', 0.0, -0.70, 0.41, 2.50, 0.045, 0.05)
    m.add_box('DBrootWhite', -1.25, 0.0, 0.41, 0.045, 1.40, 0.05)
    m.add_box('DBrootWhite', 1.25, 0.0, 0.41, 0.045, 1.40, 0.05)

    # Lens rings (pixel rings) on the front face.
    for lx in (-0.62, 0.62):
        for i in range(22):
            a = (i / 22.0) * math.pi * 2.0
            px = lx + math.cos(a) * 0.36
            py = math.sin(a) * 0.36
            m.add_box('DBrootWhite', px, py, 0.43, 0.11, 0.11, 0.08)
        # Inner lens dot.
        m.add_box('DBrootOrange', lx, 0.0, 0.44, 0.15, 0.15, 0.08)

    # Nose bridge and bottom tracking sensor.
    m.add_box('DBrootWhite', 0.0, -0.28, 0.43, 0.10, 0.26, 0.09)
    m.add_box('DBrootWhite', 0.0, -0.74, 0.25, 0.22, 0.07, 0.30)

    # Top strap: chain of boxes arcing over the top to the back.
    steps = 12
    for i in range(steps + 1):
        t = i / float(steps)
        a = math.radians(78.0 + t * 138.0)  # top -> back
        y = -0.10 + 0.98 * math.sin(a)
        z = -0.18 + 1.08 * math.cos(a)
        m.add_box('DBrootOrange', 0.0, y, z, 0.26, 0.17, 0.20)

    # Side straps from the left and right edges curling to the back band.
    for side in (-1.0, 1.0):
        for i in range(6):
            t = i / 5.0
            x = side * (1.42 - 1.10 * t)
            y = 0.12 - 0.10 * t
            z = -0.10 - 1.22 * t
            m.add_box('DBrootOrange', x, y, z, 0.18, 0.16, 0.22)
    # Back band.
    for i in range(5):
        x = -0.40 + i * 0.20
        m.add_box('DBrootWhite', x, 0.02, -1.35, 0.15, 0.16, 0.18)

    # Tracking orbit dots around the headset.
    for i in range(18):
        a = (i / 18.0) * math.pi * 2.0
        m.add_box('DBrootWhite', math.cos(a) * 1.72, -0.92, math.sin(a) * 1.0,
                  0.055, 0.055, 0.055)
    return m


# ---------------------------------------------------------------------------
# 2. Static ASCII "DBroot" text mesh
# ---------------------------------------------------------------------------
ASCII_ROWS = [
    " ____   ____   _ __    ___    ___    _     ",
    "|  _ \\ | __ ) | '__|  / _ \\  / _ \\ | |_   ",
    "| | | ||  _ \\ | |    | | | || | | || __|  ",
    "| |_| || |_) ||_|    | (_) || (_) || |_   ",
    "|____/ |____/         \\___/  \\___/  \\__|  ",
]


def glyph(ch):
    """Return boxes as (fx, fy, fw, fh) fractions of the cell size."""
    if ch == '_':
        return [(0.0, -0.38, 1.02, 0.13)]
    if ch == '|':
        return [(0.0, 0.0, 0.14, 0.82)]
    if ch == "'":
        return [(0.10, 0.30, 0.14, 0.26)]
    if ch == '/':
        out = []
        for i in range(6):
            t = i / 5.0
            out.append((-0.29 + 0.58 * t, -0.36 + 0.72 * t, 0.18, 0.15))
        return out
    if ch == '\\':
        out = []
        for i in range(6):
            t = i / 5.0
            out.append((0.29 - 0.58 * t, -0.36 + 0.72 * t, 0.18, 0.15))
        return out
    if ch == '(' or ch == ')':
        out = []
        sign = -1.0 if ch == '(' else 1.0
        for i in range(7):
            t = i / 6.0
            k = 2.0 * t - 1.0
            fx = sign * (0.30 - 0.56 * k * k)
            fy = -0.36 + 0.72 * t
            out.append((fx, fy, 0.17, 0.14))
        return out
    return []


def build_ascii_text():
    m = Mesh()
    cw, ch, depth = 0.15, 0.30, 0.10
    nrows = len(ASCII_ROWS)
    ncols = max(len(r) for r in ASCII_ROWS)
    for r, row in enumerate(ASCII_ROWS):
        for c, chx in enumerate(row):
            rects = glyph(chx)
            if not rects:
                continue
            cx = (c - (ncols - 1) / 2.0) * cw
            cy = ((nrows - 1) / 2.0 - r) * ch
            mat = 'DBrootOrange' if chx == '_' else 'DBrootWhite'
            for (fx, fy, fw, fh) in rects:
                m.add_box(mat, cx + fx * cw, cy + fy * ch, 0.0,
                          fw * cw, fh * ch, depth)
    return m


def pack_f32(vals):
    return b''.join(struct.pack('<f', v) for v in vals)


def pack_u16(vals):
    return b''.join(struct.pack('<H', v) for v in vals)


def main(out):
    binary = bytearray()
    buffer_views = []
    accessors = []
    meshes = []

    def add_view(data, target=None):
        while len(binary) % 4:
            binary.append(0)
        off = len(binary)
        binary.extend(data)
        bv = {'buffer': 0, 'byteOffset': off, 'byteLength': len(data)}
        if target is not None:
            bv['target'] = target
        buffer_views.append(bv)
        return len(buffer_views) - 1

    def add_mesh(name, mesh):
        prims = []
        for mat_name in sorted(mesh.buckets.keys(), key=lambda n: MAT_INDEX[n]):
            b = mesh.buckets[mat_name]
            if not b['idx']:
                continue
            pos = b['pos']
            nrm = b['nrm']
            idx = b['idx']
            pv = add_view(pack_f32([c for p in pos for c in p]), 34962)
            nv = add_view(pack_f32([c for n in nrm for c in n]), 34962)
            iv = add_view(pack_u16(idx), 34963)
            xs = [p[0] for p in pos]; ys = [p[1] for p in pos]; zs = [p[2] for p in pos]
            p_acc = len(accessors)
            accessors.append({
                'bufferView': pv, 'componentType': 5126, 'count': len(pos), 'type': 'VEC3',
                'min': [min(xs), min(ys), min(zs)], 'max': [max(xs), max(ys), max(zs)],
            })
            n_acc = len(accessors)
            accessors.append({'bufferView': nv, 'componentType': 5126, 'count': len(nrm), 'type': 'VEC3'})
            i_acc = len(accessors)
            accessors.append({'bufferView': iv, 'componentType': 5123, 'count': len(idx), 'type': 'SCALAR'})
            prims.append({
                'attributes': {'POSITION': p_acc, 'NORMAL': n_acc},
                'indices': i_acc,
                'material': MAT_INDEX[mat_name],
            })
        meshes.append({'name': name, 'primitives': prims})
        return len(meshes) - 1

    headset_mesh = add_mesh('DBrootHeadsetMesh', build_headset())
    ascii_mesh = add_mesh('DBrootAsciiMesh', build_ascii_text())

    # Headset spins one full turn around Y over 2.4 s and loops cleanly.
    times = [0.0, 0.6, 1.2, 1.8, 2.4]
    rots = []
    for i in range(5):
        half = (i * 90.0) * 0.5 * math.pi / 180.0  # 0, 45, 90, 135, 180 deg
        rots.append((0.0, math.sin(half), 0.0, math.cos(half)))
    tv = add_view(pack_f32(times))
    rv = add_view(pack_f32([c for r in rots for c in r]))
    t_acc = len(accessors)
    accessors.append({'bufferView': tv, 'componentType': 5126, 'count': len(times), 'type': 'SCALAR',
                      'min': [min(times)], 'max': [max(times)]})
    r_acc = len(accessors)
    accessors.append({'bufferView': rv, 'componentType': 5126, 'count': len(rots), 'type': 'VEC4'})

    gltf = {
        'asset': {'generator': 'DBroot Boot Animation Generator', 'version': '3.0'},
        'scene': 0,
        'scenes': [{'name': 'DBrootScene', 'nodes': [0, 1]}],
        'nodes': [
            {
                'mesh': headset_mesh, 'name': 'DBrootHeadset',
                'rotation': [0.0, 0.0, 0.0, 1.0],
                'translation': [0.0, 0.72, -13.0], 'scale': [1.0, 1.0, 1.0],
            },
            {
                'mesh': ascii_mesh, 'name': 'DBrootAsciiText',
                'rotation': [0.0, 0.0, 0.0, 1.0],
                'translation': [0.0, -1.18, -13.0], 'scale': [1.0, 1.0, 1.0],
            },
        ],
        'animations': [{
            'name': 'DBrootHeadsetSpin',
            'channels': [
                {'sampler': 0, 'target': {'node': 0, 'path': 'rotation'}},
            ],
            'samplers': [
                {'input': t_acc, 'output': r_acc, 'interpolation': 'LINEAR'},
            ],
        }],
        'materials': [{
            'name': name, 'doubleSided': True,
            'emissiveFactor': emissive,
            'pbrMetallicRoughness': {
                'baseColorFactor': [color[0], color[1], color[2], 1.0],
                'metallicFactor': 0.1, 'roughnessFactor': 0.4,
            },
        } for name, color, emissive in MATERIALS],
        'meshes': meshes,
        'accessors': accessors,
        'bufferViews': buffer_views,
        'buffers': [{'byteLength': len(binary)}],
    }
    while len(binary) % 4:
        binary.append(0)
    gltf['buffers'][0]['byteLength'] = len(binary)
    json_chunk = json.dumps(gltf, separators=(',', ':')).encode('utf-8')
    while len(json_chunk) % 4:
        json_chunk += b' '
    bin_chunk = bytes(binary)
    total = 12 + 8 + len(json_chunk) + 8 + len(bin_chunk)
    with open(out, 'wb') as f:
        f.write(struct.pack('<4sII', b'glTF', 2, total))
        f.write(struct.pack('<I4s', len(json_chunk), b'JSON'))
        f.write(json_chunk)
        f.write(struct.pack('<I4s', len(bin_chunk), b'BIN\x00'))
        f.write(bin_chunk)
    print(f'wrote {out}: {total} bytes, {len(accessors)} accessors, '
          f'{sum(len(m["primitives"]) for m in meshes)} primitives')


if __name__ == '__main__':
    main(sys.argv[1] if len(sys.argv) > 1 else 'dbroot.glb')
