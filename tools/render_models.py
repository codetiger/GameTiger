"""Render the OBJ files of the logos as pixel art with Blender.

Usage: blender -b -P tools/render_models.py -- [--output folder] [model ...]
Or, without the app, with its module: python tools/render_models.py [...]
That needs the version of Python that fits: pip install --extra-index-url https://download.blender.org/pypi/ bpy

All models get the same camera, and one black outline of the same width around the whole shape. There are no
lamps: like in pixel art, each side of a cube has one flat tone, and nothing casts a shadow. Each picture is rendered at a
multiple of its size, and scaling it down makes the edges smooth.
"""
import argparse
import math
import sys
import tempfile
from pathlib import Path

import bpy
import numpy as np
from mathutils import Matrix, Vector

ROOT_DIR = Path(__file__).resolve().parent.parent
MODEL_DIR = ROOT_DIR / "assets" / "models"

YAW, PITCH = 30, 24 # Of the camera, in degrees
SCALE = 8 # Pixels rendered for each one of the picture
LINE_COLOR = np.array([8, 8, 16]) / 255

# Width, height and width of the outline, all in pixels. The menu shows the same icon in both sizes.
ICON = [(48, 48, 1), (96, 96, 2)]
SIZES = {"wordmark": [(236, 66, 2), (590, 165, 5)], "tiger": [(128, 128, 2), (256, 256, 4)]}
YAWS = {"wordmark": 12} # Turned less, to be easy to read

# How bright the sides of a cube are, from the color of the model
TOP, FRONT, SIDE = 1.1, .92, .6

def setUp():
    bpy.ops.wm.read_factory_settings(use_empty=True)
    scene = bpy.context.scene
    scene.render.engine = "CYCLES"
    scene.cycles.device = "CPU"
    scene.cycles.use_denoising = False
    scene.cycles.samples = 4 # Each pixel of the picture averages 64 rendered ones
    scene.cycles.max_bounces = 0
    scene.render.film_transparent = True
    scene.render.image_settings.file_format = "PNG"
    scene.render.image_settings.color_mode = "RGBA"
    scene.render.image_settings.color_depth = "16"
    scene.view_settings.view_transform = "Raw" # Keeps the values of the colors
    camera = bpy.data.objects.new("Camera", bpy.data.cameras.new("Camera"))
    camera.data.type = "ORTHO"
    scene.collection.objects.link(camera)
    scene.camera = camera
    return scene

def shade(material):
    """Replaces the material by one that gives each side its tone"""
    nodes, links = material.node_tree.nodes, material.node_tree.links
    color = next(node for node in nodes if node.type == "BSDF_PRINCIPLED").inputs["Base Color"].default_value[:3]
    nodes.clear()
    def mix(factor, a, b):
        node = nodes.new("ShaderNodeMix")
        node.data_type = "RGBA"
        links.new(factor, node.inputs[0])
        for socket, value in ((node.inputs[6], a), (node.inputs[7], b)):
            if isinstance(value, bpy.types.NodeSocket):
                links.new(value, socket)
            else:
                socket.default_value = (*value, 1)
        return node.outputs[2]
    # One of these is 1 and the others are 0, or -1 for sides that the camera does not see
    direction = nodes.new("ShaderNodeSeparateXYZ")
    links.new(nodes.new("ShaderNodeNewGeometry").outputs["True Normal"], direction.inputs[0])
    top, front, side = [[min(value * tone, 1) for value in color] for tone in (TOP, FRONT, SIDE)]
    result = mix(direction.outputs["X"], mix(direction.outputs["Z"], front, top), side)
    emission, output = nodes.new("ShaderNodeEmission"), nodes.new("ShaderNodeOutputMaterial")
    links.new(result, emission.inputs[0])
    links.new(emission.outputs[0], output.inputs[0])

def load(name):
    before = set(bpy.data.objects)
    bpy.ops.wm.obj_import(filepath=str(MODEL_DIR / (name + ".obj")))
    parts = [part for part in bpy.data.objects if part not in before]
    for material in {slot.material for part in parts for slot in part.material_slots}:
        shade(material)
    return parts

def aimCamera(scene, parts, yaw, width, height, margin):
    """Shows the whole model"""
    turn = Matrix.Rotation(math.radians(yaw), 3, "Z") @ Matrix.Rotation(math.radians(90 - PITCH), 3, "X")
    points = [turn.transposed() @ (part.matrix_world @ vertex.co) for part in parts for vertex in part.data.vertices]
    low, high = [[pick(point[i] for point in points) for i in range(3)] for pick in (min, max)]
    middle = Vector([(a + b) / 2 for a, b in zip(low, high)])
    perPixel = max((high[0] - low[0]) / (width - 2 * margin), (high[1] - low[1]) / (height - 2 * margin))
    camera = scene.camera
    camera.data.ortho_scale = perPixel * max(width, height)
    camera.data.clip_start, camera.data.clip_end = .1, 1000
    camera.matrix_world = Matrix.Translation(turn @ Vector((middle[0], middle[1], high[2] + 10))) @ turn.to_4x4()

def render(scene, path):
    """Returns the pixels, with the first row on top"""
    scene.render.filepath = path
    bpy.ops.render.render(write_still=True)
    image = bpy.data.images.load(path)
    image.colorspace_settings.name = "Non-Color"
    pixels = np.empty(len(image.pixels), np.float32)
    image.pixels.foreach_get(pixels)
    pixels = pixels.reshape(image.size[1], image.size[0], 4)[::-1].copy()
    bpy.data.images.remove(image)
    return pixels

def spread(mask, radius):
    """Makes the set pixels wider, in a circle"""
    height, width = mask.shape
    # The number of set pixels in a part of a row is the difference of two sums
    sums = np.cumsum(np.pad(mask, ((radius, radius), (radius + 1, radius))), 1, dtype=np.int32)
    result = np.zeros_like(mask)
    for y in range(-radius, radius + 1):
        x = math.isqrt(radius * radius - y * y)
        rows = sums[radius + y:radius + y + height]
        result |= rows[:, radius + x + 1:radius + x + 1 + width] > rows[:, radius - x:radius - x + width]
    return result

def draw(scene, folder, parts, yaw, width, height, line):
    aimCamera(scene, parts, yaw, width, height, line + .5)
    scene.render.resolution_x, scene.render.resolution_y = width * SCALE, height * SCALE
    color = render(scene, str(Path(folder) / "color.png"))
    solid = color[..., 3] > .5
    pixels = np.where(solid[..., None], color[..., :3], LINE_COLOR)
    alpha = spread(solid, line * SCALE).astype(float)[..., None]
    # Average with the transparency, so that the edges keep their color
    shape = (height, SCALE, width, SCALE, -1)
    cover = alpha.reshape(shape).mean((1, 3))
    pixels = (pixels * alpha).reshape(shape).mean((1, 3)) / np.maximum(cover, 1e-6)
    return (np.concatenate([pixels, cover], 2).clip(0, 1) * 255).round().astype(np.uint8)

def savePicture(pixels, path):
    """With Blender itself, as its Python has no Pillow"""
    height, width = pixels.shape[:2]
    image = bpy.data.images.new("picture", width, height, alpha=True)
    image.colorspace_settings.name = "Non-Color"
    image.alpha_mode = "STRAIGHT"
    image.pixels.foreach_set((pixels[::-1].astype(np.float32) / 255).ravel())
    image.filepath_raw, image.file_format = str(path), "PNG"
    image.save()
    bpy.data.images.remove(image)

def main():
    arguments = sys.argv[sys.argv.index("--") + 1:] if "--" in sys.argv else [] if bpy.app.binary_path else sys.argv[1:]
    parser = argparse.ArgumentParser(prog="render_models.py", description="Render the models of the logos")
    parser.add_argument("models", nargs="*", help="names of files in assets/models (default: all)")
    parser.add_argument("--output", type=Path, default=ROOT_DIR / "build" / "models")
    args = parser.parse_args(arguments)
    args.output.mkdir(parents=True, exist_ok=True)
    for name in args.models or sorted(path.stem for path in MODEL_DIR.glob("*.obj")):
        if not (MODEL_DIR / (name + ".obj")).exists():
            sys.exit("There is no model " + name)
        scene = setUp()
        parts = load(name)
        with tempfile.TemporaryDirectory() as folder:
            for i, size in enumerate(SIZES.get(name, ICON)):
                path = args.output / (name + ("-large" if i else "") + ".png")
                savePicture(draw(scene, folder, parts, YAWS.get(name, YAW), *size), path)
                print("Rendered", path)

if __name__ == "__main__":
    main()
