"""Inspect actual ImGui draw-list captures from --level-scenario-guide-test.
CPU layout preview, not a GPU screenshot or an FPS measurement.
"""
import json
import sys
from pathlib import Path
import numpy as np
from PIL import Image

ROOT = Path(__file__).resolve().parents[4]
OUT = ROOT / 'Intermediate'
ASSETS = ROOT / 'Game/Content/BabyDoll/LevelDesign/Presentation'
textures = {}

def texture(name):
    if name not in textures:
        if name.startswith('font_'):
            w, h, channels = map(int, (OUT / (name + '.txt')).read_text().split())
            raw = np.frombuffer((OUT / (name + '.raw')).read_bytes(), dtype=np.uint8)
            tex = np.full((h, w, 4), 255, dtype=np.uint8)
            if channels == 1: tex[:, :, 3] = raw.reshape(h, w)
            else: tex = raw.reshape(h, w, 4)
        else: tex = np.array(Image.open(ASSETS / (name + '.png')).convert('RGBA'))
        textures[name] = tex.astype(np.float32) / 255
    return textures[name]

for name in sys.argv[1:] or ['PlayGuideMenu', 'PlayGuideHud', 'B1GuideSecurity', 'B1GuideGenerator', 'B1GuideWiring', 'B1GuideNextAction', 'B1GuideSecurityReady', 'TriggerAuthoring_Info', 'HidingAuthoring_Info', 'HidingAuthoring_Blocked']:
    if not (OUT / (name + '.json')).exists(): continue
    canvas = np.empty((720, 1280, 4), dtype=np.float32)
    canvas[:] = [.075, .11, .14, 1]
    for layer in json.loads((OUT / (name + '.json')).read_text()):
        vertices = np.array(layer['vertices'])
        indices = np.array(layer['indices'])
        for cmd in layer['commands']:
            tex = texture(cmd['texture']); th, tw = tex.shape[:2]
            clip = cmd['clip']
            for i in range(cmd['offset'], cmd['offset'] + cmd['count'], 3):
                v = vertices[indices[i:i+3] + cmd['base']]
                lo = np.maximum(np.floor(v[:, :2].min(axis=0)), [max(0, clip[0]), max(0, clip[1])]).astype(int)
                hi = np.minimum(np.ceil(v[:, :2].max(axis=0)), [min(1280, clip[2]), min(720, clip[3])]).astype(int)
                if np.any(hi <= lo): continue
                p = v[:, :2]; den = np.cross(p[1]-p[0], p[2]-p[0])
                if abs(den) < .001: continue
                yy, xx = np.mgrid[lo[1]:hi[1], lo[0]:hi[0]]
                dx, dy = xx + .5 - p[0,0], yy + .5 - p[0,1]
                b = (dx*(p[2,1]-p[0,1])-dy*(p[2,0]-p[0,0]))/den
                c = ((p[1,0]-p[0,0])*dy-(p[1,1]-p[0,1])*dx)/den
                a = 1-b-c
                mask = (a >= 0) & (b >= 0) & (c >= 0)
                if not mask.any(): continue
                weights = np.stack([a[mask], b[mask], c[mask]], axis=1)
                uv = weights @ v[:,2:4]
                sx, sy = uv[:,0]*tw-.5, uv[:,1]*th-.5
                ix, iy = np.floor(sx).astype(int), np.floor(sy).astype(int)
                fx, fy = (sx-ix)[:,None], (sy-iy)[:,None]
                sample = lambda x,y: tex[np.clip(y,0,th-1),np.clip(x,0,tw-1)]
                color = (sample(ix,iy)*(1-fx)+sample(ix+1,iy)*fx)*(1-fy)+(sample(ix,iy+1)*(1-fx)+sample(ix+1,iy+1)*fx)*fy
                packed = v[:,4].astype(np.uint32)
                vc = np.stack([(packed >> (8*k)) & 255 for k in range(4)],axis=1)/255
                color *= weights @ vc
                target = canvas[yy[mask],xx[mask]]
                alpha = color[:,3:4]
                target[:,:3] = color[:,:3]*alpha+target[:,:3]*(1-alpha)
                canvas[yy[mask],xx[mask]] = target
    Image.fromarray(np.uint8(np.clip(canvas,0,1)*255)).save(OUT / (name + '.png'))
    print(OUT / (name + '.png'))
