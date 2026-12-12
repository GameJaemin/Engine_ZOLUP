#include "common/registers_edit.hlsli"
#include "common/depth.hlsli"
#include "common/viewport.hlsli"

cbuffer DoFCB : ACTION_DATA_CB
{
    float act_MaxBlur;
    float act_FocusDistance;
    float act_FocusRange;
    float act_NearRange;
    float act_FarRange;
};

struct PSInput
{
    float4 Pos : SV_POSITION;
    float2 UV : TEXCOORD0;
};


static const int   DOF_TAP_COUNT = 48;
static const float DOF_GOLDEN_ANGLE = 2.39996323f;


float InterleavedGradientNoise(float2 pixel)
{
    return frac(52.9829189f * frac(dot(pixel, float2(0.06711056f, 0.00583715f))));
}

float BlurRadius(float viewZ)
{
    const float nearEdge = act_FocusDistance - act_FocusRange;
    const float farEdge = act_FocusDistance + act_FocusRange;

    const float nearBlur = saturate((nearEdge - viewZ) / max(act_NearRange, 1e-6f)) * step(1e-6f, act_NearRange);
    const float farBlur = saturate((viewZ - farEdge) / max(act_FarRange, 1e-6f)) * step(1e-6f, act_FarRange);

    return max(nearBlur, farBlur) * act_MaxBlur * g_LayerViewport.w;
}

float4 PSMain(PSInput input) : SV_TARGET
{
    const float4 scene = g_SR0.Load(int3(input.Pos.xy, 0));

    if (act_MaxBlur <= 0.0f)
        return scene;

    float2 texSize;
    g_SR0.GetDimensions(texSize.x, texSize.y);

    const float centerZ = ViewDepth(g_SR8.Load(int3(input.Pos.xy, 0)).r);
    const float centerRadius = BlurRadius(centerZ);

    const float maxRadius = act_MaxBlur * g_LayerViewport.w;

    const float rotate = InterleavedGradientNoise(input.Pos.xy) * 6.2831853f;

    float3 color = scene.rgb;
    float total = 1.0f;

    for (int i = 0; i < DOF_TAP_COUNT; i++)
    {
        const float tapDist = maxRadius * sqrt((i + 0.5f) / DOF_TAP_COUNT);
        const float angle = i * DOF_GOLDEN_ANGLE + rotate;

        const float2 tapPixel = input.Pos.xy + float2(cos(angle), sin(angle)) * tapDist;
        const float2 tapUV = ClampToViewport(tapPixel / texSize, texSize, 0.5f);

        const float3 tapColor = g_SR0.SampleLevel(g_SamplerLinearClamp, tapUV, 0).rgb;
        const float tapZ = ViewDepth(g_SR8.SampleLevel(g_SamplerPointClamp, tapUV, 0).r);

        float tapRadius = BlurRadius(tapZ);

        if (tapZ > centerZ)
            tapRadius = min(tapRadius, centerRadius * 2.0f);

        const float reach = smoothstep(tapDist - 0.5f, tapDist + 0.5f, tapRadius);

        color += lerp(color / total, tapColor, reach);
        total += 1.0f;
    }

    return float4(color / total, scene.a);
}
