Texture2D<float> sceneDepth : register(t8, space0);

float3 CompositeOccludedSoundRing(float3 scene, float2 uv, int2 pixel)
{
    if (ringStyle < 0.5f) return scene;
    uint width, height;
    sceneColor.GetDimensions(width, height);
    const float aspect = float(width) / max(float(height), 1.0f);
    // Ray parameter is camera-space Z; the axes are orthonormal world vectors.
    const float3 ray = ringForward.xyz
        + ringRightNear.xyz * ((uv.x * 2 - 1) * aspect * ringCameraTan.w)
        + ringUpFar.xyz * ((1 - uv.y * 2) * ringCameraTan.w);
    if (abs(ray.y) < 0.00001f) return scene;
    const float ringZ = (ringCenterRadius.y - ringCameraTan.y) / ray.y;
    if (ringZ <= ringRightNear.w || ringZ >= ringUpFar.w) return scene;
    const float2 ringPoint = (ringCameraTan.xyz + ray * ringZ).xz - ringCenterRadius.xz;
    const float distance = length(ringPoint);
    const float inward = ringCenterRadius.w - distance;
    const float bandWidth = min(12.0f, ringCenterRadius.w * 0.8f);
    const float aa = max(0.5f, fwidth(distance));
    // Hardware depth is 0 at near, 1 at far (the game's normal LH projection).
    const float depth = sceneDepth.Load(int3(pixel, 0));
    const float nearZ = ringRightNear.w, farZ = ringUpFar.w;
    const float surfaceZ = nearZ * farZ / max(farZ - depth * (farZ - nearZ), 0.0001f);
    const float occlusion = smoothstep(2.0f, 12.0f, ringZ - surfaceZ);
    const float arc = atan2(ringPoint.y, ringPoint.x) * max(ringCenterRadius.w - bandWidth * .5f, 1.0f);
    // Fit an integer number of segments so the atan2 seam never breaks a dash.
    const float circumference = 6.28318530718f * max(ringCenterRadius.w - bandWidth * .5f, 1.0f);
    const float count = max(8.0f, round(circumference / 22.0f));
    const float spacing = circumference / count;
    const float along = abs(frac(arc / spacing + .5f) - .5f) * spacing;
    const float arcAA = max(.5f, fwidth(arc));
    float mask;
    if (ringStyle < 1.5f) {
        const float edge = smoothstep(0, aa, inward) * (1 - smoothstep(5 - aa, 5 + aa, inward));
        mask = edge * (1 - smoothstep(spacing * .28f - arcAA, spacing * .28f + arcAA, along));
    } else if (ringStyle < 2.5f) {
        const float d = (inward - bandWidth * .5f) / max(1.7f, aa);
        mask = exp(-d * d * .5f) * .75f;
    } else {
        const float d = length(float2(along, inward - bandWidth * .5f));
        mask = 1 - smoothstep(2.4f - aa, 2.4f + aa, d);
    }
    // Keep every style inside the original ring; never enlarge the sound radius.
    mask *= smoothstep(-aa, aa, inward) * (1 - smoothstep(bandWidth - aa, bandWidth + aa, inward));
    const float alpha = saturate(mask * occlusion * ringColorOpacity.w);
    return lerp(scene, ringColorOpacity.rgb, alpha);
}
