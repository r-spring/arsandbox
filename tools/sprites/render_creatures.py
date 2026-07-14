"""Blender headless: render top-down moody flipbook frames from an animated GLB."""
import argparse
import bpy, math, sys, os

SCRATCH = os.path.dirname(os.path.abspath(__file__))
argv = sys.argv[sys.argv.index("--") + 1:] if "--" in sys.argv else []
parser = argparse.ArgumentParser()
parser.add_argument("--glb", default="assets/sprites-src/whale.glb")
parser.add_argument("--outdir", default="assets/sprites-src/whale_frames")
parser.add_argument("--n-frames", type=int, default=8)
parser.add_argument("--res", type=int, default=512)
args = parser.parse_args(argv)

GLB = args.glb
OUTDIR = args.outdir
os.makedirs(OUTDIR, exist_ok=True)
N_FRAMES = args.n_frames
RES = args.res

# clean scene
bpy.ops.wm.read_factory_settings(use_empty=True)
bpy.ops.import_scene.gltf(filepath=GLB)
sc = bpy.context.scene

# report animations
acts = list(bpy.data.actions)
print("ACTIONS:", [(a.name, a.frame_range[:]) for a in acts])
f0, f1 = (sc.frame_start, sc.frame_end)
if acts:
    swim = next((a for a in acts if "swim" in a.name.lower()), acts[0])
    f0, f1 = int(swim.frame_range[0]), int(swim.frame_range[1])
    for ob in bpy.data.objects:
        if ob.animation_data:
            ob.animation_data.action = swim
print("FRAME RANGE:", f0, f1)

# bounding box over mesh objects (world space)
depsgraph = bpy.context.evaluated_depsgraph_get()
mins = [1e9] * 3; maxs = [-1e9] * 3
for ob in bpy.data.objects:
    if ob.type != 'MESH':
        continue
    eob = ob.evaluated_get(depsgraph)
    for c in eob.bound_box:
        w = eob.matrix_world @ bpy.data.objects[ob.name].matrix_world.to_3x3().to_4x4().to_translation().__class__(c)  # fallback below
# simpler: use matrix_world directly
from mathutils import Vector
mins = Vector((1e9,) * 3); maxs = Vector((-1e9,) * 3)
for ob in bpy.data.objects:
    if ob.type != 'MESH':
        continue
    for c in ob.bound_box:
        w = ob.matrix_world @ Vector(c)
        mins = Vector(map(min, mins, w)); maxs = Vector(map(max, maxs, w))
center = (mins + maxs) / 2
dims = maxs - mins
print("BBOX:", tuple(mins), tuple(maxs))

# top-down orthographic camera
cam_data = bpy.data.cameras.new("cam"); cam_data.type = 'ORTHO'
cam_data.ortho_scale = max(dims.x, dims.y) * 1.25
cam = bpy.data.objects.new("cam", cam_data)
sc.collection.objects.link(cam)
cam.location = (center.x, center.y, maxs.z + max(dims) * 2)
cam.rotation_euler = (0, 0, 0)  # looking straight down -Z
sc.camera = cam

# moody abyss lighting: cool key, teal rim, dim blue fill
def add_light(name, ltype, loc, rot, color, energy, size=None):
    ld = bpy.data.lights.new(name, ltype)
    ld.color = color; ld.energy = energy
    if size and ltype == 'AREA':
        ld.size = size
    lo = bpy.data.objects.new(name, ld)
    lo.location = loc; lo.rotation_euler = rot
    sc.collection.objects.link(lo)

span = max(dims)
add_light("key", 'AREA', (center.x - span, center.y + span * 0.4, maxs.z + span * 1.5),
          (math.radians(35), math.radians(-30), 0), (0.75, 0.92, 1.0), 900 * span, size=span * 2)
add_light("rim", 'SUN', (center.x + span, center.y - span, maxs.z + span),
          (math.radians(55), math.radians(35), 0), (0.15, 0.85, 0.8), 2.2)
world = bpy.data.worlds.new("w"); sc.world = world
world.use_nodes = True
bgn = world.node_tree.nodes["Background"]
bgn.inputs[0].default_value = (0.01, 0.03, 0.06, 1.0)
bgn.inputs[1].default_value = 0.6

# render settings: Cycles CPU, low samples, transparent film
sc.render.engine = 'CYCLES'
sc.cycles.samples = 48
sc.cycles.use_denoising = False
sc.render.film_transparent = True
sc.render.resolution_x = RES; sc.render.resolution_y = RES
sc.render.image_settings.file_format = 'PNG'
sc.render.image_settings.color_mode = 'RGBA'

for i in range(N_FRAMES):
    fr = f0 + (f1 - f0) * i / max(1, N_FRAMES) if f1 > f0 else f0
    sc.frame_set(int(fr))
    sc.render.filepath = os.path.join(OUTDIR, f"whale_{i:02d}.png")
    bpy.ops.render.render(write_still=True)
    print("rendered", sc.render.filepath)
print("DONE")
