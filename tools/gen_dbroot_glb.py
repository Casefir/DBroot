#!/usr/bin/env python3
"""Generate a DBROOT 3D text boot animation GLB (matches the Fexz GLB layout)."""
import json
import struct
import sys


def box(cx, cy, cz, sx, sy, sz):
    """Axis-aligned box as (positions, normals, indices)."""
    hx, hy, hz = sx / 2.0, sy / 2.0, sz / 2.0
    faces = [
        # +X
        ([(hx, -hy, -hz), (hx, hy, -hz), (hx, hy, hz), (hx, -hy, hz)], (1, 0, 0)),
        # -X
        ([(-hx, -hy, hz), (-hx, hy, hz), (-hx, hy, -hz), (-hx, -hy, -hz)], (-1, 0, 0)),
        # +Y
        ([(-hx, hy, -hz), (-hx, hy, hz), (hx, hy, hz), (hx, hy, -hz)], (0, 1, 0)),
        # -Y
        ([(-hx, -hy, hz), (-hx, -hy, -hz), (hx, -hy, -hz), (hx, -hy, hz)], (0, -1, 0)),
        # +Z
        ([(-hx, -hy, hz), (hx, -hy, hz), (hx, hy, hz), (-hx, hy, hz)], (0, 0, 1)),
        # -Z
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


# Rectangles per letter in (u, v) space, u in [0, W], v in [0, H].
W, H, T, GAP = 0.80, 1.60, 0.20, 0.22


def rects_for(ch):
    if ch == 'D':
        return [
            (0, 0, T, H), (0, H - T, W, H), (0, 0, W, T), (W - T, 0, W, H),
        ]
    if ch == 'B':
        mid = H / 2.0
        return [
            (0, 0, T, H), (0, H - T, W, H), (0, mid - T / 2, W, mid + T / 2),
            (0, 0, W, T), (W - T, mid, W, H), (W - T, 0, W, mid),
        ]
    if ch == 'R':
        mid = H * 0.46
        return [
            (0, 0, T, H), (0, H - T, W, H), (mid, mid, mid + T, mid + T),
            (W - T, mid, W, H), (W * 0.58, mid * 0.55, W * 0.58 + T, mid),
            (W * 0.78, 0, W * 0.78 + T, mid * 0.55), (0.30, mid * 0.55, W * 0.78, mid * 0.55 + T),
        ]
    if ch == 'O':
        return [
            (T, H - T, W - T, H), (T, 0, W - T, T),
            (0, T, T, H - T), (W - T, T, W, H - T),
        ]
    if ch == 'T':
        return [
            (0, H - T, W, H), (W / 2 - T / 2, 0, W / 2 + T / 2, H),
        ]
    raise ValueError(ch)


def build_group(text, cursor):
    pos, nrm, idx = [], [], []
    depth = 0.36
    for ch in text:
        for (u0, v0, u1, v1) in rects_for(ch):
            cx = cursor + (u0 + u1) / 2.0
            cz = (v0 + v1) / 2.0 - H / 2.0
            p, nm, ix = box(cx, 0.0, cz, u1 - u0, depth, v1 - v0)
            base = len(pos)
            pos += p
            nrm += nm
            idx += [base + i for i in ix]
        cursor += W + GAP
    return pos, nrm, idx


def pack_f32(vals):
    return b''.join(struct.pack('<f', v) for v in vals)


def pack_u16(vals):
    return b''.join(struct.pack('<H', v) for v in vals)


def main(out):
    groups = [('DB', 'DBrootPurple', [0.62, 0.12, 1.0]), ('ROOT', 'DBrootCyan', [0.05, 0.78, 1.0])]
    binary = bytearray()
    buffer_views = []
    accessors = []
    primitives = []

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

    total_chars = sum(len(t) for t, _, _ in groups)
    total_width = total_chars * W + (total_chars - 1) * GAP
    cursor = -total_width / 2.0
    for text, _, _ in groups:
        pos, nrm, idx = build_group(text, cursor)
        cursor += len(text) * (W + GAP)
        flat_pos = [c for p in pos for c in p]
        flat_nrm = [c for n in nrm for c in n]
        pv = add_view(pack_f32(flat_pos), 34962)
        nv = add_view(pack_f32(flat_nrm), 34962)
        iv = add_view(pack_u16(idx), 34963)
        xs = [p[0] for p in pos]; ys = [p[1] for p in pos]; zs = [p[2] for p in pos]
        accessors.append({
            'bufferView': pv, 'componentType': 5126, 'count': len(pos), 'type': 'VEC3',
            'min': [min(xs), min(ys), min(zs)], 'max': [max(xs), max(ys), max(zs)],
        })
        accessors.append({'bufferView': nv, 'componentType': 5126, 'count': len(nrm), 'type': 'VEC3'})
        accessors.append({'bufferView': iv, 'componentType': 5123, 'count': len(idx), 'type': 'SCALAR'})
        primitives.append({
            'attributes': {'POSITION': len(accessors) - 3, 'NORMAL': len(accessors) - 2},
            'indices': len(accessors) - 1,
            'material': len(primitives),
        })

    # Animation: same pulse/wobble as the Fexz animation.
    times = [0.0, 0.5, 1.0, 1.5, 2.0, 2.5, 3.0, 3.5, 4.0]
    rots = [
        (0.7071067811865476, 0.7071067811865476, 0.0, 0.0),
        (0.7045627, 0.7045627, 0.05992803, 0.05992803),
        (0.7020217, 0.7020217, 0.08464932, 0.08464932),
        (0.7045627, 0.7045627, 0.05992803, 0.05992803),
        (0.7071067811865476, 0.7071067811865476, 0.0, 0.0),
        (0.7045627, 0.7045627, -0.05992803, -0.05992803),
        (0.7020217, 0.7020217, -0.08464932, -0.08464932),
        (0.7045627, 0.7045627, -0.05992803, -0.05992803),
        (0.7071067811865476, 0.7071067811865476, 0.0, 0.0),
    ]
    scales = [
        (0.94, 0.94, 0.94), (0.9706147, 0.9706147, 0.9706147),
        (0.9965686, 0.9965686, 0.9965686), (1.0139104, 1.0139104, 1.0139104),
        (1.02, 1.02, 1.02), (1.0139104, 1.0139104, 1.0139104),
        (0.9965686, 0.9965686, 0.9965686), (0.9706147, 0.9706147, 0.9706147),
        (0.94, 0.94, 0.94),
    ]
    tv = add_view(pack_f32(times))
    rv = add_view(pack_f32([c for r in rots for c in r]))
    sv = add_view(pack_f32([c for s in scales for c in s]))
    t_acc = len(accessors)
    accessors.append({'bufferView': tv, 'componentType': 5126, 'count': len(times), 'type': 'SCALAR',
                      'min': [min(times)], 'max': [max(times)]})
    r_acc = len(accessors)
    accessors.append({'bufferView': rv, 'componentType': 5126, 'count': len(rots), 'type': 'VEC4'})
    s_acc = len(accessors)
    accessors.append({'bufferView': sv, 'componentType': 5126, 'count': len(scales), 'type': 'VEC3'})

    gltf = {
        'asset': {'generator': 'DBroot Boot Animation Generator', 'version': '2.0'},
        'scene': 0,
        'scenes': [{'name': 'DBrootScene', 'nodes': [0]}],
        'nodes': [{
            'mesh': 0, 'name': 'DBrootLogo',
            'rotation': [0.7071067811865476, 0.0, 0.0, 0.7071067811865476],
            'translation': [0.0, 0.0, -13.0], 'scale': [1.0, 1.0, 1.0],
        }],
        'animations': [{
            'name': 'DBrootPulse',
            'channels': [
                {'sampler': 0, 'target': {'node': 0, 'path': 'rotation'}},
                {'sampler': 1, 'target': {'node': 0, 'path': 'scale'}},
            ],
            'samplers': [
                {'input': t_acc, 'output': r_acc, 'interpolation': 'LINEAR'},
                {'input': t_acc, 'output': s_acc, 'interpolation': 'LINEAR'},
            ],
        }],
        'materials': [{
            'name': name, 'doubleSided': True,
            'emissiveFactor': color,
            'pbrMetallicRoughness': {
                'baseColorFactor': [color[0], color[1], color[2], 1.0],
                'metallicFactor': 0.1, 'roughnessFactor': 0.35,
            },
        } for _, name, color in groups],
        'meshes': [{'name': 'DBrootText', 'primitives': primitives}],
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
    print(f'wrote {out}: {total} bytes, {len(accessors)} accessors')


if __name__ == '__main__':
    main(sys.argv[1] if len(sys.argv) > 1 else 'dbroot.glb')
