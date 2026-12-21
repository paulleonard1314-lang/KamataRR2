"""Pictures of the finished KEM1 files, read back from disk; lit about as the menu is (three lights and a studio map added by the parts' strength)."""
import os, sys, struct, math, numpy as np, bpy
from mathutils import Vector
sys.path.insert(0, os.path.dirname(os.path.abspath(__file__)))
def unqoi(d, n):
    out = bytearray(); t = [(0, 0, 0)] * 64; p = (0, 0, 0); i = 0
    while len(out) < n * 3:
        b = d[i]; i += 1
        if b == 0xFE: p = tuple(d[i:i + 3]); i += 3
        elif b >> 6 == 0: p = t[b]
        elif b >> 6 == 1: p = tuple((c + ((b >> s) & 3) - 2) & 255 for c, s in zip(p, (4, 2, 0)))
        elif b >> 6 == 2:
            g = (b & 63) - 32; e = d[i]; i += 1; p = ((p[0] + g + (e >> 4) - 8) & 255, (p[1] + g) & 255, (p[2] + g + (e & 15) - 8) & 255)
        else: out += bytes(p) * ((b & 63) + 1); continue
        t[(p[0] * 3 + p[1] * 5 + p[2] * 7 + 2805) % 64] = p; out += bytes(p)
    return np.frombuffer(bytes(out[:n * 3]), np.uint8)
def read(path):
    d = open(path, 'rb').read(); assert d[:4] == b'KEM1'
    w, h, q = struct.unpack_from('<III', d, 4); px = unqoi(d[16:16 + q], w * h).reshape(h, w, 3); at = 16 + q
    n, = struct.unpack_from('<I', d, at); at += 4; parts = []
    for _ in range(n):
        s, v, i = struct.unpack_from('<III', d, at); at += 12
        a = np.frombuffer(d, '<f4', v * 8, at).reshape(-1, 8); at += v * 32; b = np.frombuffer(d, '<u4', i, at).reshape(-1, 3); at += i * 4; parts.append((s, a, b))
    assert at == len(d); return px, parts
def shot(path, views, size=(900, 675), spp=10):
    bpy.ops.wm.read_factory_settings(use_empty=True); S = bpy.context.scene
    px, parts = read(path); h, w = px.shape[:2]
    im = bpy.data.images.new('t', w, h); a = np.ones((h, w, 4), np.float32); a[..., :3] = px[::-1] / 255.; im.pixels.foreach_set(a.ravel())
    lo, hi = np.full(3, 1e9), np.full(3, -1e9)
    for st, v, t in parts:
        m = bpy.data.materials.new(str(st)); m.use_nodes = True; nt = m.node_tree; b = nt.nodes['Principled BSDF']
        i = nt.nodes.new('ShaderNodeTexImage'); i.image = im; nt.links.new(i.outputs[0], b.inputs['Base Color'])
        b.inputs['Roughness'].default_value = .62 - .4 * st / 128; b.inputs['Metallic'].default_value = 0; b.inputs['Specular IOR Level'].default_value = .15 + 1.0 * st / 128
        P = np.column_stack([v[:, 0], v[:, 2], -v[:, 1]]); lo = np.minimum(lo, P.min(0)); hi = np.maximum(hi, P.max(0))
        me = bpy.data.meshes.new('p'); me.from_pydata(P.tolist(), [], t.tolist()); me.materials.append(m)
        uv = me.uv_layers.new(); uv.data.foreach_set('uv', np.column_stack([v[:, 6], 1 - v[:, 7]])[t.ravel()].ravel().astype(np.float32))
        me.shade_smooth(); me.normals_split_custom_set_from_vertices(np.column_stack([v[:, 3], v[:, 5], -v[:, 4]]).tolist())
        S.collection.objects.link(bpy.data.objects.new('p', me))
    W = bpy.data.worlds.new('w'); S.world = W; W.use_nodes = True; W.node_tree.nodes['Background'].inputs[0].default_value = (.62, .66, .74, 1); W.node_tree.nodes['Background'].inputs[1].default_value = .75
    c = Vector((lo + hi) / 2); R = np.linalg.norm(hi - lo) / 2
    cam = bpy.data.objects.new('c', bpy.data.cameras.new('c')); cam.data.type = 'ORTHO'; cam.data.clip_end = 9999; S.collection.objects.link(cam); S.camera = cam
    L = []
    for e, a in ((3.2, .15), (1.6, .5)): l = bpy.data.lights.new('s', 'SUN'); l.energy = e; l.angle = a; o = bpy.data.objects.new('s', l); S.collection.objects.link(o); L.append(o)
    S.render.engine = 'CYCLES'; S.cycles.samples = spp; S.cycles.use_denoising = True; S.cycles.max_bounces = 2; S.view_settings.view_transform = 'Standard'
    S.render.resolution_x, S.render.resolution_y = size; S.render.image_settings.file_format = 'JPEG'; S.render.image_settings.quality = 92; S.render.use_persistent_data = True
    for az, el, out in views:
        a, e = math.radians(az), math.radians(el); d = Vector((math.sin(a) * math.cos(e), math.cos(a) * math.cos(e), math.sin(e)))
        cam.data.ortho_scale = R * 1.9; cam.location = c + d * R * 4; cam.rotation_euler = d.to_track_quat('Z', 'Y').to_euler()
        L[0].rotation_euler = (d + Vector((0, 0, 1.3))).to_track_quat('Z', 'Y').to_euler(); L[1].rotation_euler = Vector((-d.y, d.x, .5)).to_track_quat('Z', 'Y').to_euler()
        S.render.filepath = out; bpy.ops.render.render(write_still=True)
if __name__ == '__main__':
    for n in sys.argv[1:]: shot(f'out/{n}.kem', [(48, 24, os.path.abspath(f'out/{n}_a.jpg')), (-140, 22, os.path.abspath(f'out/{n}_b.jpg'))])
