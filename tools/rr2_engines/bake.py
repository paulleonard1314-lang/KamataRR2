"""Atlas, bake and export (KEM1)."""
import math, struct, time
import numpy as np
import bpy
from mathutils import Matrix, Vector
from mats import MATS


def material(name, kit, image, size):
    base, decals = kit.decals.get(name, (name, []))
    c0, c1, kind, _ = MATS[base]
    m = bpy.data.materials.new(name); m.use_nodes = True
    nt = m.node_tree; N, L = nt.nodes, nt.links; N.clear()
    def node(t, **k):
        n = N.new('ShaderNode' + t)
        for a, b in k.items(): setattr(n, a, b)
        return n
    def math_(op, a, b=None, c=None, clamp=False):
        n = node('Math', operation=op, use_clamp=clamp)
        for i, x in enumerate((a, b, c)):
            if x is None: continue
            if isinstance(x, (int, float)): n.inputs[i].default_value = x
            else: L.new(x, n.inputs[i])
        return n.outputs[0]
    def dot(a, v):
        n = node('VectorMath', operation='DOT_PRODUCT'); L.new(a, n.inputs[0])
        if isinstance(v, Vector): n.inputs[1].default_value = v
        else: L.new(v, n.inputs[1])
        return n.outputs['Value']
    def mix(f, a, b, blend='MIX'):
        n = node('Mix', data_type='RGBA', blend_type=blend)
        for i, x in ((0, f), (6, a), (7, b)):
            if isinstance(x, (int, float)): n.inputs[i].default_value = x
            elif isinstance(x, tuple): n.inputs[i].default_value = (*x, 1)
            else: L.new(x, n.inputs[i])
        return n.outputs[2]
    def noise(scale, detail=3, rough=.6):
        n = node('TexNoise'); n.inputs['Scale'].default_value = scale; n.inputs['Detail'].default_value = detail; n.inputs['Roughness'].default_value = rough
        L.new(pos, n.inputs['Vector']); return n.outputs[0]
    def ramp(x, lo, hi): return math_('DIVIDE', math_('SUBTRACT', x, lo), hi - lo, clamp=True)
    geo = node('NewGeometry'); pos, nor = geo.outputs['Position'], geo.outputs['Normal']
    sep = node('SeparateXYZ'); L.new(pos, sep.inputs[0])
    # the colour
    raw = node('UVMap', uv_map='RAW'); rs = node('SeparateXYZ'); L.new(raw.outputs[0], rs.inputs[0]); along = rs.outputs[1]   # how far along a pipe
    if kind == 'cast': f = ramp(math_('ADD', math_('MULTIPLY', noise(1.1, 2, .6), .3), math_('MULTIPLY', noise(.14, 4, .6), .7)), .36, .64)
    elif kind == 'crinkle': f = ramp(noise(1.7, 2, .6), .42, .58)
    elif kind == 'brushed':   # RRV's silver: soft streaks across the panel
        mp = node('Mapping'); L.new(pos, mp.inputs[0]); mp.inputs['Rotation'].default_value = (.5, .5, .75); mp.inputs['Scale'].default_value = (.035, .3, .3)
        n = node('TexNoise'); n.inputs['Scale'].default_value = .6; n.inputs['Detail'].default_value = 3; L.new(mp.outputs[0], n.inputs['Vector']); f = ramp(n.outputs[0], .38, .66)
    elif kind == 'carbon':
        a = math_('MULTIPLY', math_('ADD', math_('ADD', sep.outputs[0], sep.outputs[1]), sep.outputs[2]), .42)
        b = math_('MULTIPLY', math_('SUBTRACT', math_('ADD', sep.outputs[1], sep.outputs[2]), sep.outputs[0]), .42)
        f = math_('ABSOLUTE', math_('SUBTRACT', math_('GREATER_THAN', math_('FRACT', a), .5), math_('GREATER_THAN', math_('FRACT', b), .5)))
    elif kind == 'mesh':
        a = math_('MULTIPLY', math_('ADD', sep.outputs[0], sep.outputs[1]), .4); b = math_('MULTIPLY', math_('SUBTRACT', sep.outputs[1], sep.outputs[0]), .4)
        f = math_('MULTIPLY', math_('GREATER_THAN', math_('FRACT', a), .32), math_('GREATER_THAN', math_('FRACT', b), .32))
    elif kind == 'pleat':
        f = math_('GREATER_THAN', math_('FRACT', math_('MULTIPLY', math_('ARCTAN2', sep.outputs[0], math_('SUBTRACT', sep.outputs[1], 8)), 9)), .5)
    else: f = ramp(noise(.12), .35, .65)
    col = mix(f, c0, c1)
    if kind in ('heat', 'heat2'):   # the pipes as RRV paints them: cream steel with weld seams; hot ones banded gold, brown and blue
        if kind == 'heat2':
            t = math_('ADD', .5, math_('MULTIPLY', .5, math_('COSINE', math_('MULTIPLY', math_('SUBTRACT', along, 13), 2 * math.pi / 58))))
            t = math_('ADD', t, math_('MULTIPLY', math_('SUBTRACT', noise(.12), .5), .22))
            for lo, hi, c, k in ((.42, .6, (.66, .54, .33), .85), (.6, .76, (.42, .25, .17), .85), (.76, .88, (.13, .14, .36), .9), (.955, 1.0, (.62, .66, .74), .8)):
                col = mix(math_('MULTIPLY', ramp(t, lo, hi), k), col, c)
        seam = math_('LESS_THAN', math_('ABSOLUTE', math_('SUBTRACT', math_('FRACT', math_('DIVIDE', math_('ADD', along, 6), 19)), .5)), .016)
        col = mix(math_('MULTIPLY', seam, .45), col, (.30, .29, .26))
    for img, c, u, v, sz in decals:
        d = node('VectorMath', operation='SUBTRACT'); L.new(pos, d.inputs[0]); d.inputs[1].default_value = c
        cu = math_('ADD', math_('DIVIDE', dot(d.outputs[0], u), sz[0]), .5); cv = math_('ADD', math_('DIVIDE', dot(d.outputs[0], v), sz[1]), .5)
        cmb = node('CombineXYZ'); L.new(cu, cmb.inputs[0]); L.new(cv, cmb.inputs[1])
        t = node('TexImage', extension='CLIP', interpolation='Cubic'); t.image = img; L.new(cmb.outputs[0], t.inputs[0])
        face = math_('GREATER_THAN', dot(nor, u.cross(v)), .5)
        col = mix(math_('MULTIPLY', t.outputs['Alpha'], face), col, t.outputs['Color'])
    # wear on the edges, contact shadow and grime in the corners, a little more light from above
    bev = node('Bevel', samples=6); bev.inputs['Radius'].default_value = .9
    edge = ramp(math_('SUBTRACT', 1, dot(bev.outputs[0], nor)), .01, .14)
    if kind not in ('heat', 'heat2', 'mesh', 'pleat') and base not in ('rubber', 'hole'):
        col = mix(math_('MULTIPLY', edge, math_('MULTIPLY', noise(.6), .45)), col, (min(1, c0[0] * 1.5 + .13), min(1, c0[1] * 1.5 + .13), min(1, c0[2] * 1.5 + .13)))
    ao = node('AmbientOcclusion', samples=10); ao.inputs['Distance'].default_value = 16
    shade = math_('ADD', .24, math_('MULTIPLY', math_('POWER', ao.outputs['AO'], 1.2), .80))
    nz = node('SeparateXYZ'); L.new(nor, nz.inputs[0])
    shade = math_('MULTIPLY', shade, math_('ADD', .95, math_('MULTIPLY', nz.outputs[2], .09)))
    grime = math_('MULTIPLY', math_('SUBTRACT', 1, ao.outputs['AO'], clamp=True), ramp(noise(.22), .4, .7))
    col = mix(math_('MULTIPLY', grime, .25), col, (.07, .06, .05))
    sc = node('VectorMath', operation='SCALE'); L.new(col, sc.inputs[0]); L.new(shade, sc.inputs['Scale'])
    em = node('Emission'); L.new(sc.outputs[0], em.inputs[0]); out = node('OutputMaterial'); L.new(em.outputs[0], out.inputs[0])
    t = node('TexImage'); t.image = image; N.active = t; t.select = True
    return m


def export(kit, path, size=1024, samples=6):
    t0 = time.time()
    S = bpy.context.scene
    image = bpy.data.images.new('atlas', size, size, alpha=False, float_buffer=False); image.colorspace_settings.name = 'Non-Color'
    mats = {n: material(n, kit, image, size) for n in {it.mat for it in kit.items}}
    names = list(mats)
    # every item's first place on one object (the bake's), the other places on another (its shadows)
    def build(name, placed):
        vs, fs, mi, uv, own, sm = [], [], [], [], [], []
        for it, P in placed:
            b = len(vs); flip = P.to_3x3().determinant() < 0
            vs += [P @ v for v in it.verts]
            for k, f in enumerate(it.faces):
                fs.append([b + i for i in (f[::-1] if flip else f)]); mi.append(names.index(it.mat)); own.append(it)
                uv += (it.uvs[k] if it.uvs else [(0, 0)] * len(f))
        me = bpy.data.meshes.new(name); me.from_pydata(vs, [], fs)
        for n in names: me.materials.append(mats[n])
        me.polygons.foreach_set('material_index', mi)
        o = bpy.data.objects.new(name, me); S.collection.objects.link(o)
        return o, me, own, uv
    atlas, me, own, uv = build('atlas', [(it, it.places[0]) for it in kit.items])
    build('others', [(it, P) for it in kit.items for P in it.places[1:]])
    layer = me.uv_layers.new(name='UVMap'); layer.data.foreach_set('uv', np.array(uv, np.float32).ravel())
    raw = me.uv_layers.new(name='RAW'); raw.data.foreach_set('uv', np.array(uv, np.float32).ravel()); me.uv_layers.active_index = 0; me.uv_layers[0].active_render = True
    bpy.context.view_layer.objects.active = atlas; atlas.select_set(True)
    ob = bpy.ops.object; ob.mode_set(mode='EDIT'); bpy.ops.mesh.select_all(action='DESELECT'); ob.mode_set(mode='OBJECT')
    me.polygons.foreach_set('select', [it.uvs is None for it in own])
    S.tool_settings.mesh_select_mode = (False, False, True)
    ob.mode_set(mode='EDIT')
    bpy.ops.uv.smart_project(angle_limit=math.radians(50), island_margin=0)
    bpy.ops.mesh.select_all(action='SELECT'); bpy.ops.uv.select_all(action='SELECT')
    bpy.ops.uv.average_islands_scale()
    ob.mode_set(mode='OBJECT')
    U = np.empty(len(me.loops) * 2, np.float32); me.uv_layers[0].data.foreach_get('uv', U); U = U.reshape(-1, 2)
    for p, it in zip(me.polygons, own): U[p.loop_start:p.loop_start + p.loop_total] *= it.weight
    me.uv_layers[0].data.foreach_set('uv', U.ravel())
    ob.mode_set(mode='EDIT'); bpy.ops.mesh.select_all(action='SELECT'); bpy.ops.uv.select_all(action='SELECT')
    bpy.ops.uv.pack_islands(rotate=True, margin_method='FRACTION', margin=2.2 / size, shape_method='AABB')
    ob.mode_set(mode='OBJECT')
    me.uv_layers[0].data.foreach_get('uv', U.reshape(-1)); 
    U = np.empty(len(me.loops) * 2, np.float32); me.uv_layers[0].data.foreach_get('uv', U); U = U.reshape(-1, 2)
    S.render.engine = 'CYCLES'; S.cycles.samples = samples; S.cycles.use_denoising = False
    S.render.bake.margin = 4; S.render.bake.use_clear = True
    bpy.ops.object.bake(type='EMIT')
    px = np.empty(size * size * 4, np.float32); image.pixels.foreach_get(px); px = px.reshape(size, size, 4)[::-1]
    rgb = (np.clip(px[..., :3], 0, 1) * 255 + .5).astype(np.uint8)
    # the mesh of every place, by the parts' strength
    parts = {}
    start = 0
    for it in kit.items:
        loops = sum(map(len, it.faces)); iu = U[start:start + loops]; start += loops
        m = bpy.data.meshes.new('n'); m.from_pydata(it.verts, [], it.faces); m.shade_smooth() if hasattr(m, 'shade_smooth') else None
        m.set_sharp_from_angle(angle=math.radians(it.angle))
        nor = np.array([c.vector for c in m.corner_normals]); m.validate()
        fl = [i for f in it.faces for i in f]
        verts = np.array([it.verts[i] for i in fl])
        tri = []; b = 0
        for f in it.faces:
            tri += [(b, b + i, b + i + 1) for i in range(1, len(f) - 1)]; b += len(f)
        tri = np.array(tri)
        st = MATS[kit.decals.get(it.mat, (it.mat,))[0]][3]
        for P in it.places:
            R = np.array(P.to_3x3()); T = np.array(P.translation)
            p = verts @ R.T + T; n = nor @ np.linalg.inv(R); n /= np.maximum(np.linalg.norm(n, axis=1), 1e-9)[:, None]
            t = tri[:, ::-1] if np.linalg.det(R) < 0 else tri
            vv, ii = parts.setdefault(st, ([], []))
            base = sum(map(len, vv))
            vv.append(np.column_stack([p[:, 0], -p[:, 2], p[:, 1], n[:, 0], -n[:, 2], n[:, 1], iu[:, 0], 1 - iu[:, 1]])); ii.append(t + base)
        bpy.data.meshes.remove(m)
    out = [b'KEM1', struct.pack('<II', size, size)]
    q = qoi(rgb); out += [struct.pack('<I', len(q)), q, struct.pack('<I', len(parts))]
    tris = 0; lo = np.full(3, 1e9); hi = -lo
    for st, (vv, ii) in sorted(parts.items(), reverse=True):
        v = np.concatenate(vv).astype('<f4'); i = np.concatenate(ii).astype('<u4')
        v, inv = np.unique(v.round(5), axis=0, return_inverse=True); i = inv.reshape(-1)[i].astype('<u4')
        tris += len(i); lo = np.minimum(lo, v[:, :3].min(0)); hi = np.maximum(hi, v[:, :3].max(0))
        out += [struct.pack('<III', st, len(v), i.size), v.tobytes(), i.tobytes()]
    open(path, 'wb').write(b''.join(out))
    used = np.mean(px[..., :3].sum(-1) > 0)
    print(f'{path}: {tris} tris, box {lo.round()} {hi.round()}, atlas used {used:.2f}, {time.time() - t0:.0f}s, {sum(map(len, out)) // 1024} KB', flush=True)
    return rgb


def qoi(rgb):
    """The QOI stream's chunks of an RGB picture (no header or end mark): runs, the 64-entry table, differences, plain colours."""
    out = bytearray(); table = [None] * 64; pr = pg = pb = 0; run = 0
    data = rgb.reshape(-1, 3).tolist()
    for r, g, b in data:
        if r == pr and g == pg and b == pb:
            run += 1
            if run == 62: out.append(0xC0 | 61); run = 0
            continue
        if run: out.append(0xC0 | (run - 1)); run = 0
        h = (r * 3 + g * 5 + b * 7 + 255 * 11) % 64
        if table[h] == (r, g, b): out.append(h)
        else:
            table[h] = (r, g, b)
            dr, dg, db = ((r - pr + 128) & 255) - 128, ((g - pg + 128) & 255) - 128, ((b - pb + 128) & 255) - 128
            if -2 <= dr < 2 and -2 <= dg < 2 and -2 <= db < 2: out.append(0x40 | (dr + 2) << 4 | (dg + 2) << 2 | (db + 2))
            elif -32 <= dg < 32 and -8 <= dr - dg < 8 and -8 <= db - dg < 8: out += bytes((0x80 | (dg + 32), (dr - dg + 8) << 4 | (db - dg + 8)))
            else: out += bytes((0xFE, r, g, b))
        pr, pg, pb = r, g, b
    if run: out.append(0xC0 | (run - 1))
    return bytes(out)
