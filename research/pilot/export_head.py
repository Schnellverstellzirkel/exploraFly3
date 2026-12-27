
import bpy
import numpy as np


def arrayof(source, key, s, dt=np.float32):
    a = np.empty(s, dtype=dt)
    source.foreach_get(key, a.ravel())
    return a


def readmesh(name, out, level=None):
    obj = bpy.data.objects[name]
    if level is not None:
        obj.modifiers[0].levels = level
    bpy.context.view_layer.update()
    deps = bpy.context.evaluated_depsgraph_get()
    geom = obj.evaluated_get(deps)
    mesh = geom.data
    basis = "GEO-head_animation_realistic"
    le = bpy.data.objects[basis + ".sclera.L"].matrix_world.translation
    re = bpy.data.objects[basis + ".sclera.R"].matrix_world.translation
    origin = (le + re) * 0.5
    scale = 64.0 / (le - re).length
    mw = np.asarray(geom.matrix_world, dtype=float)
    points = arrayof(mesh.vertices, "co", (len(mesh.vertices), 3))
    normals = arrayof(mesh.vertices, "normal", (len(mesh.vertices), 3))
    uv = arrayof(mesh.uv_layers[0].uv, "vector", (len(mesh.loops), 2))
    tris = arrayof(mesh.loop_triangles, "vertices", (len(mesh.loop_triangles), 3), np.int32)
    loops = arrayof(mesh.loop_triangles, "loops", tris.shape, np.int32)
    xyz = ((points @ mw[:3, :3].T + mw[:3, 3]) - np.array(origin)) * scale
    xyz[:, 1] *= -1
    nrm = normals @ mw[:3, :3].T
    nrm[:, 1] *= -1
    nrm /= np.maximum(np.linalg.norm(nrm, axis=1)[:, None], 1e-8)
    np.savez(out, p=xyz, n=nrm, f=tris[:, ::-1], uv=uv[loops[:, ::-1]])
    print(
        "MODEL", name, level, out, points.shape, len(tris), xyz.min(0).round(2), xyz.max(0).round(2)
    )


readmesh("GEO-head_animation_realistic", "head1.npz", 1)
