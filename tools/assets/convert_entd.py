# SPDX-License-Identifier: GPL-3.0-or-later
# Usage: python convert_entd.py <in.glb> <out.glb>   (the Enterprise-D conversion as delivered, 2026-12-19)
# Brings the Enterprise-D conversion (bow -Z, HP_ points, plain material names) in line with
# OpenAFU's asset contract: bow +Z, origin at the original game model's pivot, AP_ attachment
# empties (arrow = local +Y), EM_ emission groups. The binary chunk (geometry, textures) is untouched.
import json, math, struct, sys

def load(p):
    d = open(p, 'rb').read()
    assert d[:4] == b'glTF'
    jl = struct.unpack_from('<I', d, 12)[0]
    j = json.loads(d[20:20 + jl])
    rest = d[20 + jl:]
    return j, rest

def save(p, j, rest):
    s = json.dumps(j, separators=(',', ':')).encode()
    while len(s) % 4: s += b' '
    total = 12 + 8 + len(s) + len(rest)
    out = b'glTF' + struct.pack('<II', 2, total) + struct.pack('<I', len(s)) + b'JSON' + s + rest
    open(p, 'wb').write(out)

def quat_y_to(d):
    # shortest rotation taking (0,1,0) to d
    x, y, z = d
    l = math.sqrt(x*x + y*y + z*z); x, y, z = x/l, y/l, z/l
    dot = y
    if dot > 0.999999: return [0, 0, 0, 1]
    if dot < -0.999999: return [1, 0, 0, 0]
    ax = [z, 0.0, -x]  # (0,1,0) x d
    w = 1 + dot
    q = [ax[0], ax[1], ax[2], w]
    n = math.sqrt(sum(c*c for c in q))
    return [c/n for c in q]

AP = {
 'HP_Phaser_Dorsal_Port': 'AP_Phaser_SaucerDorsal_P', 'HP_Phaser_Dorsal_Starboard': 'AP_Phaser_SaucerDorsal_S',
 'HP_Phaser_Dorsal_Bow': 'AP_Phaser_SaucerDorsal_Bow', 'HP_Phaser_Ventral_Port': 'AP_Phaser_SaucerVentral_P',
 'HP_Phaser_Ventral_Starboard': 'AP_Phaser_SaucerVentral_S', 'HP_Phaser_Ventral_Bow': 'AP_Phaser_SaucerVentral_Bow',
 'HP_Phaser_Pylon_Port': 'AP_Phaser_Pylon_P', 'HP_Phaser_Pylon_Starboard': 'AP_Phaser_Pylon_S',
 'HP_Impulse_Port': 'AP_Engine_Impulse_Saucer_P', 'HP_Impulse_Starboard': 'AP_Engine_Impulse_Saucer_S',
 'HP_Impulse_Main': 'AP_Engine_Impulse_Main', 'HP_Bussard_Port': 'AP_Engine_Bussard_P', 'HP_Bussard_Starboard': 'AP_Engine_Bussard_S',
 'HP_Warp_Port': 'AP_Engine_Nacelle_P', 'HP_Warp_Starboard': 'AP_Engine_Nacelle_S', 'HP_Deflector': 'AP_Engine_Deflector',
 'HP_Shield_Port': 'AP_Shield_P', 'HP_Shield_Starboard': 'AP_Shield_S', 'HP_Shield_Bow': 'AP_Shield_Bow', 'HP_Shield_Stern': 'AP_Shield_Stern',
 'HP_Damage_Nacelle_Port': 'AP_Damage_Nacelle_P', 'HP_Damage_Nacelle_Starboard': 'AP_Damage_Nacelle_S',
 'HP_Damage_Bridge': 'AP_Damage_Bridge', 'HP_Damage_Engineering': 'AP_Damage_Engineering',
 'HP_Torpedo_Forward': 'AP_Torpedo_Fwd', 'HP_Torpedo_Aft': 'AP_Torpedo_Aft', 'HP_Tractor_Ventral': 'AP_Tractor_Ventral',
 'HP_Shuttle_Main': 'AP_Shuttle_Main',
}
EM = {  # material -> emission group (engines and lights renamed EM_<Group>; hull cabins keep their names)
 'Warp_Port': 'Nacelle_P', 'Warp_Starboard': 'Nacelle_S', 'Bussard_Port': 'Bussard_P', 'Bussard_Starboard': 'Bussard_S',
 'Deflector': 'Deflector', 'Impulse_Main': 'Impulse_Main', 'Impulse_Port': 'Impulse_Saucer_P', 'Impulse_Starboard': 'Impulse_Saucer_S',
 'Nav_Port': 'NavLight_P', 'Nav_Starboard': 'NavLight_S', 'Nav_Strobe': 'Strobe',
}
CABINS = {'Hull_Upper': 'Windows_Upper', 'Hull_Lower': 'Windows_Lower', 'Hull_Drive': 'Windows_Drive', 'Rim_Windows': 'Windows_Rim'}

# The original ENTERPRS.3DV in glTF axes: z -290.2..350.9, y -77.2..55.1 around the game's pivot.
ORIG_Z = (-290.2, 350.9); ORIG_Y = (-77.2, 55.1)

def convert(src, dst):
    j, rest = load(src)
    N = j['nodes']
    # current bounds from the position accessors' min/max (rest pose; children of the root have no transforms)
    for n in N[1:35]:
        assert not any(k in n for k in ('translation', 'rotation', 'scale', 'matrix')), n['name']
    lo = [1e9]*3; hi = [-1e9]*3
    for n in N:
        if 'mesh' not in n: continue
        for p in j['meshes'][n['mesh']]['primitives']:
            a = j['accessors'][p['attributes']['POSITION']]
            for k in range(3): lo[k] = min(lo[k], a['min'][k]); hi[k] = max(hi[k], a['max'][k])
    # after the half turn about Y: z -> -z, x -> -x
    zlo, zhi = -hi[2], -lo[2]; ylo, yhi = lo[1], hi[1]
    kz = (zhi - zlo) / (ORIG_Z[1] - ORIG_Z[0]); ky = (yhi - ylo) / (ORIG_Y[1] - ORIG_Y[0])
    oc_z = (ORIG_Z[0] + ORIG_Z[1]) / 2 * kz; oc_y = (ORIG_Y[0] + ORIG_Y[1]) / 2 * ky
    tz = oc_z - (zlo + zhi) / 2; ty = oc_y - (ylo + yhi) / 2
    for n in N:
        if n.get('name') in AP:
            d = n.get('extras', {}).get('direction')
            n['name'] = AP[n['name']]
            if d: n['rotation'] = quat_y_to(d)
    for m in j['materials']:
        nm = m['name']
        if nm in EM: m['name'] = 'EM_' + EM[nm]
        elif nm in CABINS: m.setdefault('extras', {})['afu_emission'] = CABINS[nm]
    root = {'name': 'Enterprise-D', 'rotation': [0, 1, 0, 0], 'translation': [0, round(ty, 3), round(tz, 3)], 'children': [0],
            'extras': {'note': 'OpenAFU: bow turned to +Z, origin moved to the original game model\'s pivot'}}
    N.append(root)
    sc = j['scenes'][j.get('scene', 0)]
    sc['nodes'] = [len(N) - 1]
    j['asset']['generator'] = j['asset'].get('generator', '') + ' + OpenAFU asset-contract conversion'
    save(dst, j, rest)
    print(dst, 'translation', root['translation'], 'kz %.4f ky %.4f' % (kz, ky))

if __name__ == '__main__':
    convert(sys.argv[1], sys.argv[2])
