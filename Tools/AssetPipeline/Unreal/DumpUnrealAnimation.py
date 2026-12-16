# Dumps Unreal animation clips (AnimSequence) to JSON. Runs inside the Unreal editor
# (UE 5.8, PythonScriptPlugin). Reads the clips only; saves nothing.
#
#   Output Log (Python): py "<this file>" <output.json> <clip asset path> [<clip asset path> ...]
#   UnrealEditor-Cmd.exe <Project>.uproject -run=pythonscript
#     -script="<this file> <output.json> <clip asset path> ..."
#     -EnablePlugins=PythonScriptPlugin -unattended -nullrhi -nosplash
#
# Each clip: its asset path and name, length, frame count, the sample times, the
# bone names (Unreal's lowercase track names) and, for every sample, each bone's
# parent-relative pose in Unreal space and cm: [tx, ty, tz, qx, qy, qz, qw, sx, sy, sz].
# Samples are taken at the clip's own frames (length / frame count), root motion
# is not extracted. ImportUnrealAnimation.py turns the dump into an engine file.
import json
import os
import sys

import unreal

if len(sys.argv) < 3:
    raise SystemExit("usage: DumpUnrealAnimation.py <output.json> <clip asset path> [<clip asset path> ...]")
output = sys.argv[1]
clip_paths = sys.argv[2:]


def pose_row(pose):
    t, r, s = pose.translation, pose.rotation, pose.scale3d
    return [round(t.x, 5), round(t.y, 5), round(t.z, 5),
            round(r.x, 7), round(r.y, 7), round(r.z, 7), round(r.w, 7),
            round(s.x, 6), round(s.y, 6), round(s.z, 6)]


clips = []
for path in clip_paths:
    clip = unreal.load_asset(path)
    if not isinstance(clip, unreal.AnimSequence):
        raise SystemExit("not an AnimSequence: " + path)
    length = clip.get_play_length()
    frame_count = unreal.AnimationLibrary.get_num_frames(clip)
    if frame_count <= 0 or length <= 0.0:
        raise SystemExit("clip has no frames: " + path)
    bones = [str(b) for b in unreal.AnimationLibrary.get_animation_track_names(clip)]
    times = [min(length, length * i / frame_count) for i in range(frame_count + 1)]
    frames = [[pose_row(p) for p in unreal.AnimationLibrary.get_bone_poses_for_time(clip, bones, t, False)] for t in times]
    clips.append({"asset": path, "name": clip.get_name(), "length": length, "frameCount": frame_count,
                  "times": [round(t, 6) for t in times], "bones": bones, "frames": frames})

folder = os.path.dirname(os.path.abspath(output))
if not os.path.isdir(folder):
    os.makedirs(folder)
with open(output, "w", encoding="utf-8") as f:
    json.dump({"clips": clips}, f)
unreal.log("DumpUnrealAnimation: %d clips -> %s" % (len(clips), output))
