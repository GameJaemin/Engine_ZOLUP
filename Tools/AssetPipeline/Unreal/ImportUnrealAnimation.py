# Builds an animation-only glTF file from an Unreal clip dump made by
# DumpUnrealAnimation.py. Reads only the dump, the settings and the skeleton
# model; writes only the output .gltf and its .bin.
#
#   python Tools/AssetPipeline/Unreal/ImportUnrealAnimation.py <dump.json> <settings.json>
#
# The output has the skeleton model's nodes (names, hierarchy, rest values)
# without meshes and skins, and one animation per clip. The engine binds its
# tracks to a model by node name, so the clips play on the skeleton model.
#
# Rules:
# - Unreal bone names are the node names in lowercase with "." as "_". Every
#   dumped bone must match exactly one node, or the conversion stops.
# - Unreal parent-relative values (cm, Unreal axes) become glTF values:
#   translation (x, z, y) / 100, rotation (-x, -z, -y, w), scale (x, z, y).
#   Each bone gets translation, rotation and scale channels (LINEAR) on the
#   clip's sample times. Rotations keep the sign nearest the previous key.
# - Check clips are converted the same way and compared with the skeleton
#   model's clip of the given name at the same times. If any bone differs by
#   more than the tolerance, nothing is written. Check clips are not written.
#
# Settings:
#   "skeletonModel": repo path of the glTF whose nodes the clips animate.
#   "output":        repo path of the .gltf to write; the .bin gets the same name.
#   "clips":         {Unreal clip name: engine clip name} to write.
#   "check":         {Unreal clip name: clip name in the skeleton model} to compare.
import json
import math
import os
import struct
import sys

ROOT = os.path.abspath(os.path.join(os.path.dirname(__file__), "..", "..", ".."))
FLOAT = 5126
# Largest differences a check clip may have: cm, degrees, scale factor.
TOLERANCE_CM = 0.01
TOLERANCE_DEGREES = 0.01
TOLERANCE_SCALE = 0.0001


class ConvertError(Exception):
    pass


def bone_key(node_name):
    """The name Unreal gives the bone imported from this glTF node."""
    return node_name.lower().replace(".", "_")


def to_gltf(row):
    """glTF translation (m), rotation and scale from a dumped Unreal pose row."""
    tx, ty, tz, qx, qy, qz, qw, sx, sy, sz = row
    length = math.sqrt(qx * qx + qy * qy + qz * qz + qw * qw)
    return ([tx / 100.0, tz / 100.0, ty / 100.0],
            [-qx / length, -qz / length, -qy / length, qw / length],
            [sx, sz, sy])


class Model:
    """A glTF file read for its nodes and animations."""

    def __init__(self, relative):
        path = os.path.join(ROOT, relative)
        with open(path, encoding="utf-8") as f:
            self.gltf = json.load(f)
        buffers = self.gltf.get("buffers", [])
        if len(buffers) != 1 or "uri" not in buffers[0]:
            raise ConvertError("%s: expected one external buffer" % relative)
        with open(os.path.join(os.path.dirname(path), buffers[0]["uri"]), "rb") as f:
            self.data = f.read()
        self.relative = relative

    def accessor(self, index):
        """Float values of an accessor, one tuple per element."""
        accessor = self.gltf["accessors"][index]
        if accessor["componentType"] != FLOAT:
            raise ConvertError("%s: accessor %d is not float" % (self.relative, index))
        width = {"SCALAR": 1, "VEC3": 3, "VEC4": 4}[accessor["type"]]
        view = self.gltf["bufferViews"][accessor["bufferView"]]
        if view.get("byteStride", width * 4) != width * 4:
            raise ConvertError("%s: accessor %d is interleaved" % (self.relative, index))
        start = view.get("byteOffset", 0) + accessor.get("byteOffset", 0)
        values = struct.unpack_from("<%df" % (accessor["count"] * width), self.data, start)
        return [values[i:i + width] for i in range(0, len(values), width)]

    def clip_sampler(self, clip_name):
        """{(node, path): (times, values)} of the named animation."""
        found = [a for a in self.gltf.get("animations", []) if a.get("name") == clip_name]
        if len(found) != 1:
            raise ConvertError("%s: clip %s not found once" % (self.relative, clip_name))
        animation = found[0]
        channels = {}
        for channel in animation["channels"]:
            sampler = animation["samplers"][channel["sampler"]]
            if sampler.get("interpolation", "LINEAR") != "LINEAR":
                raise ConvertError("%s: clip %s is not LINEAR" % (self.relative, clip_name))
            channels[(channel["target"]["node"], channel["target"]["path"])] = (
                [t[0] for t in self.accessor(sampler["input"])], self.accessor(sampler["output"]))
        return channels


def sample(times, values, t, is_rotation):
    """Linear sample of a channel at t (rotation by normalized lerp on the nearer sign)."""
    if t <= times[0]:
        return list(values[0])
    if t >= times[-1]:
        return list(values[-1])
    i = next(k for k in range(1, len(times)) if times[k] >= t)
    a, b = values[i - 1], values[i]
    f = (t - times[i - 1]) / (times[i] - times[i - 1])
    if is_rotation and sum(x * y for x, y in zip(a, b)) < 0.0:
        b = [-x for x in b]
    v = [x + (y - x) * f for x, y in zip(a, b)]
    if is_rotation:
        length = math.sqrt(sum(x * x for x in v))
        v = [x / length for x in v]
    return v


def rotation_degrees(a, b):
    """Angle between two rotations. Uses atan2 of the relative rotation; acos of the dot is too coarse near 0."""
    ax, ay, az, aw = a
    bx, by, bz, bw = b
    # conjugate(a) * b
    x = aw * bx - ax * bw - ay * bz + az * by
    y = aw * by + ax * bz - ay * bw - az * bx
    z = aw * bz - ax * by + ay * bx - az * bw
    w = aw * bw + ax * bx + ay * by + az * bz
    return math.degrees(2.0 * math.atan2(math.sqrt(x * x + y * y + z * z), abs(w)))


class Converter:
    def __init__(self, dump, settings):
        for key in ("skeletonModel", "output", "clips"):
            if key not in settings:
                raise ConvertError("settings: %s is required" % key)
        self.model = Model(settings["skeletonModel"])
        self.settings = settings
        self.clips = {c["name"]: c for c in dump["clips"]}
        nodes = self.model.gltf["nodes"]
        self.node_by_bone = {}
        for index, node in enumerate(nodes):
            key = bone_key(node.get("name", ""))
            self.node_by_bone[key] = None if key in self.node_by_bone else index

    def clip(self, unreal_name):
        if unreal_name not in self.clips:
            raise ConvertError("clip %s is not in the dump" % unreal_name)
        clip = self.clips[unreal_name]
        nodes = []
        for bone in clip["bones"]:
            node = self.node_by_bone.get(bone)
            if node is None:
                raise ConvertError("%s: bone %s has no single matching node in %s" % (unreal_name, bone, self.model.relative))
            nodes.append(node)
        # Per bone: lists of translation, rotation and scale keys.
        tracks = [([], [], []) for _ in nodes]
        for frame in clip["frames"]:
            for track, row in zip(tracks, frame):
                translation, rotation, scale = to_gltf(row)
                if track[1] and sum(x * y for x, y in zip(track[1][-1], rotation)) < 0.0:
                    rotation = [-x for x in rotation]
                track[0].append(translation)
                track[1].append(rotation)
                track[2].append(scale)
        return clip["times"], nodes, tracks

    def check(self, unreal_name, model_clip):
        times, nodes, tracks = self.clip(unreal_name)
        reference = self.model.clip_sampler(model_clip)
        worst = [0.0, 0.0, 0.0]
        worst_node = [None, None, None]
        for node, track in zip(nodes, tracks):
            rest = self.model.gltf["nodes"][node]
            for k, path in enumerate(("translation", "rotation", "scale")):
                # A channel the model clip does not have keeps the node's rest value.
                default = rest.get(path, {"translation": [0.0, 0.0, 0.0], "rotation": [0.0, 0.0, 0.0, 1.0], "scale": [1.0, 1.0, 1.0]}[path])
                channel = reference.get((node, path))
                for i, t in enumerate(times):
                    expected = sample(channel[0], channel[1], t, path == "rotation") if channel else default
                    actual = track[k][i]
                    if path == "rotation":
                        error = rotation_degrees(expected, actual)
                    elif path == "translation":
                        error = max(abs(x - y) for x, y in zip(expected, actual)) * 100.0
                    else:
                        error = max(abs(x - y) for x, y in zip(expected, actual))
                    if error > worst[k]:
                        worst[k], worst_node[k] = error, self.model.gltf["nodes"][node]["name"]
        print("  check %s vs %s: translation %.5f cm (%s), rotation %.5f deg (%s), scale %.6f (%s)" % (
            unreal_name, model_clip, worst[0], worst_node[0], worst[1], worst_node[1], worst[2], worst_node[2]))
        return worst[0] <= TOLERANCE_CM and worst[1] <= TOLERANCE_DEGREES and worst[2] <= TOLERANCE_SCALE

    def build(self):
        """(gltf dict, bin bytes) of the output file."""
        source = self.model.gltf["nodes"]
        kept = [i for i, n in enumerate(source) if "mesh" not in n]
        new_index = {old: new for new, old in enumerate(kept)}
        nodes = []
        for old in kept:
            node = {k: v for k, v in source[old].items() if k not in ("mesh", "skin", "children")}
            children = [new_index[c] for c in source[old].get("children", []) if c in new_index]
            if children:
                node["children"] = children
            nodes.append(node)
        scenes = [{"name": s.get("name", "Scene"), "nodes": [new_index[n] for n in s["nodes"] if n in new_index]} for s in self.model.gltf["scenes"]]

        data = bytearray()
        views, accessors, animations = [], [], []

        def add(values, kind, with_bounds=False):
            flat = [x for v in values for x in (v if isinstance(v, (list, tuple)) else [v])]
            views.append({"buffer": 0, "byteOffset": len(data), "byteLength": len(flat) * 4})
            data.extend(struct.pack("<%df" % len(flat), *flat))
            accessor = {"bufferView": len(views) - 1, "componentType": FLOAT, "count": len(values), "type": kind}
            if with_bounds:
                accessor["min"], accessor["max"] = [min(values)], [max(values)]
            accessors.append(accessor)
            return len(accessors) - 1

        for unreal_name, engine_name in self.settings["clips"].items():
            times, bone_nodes, tracks = self.clip(unreal_name)
            time_accessor = add(times, "SCALAR", True)
            samplers, channels = [], []
            for node, track in zip(bone_nodes, tracks):
                for path, values, kind in (("translation", track[0], "VEC3"), ("rotation", track[1], "VEC4"), ("scale", track[2], "VEC3")):
                    samplers.append({"input": time_accessor, "output": add(values, kind), "interpolation": "LINEAR"})
                    channels.append({"sampler": len(samplers) - 1, "target": {"node": new_index[node], "path": path}})
            animations.append({"name": engine_name, "channels": channels, "samplers": samplers})

        bin_name = os.path.splitext(os.path.basename(self.settings["output"]))[0] + ".bin"
        gltf = {"asset": {"generator": "ImportUnrealAnimation.py", "version": "2.0"}, "scene": self.model.gltf.get("scene", 0),
                "scenes": scenes, "nodes": nodes, "animations": animations, "accessors": accessors,
                "bufferViews": views, "buffers": [{"byteLength": len(data), "uri": bin_name}]}
        return gltf, bytes(data)


def main():
    if len(sys.argv) != 3:
        print("usage: ImportUnrealAnimation.py <dump.json> <settings.json>")
        return 2
    with open(sys.argv[1], encoding="utf-8") as f:
        dump = json.load(f)
    with open(sys.argv[2], encoding="utf-8") as f:
        settings = json.load(f)
    try:
        converter = Converter(dump, settings)
        print("ImportUnrealAnimation -> %s" % settings["output"])
        passed = all([converter.check(u, m) for u, m in settings.get("check", {}).items()])
        if not passed:
            raise ConvertError("check clips differ from %s by more than the tolerance; nothing written" % settings["skeletonModel"])
        gltf, data = converter.build()
    except ConvertError as error:
        print("error: %s" % error)
        return 1

    output = os.path.join(ROOT, settings["output"])
    os.makedirs(os.path.dirname(output), exist_ok=True)
    with open(output, "w", encoding="utf-8", newline="\r\n") as f:
        json.dump(gltf, f, indent=2)
        f.write("\n")
    with open(os.path.join(os.path.dirname(output), gltf["buffers"][0]["uri"]), "wb") as f:
        f.write(data)
    for animation in gltf["animations"]:
        print("  clip %s: %d channels" % (animation["name"], len(animation["channels"])))
    print("  bin %d bytes" % len(data))
    return 0


if __name__ == "__main__":
    sys.exit(main())
