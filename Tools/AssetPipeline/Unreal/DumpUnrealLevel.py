# Dumps one Unreal level to JSON for ImportUnrealMaps.py. Runs inside the Unreal
# editor (UE 5.8, PythonScriptPlugin). Reads the level only; saves nothing.
#
#   UnrealEditor-Cmd.exe <Project>.uproject -run=pythonscript
#     -script="<this file> /Game/Horror/Maps/L_1F_Exhibition <output.json>"
#     -EnablePlugins=PythonScriptPlugin -unattended -nullrhi -nosplash
#
# Each actor: label, class, folder, tags, transform, world bounds, the actor's
# own non-default properties (from the T3D text export) and its scene
# components. Static mesh components also carry the mesh's local bounding box,
# so the importer can rebuild rotated boxes exactly.
import json
import os
import re
import sys
import tempfile

import unreal

level = sys.argv[1] if len(sys.argv) > 1 else "/Game/Horror/Maps/L_1F_Exhibition"
output = sys.argv[2] if len(sys.argv) > 2 else os.path.join(os.path.dirname(__file__), "Data", level.split("/")[-1] + ".json")


def vec(v):
    return [round(v.x, 3), round(v.y, 3), round(v.z, 3)]


def quat(q):
    return [round(q.x, 6), round(q.y, 6), round(q.z, 6), round(q.w, 6)]


def actor_properties(t3d_path):
    """Actor-level `Name=Value` lines of the T3D export, by actor object name."""
    with open(t3d_path, "rb") as f:
        raw = f.read()
    text = raw.decode("utf-16") if raw[:2] in (b"\xff\xfe", b"\xfe\xff") else raw.decode("utf-8", "replace")
    result = {}
    for name, body in re.findall(r"\n\s*Begin Actor Class=\S+ Name=(\S+)[^\n]*\n(.*?)\n\s*End Actor", text, re.S):
        depth, props = 0, {}
        for line in body.split("\n"):
            s = line.strip()
            if s.startswith("Begin Object"):
                depth += 1
            elif s.startswith("End Object"):
                depth -= 1
            elif depth == 0 and "=" in s:
                key, value = s.split("=", 1)
                if key in ("ActorLabel", "FolderPath", "RootComponent") or key.startswith("Tags("):
                    continue
                props[key] = value
        result[name] = props
    return result


unreal.log("UnrealDump loading " + level)
world = unreal.EditorLoadingAndSavingUtils.load_map(level)
actors = unreal.get_editor_subsystem(unreal.EditorActorSubsystem).get_all_level_actors()

t3d = os.path.join(tempfile.gettempdir(), "UnrealDump_" + level.split("/")[-1] + ".t3d")
task = unreal.AssetExportTask()
task.object = world
task.filename = t3d
task.automated = True
task.prompt = False
task.replace_identical = True
task.exporter = unreal.LevelExporterT3D()
properties = actor_properties(t3d) if unreal.Exporter.run_asset_export_task(task) else {}
task = None

rows = []
for a in actors:
    origin, extent = a.get_actor_bounds(False)
    t = a.get_actor_transform()
    row = {
        "label": a.get_actor_label(),
        "name": a.get_name(),
        "class": a.get_class().get_name(),
        "folder": str(a.get_folder_path()),
        "tags": [str(x) for x in a.tags],
        "location": vec(t.translation),
        "rotation": quat(t.rotation),
        "scale": vec(t.scale3d),
        "boundsCenter": vec(origin),
        "boundsExtent": vec(extent),
        "properties": properties.get(a.get_name(), {}),
        "components": [],
    }
    for c in a.get_components_by_class(unreal.SceneComponent):
        ct = c.get_world_transform()
        item = {
            "name": c.get_name(),
            "class": c.get_class().get_name(),
            "location": vec(ct.translation),
            "rotation": quat(ct.rotation),
            "scale": vec(ct.scale3d),
            "visible": bool(c.is_visible()),
        }
        if isinstance(c, unreal.PrimitiveComponent):
            item["collision"] = str(c.get_collision_enabled()).split(".")[-1]
        if isinstance(c, unreal.StaticMeshComponent) and c.static_mesh:
            box = c.static_mesh.get_bounding_box()
            item["mesh"] = c.static_mesh.get_path_name()
            item["meshMin"] = vec(box.min)
            item["meshMax"] = vec(box.max)
            item["materials"] = [m.get_path_name() if m else None for m in c.get_materials()]
        if isinstance(c, unreal.BoxComponent):
            item["boxExtent"] = vec(c.box_extent)
        if isinstance(c, unreal.LightComponent):
            col = c.light_color
            item["intensity"] = c.intensity
            item["color"] = [col.r, col.g, col.b]
            if isinstance(c, unreal.PointLightComponent):
                item["attenuationRadius"] = c.attenuation_radius
        row["components"].append(item)
    rows.append(row)

os.makedirs(os.path.dirname(output), exist_ok=True)
with open(output, "w", encoding="utf-8") as f:
    json.dump({"level": level, "actors": rows}, f, ensure_ascii=False, indent=1)
unreal.log("UnrealDump done %s actors=%d -> %s" % (level, len(rows), output))
