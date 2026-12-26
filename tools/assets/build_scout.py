# SPDX-License-Identifier: GPL-3.0-or-later
# Builds a plain Garidian scout for the far distance, by eye after the original films. Needs numpy.
#
#   python build_scout.py <out cinematic.glb>
import json, struct, sys
import numpy as np

parts = {}


def solid(material, low, high):  # two outlines with the same number of corners, joined by walls
    low, high = np.array(low, float), np.array(high, float)
    n, middle = len(low), np.concatenate([low, high]).mean(0)
    faces = [[low[0], low[i], low[i + 1]] for i in range(1, n - 1)] + [[high[0], high[i], high[i + 1]] for i in range(1, n - 1)]
    for i in range(n):
        k = (i + 1) % n
        faces += [[low[i], low[k], high[k]], [low[i], high[k], high[i]]]
    for f in faces:
        f = np.array(f)
        if np.cross(f[1] - f[0], f[2] - f[0]) @ (f.mean(0) - middle) < 0:
            f = f[::-1]
        parts.setdefault(material, []).append(f)


def plate(material, outline, y0, y1, shrink=1.0):  # an outline (x, z) between two heights
    o = np.array(outline, float)
    c = o.mean(0)
    solid(material, [[x, y0, z] for x, z in o], [[x, y1, z] for x, z in (o - c) * shrink + c])


def box(material, x0, x1, y0, y1, z0, z1):
    plate(material, [(x0, z0), (x1, z0), (x1, z1), (x0, z1)], y0, y1)


for s in (1, -1):
    wing = [(0, 3), (s * 17, 6), (s * 17, -7), (s * 6, -10), (0, -10)]
    plate('Hull', wing, -.6, .6, .97)
    box('Trim', s * 1.2, s * 2.2, .5, .75, -9, 2)
    plate('Hull', [(s * 16.5, 9), (s * 19.5, 8), (s * 20, -11), (s * 17, -12)], -1.3, 1.3, .86)
    box('EM_Nacelle_' + 'SP'[s > 0], s * 19.6, s * 20.1, -.6, .6, -7, 4)
    box('EM_Bussard_' + 'SP'[s > 0], s * 17.2, s * 18.8, -.6, .6, 7.8, 8.9)
plate('Hull', [(-3.5, -4), (3.5, -4), (2.6, 10), (0, 13), (-2.6, 10)], -1.4, 1.8, .8)
plate('Dark', [(-2, 1), (2, 1), (1.4, 8), (-1.4, 8)], 1.7, 3.0, .6)
plate('Trim', [(-.5, -14), (.5, -14), (.5, -6), (-.5, -6)], -2.6, .9, .8)

COLOURS = {'Hull': [.27, .22, .165], 'Trim': [.14, .012, .024], 'Dark': [.02, .02, .025]}
GLOW = {'EM_Nacelle': [.03, .67, .62], 'EM_Bussard': [.01, .27, .83]}


def main():
    if len(sys.argv) != 2:
        sys.exit('python build_scout.py <out cinematic.glb>')
    blob, views, accessors, prims, materials = b'', [], [], [], []
    for name, tris in parts.items():
        v = np.array(tris).astype(np.float32)
        n = np.cross(v[:, 1] - v[:, 0], v[:, 2] - v[:, 0])
        n = np.repeat(n / np.linalg.norm(n, axis=1, keepdims=True), 3, axis=0).astype(np.float32)
        v = v.reshape(-1, 3)
        a = {}
        for key, data in (('POSITION', v), ('NORMAL', n)):
            views.append({'buffer': 0, 'byteOffset': len(blob), 'byteLength': data.nbytes})
            blob += data.tobytes()
            accessors.append({'bufferView': len(views) - 1, 'componentType': 5126, 'count': len(data), 'type': 'VEC3',
                              'min': data.min(0).tolist(), 'max': data.max(0).tolist()})
            a[key] = len(accessors) - 1
        prims.append({'attributes': a, 'material': len(materials)})
        glow = GLOW.get(name[:-2])
        materials.append({'name': name, 'emissiveFactor': glow or [0, 0, 0], 'pbrMetallicRoughness': {
            'baseColorFactor': (COLOURS.get(name) or [.05, .1, .1]) + [1], 'metallicFactor': .1, 'roughnessFactor': .65}})
    j = {'asset': {'version': '2.0', 'generator': 'OpenAFU tools/assets/build_scout.py'}, 'scene': 0, 'scenes': [{'nodes': [0]}],
         'nodes': [{'name': 'Garidian-Scout', 'children': [1]}, {'name': 'LOD0', 'mesh': 0}], 'meshes': [{'name': 'Scout', 'primitives': prims}],
         'materials': materials, 'accessors': accessors, 'bufferViews': views, 'buffers': [{'byteLength': len(blob)}]}
    s = json.dumps(j, separators=(',', ':')).encode()
    s += b' ' * (-len(s) % 4)
    with open(sys.argv[1], 'wb') as f:
        f.write(b'glTF' + struct.pack('<II', 2, 28 + len(s) + len(blob)) + struct.pack('<I', len(s)) + b'JSON' + s)
        f.write(struct.pack('<I', len(blob)) + b'BIN\0' + blob)


if __name__ == '__main__':
    main()
