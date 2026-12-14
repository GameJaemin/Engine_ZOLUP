#include "common/registers_edit.hlsli"
#include "common/viewport.hlsli"

cbuffer GodrayCB : ACTION_DATA_CB
{
    float act_Intensity;
    float act_Length;
    float act_Decay;
    float act_Threshold;
    float act_SunSize;
    float act_SourceRadius;
};

struct PSInput
{
    float4 Pos : SV_POSITION;
    float2 UV : TEXCOORD0;
};


static const int GODRAY_TAP_COUNT = 32;


float InterleavedGradientNoise(float2 pixel)
{
    return frac(52.9829189f * frac(dot(pixel, float2(0.06711056f, 0.00583715f))));
}

float4 PSMain(PSInput input) : SV_TARGET
{
    const float4 scene = g_SR0.Load(int3(input.Pos.xy, 0));

    if (act_Intensity <= 0.0f)
        return scene;

    float2 texSize;
    g_SR0.GetDimensions(texSize.x, texSize.y);

    const float4 sunClip = mul(float4(-g_LDir, 0.0f), g_VP);

    if (sunClip.w <= 0.0f)
        return scene;

    const float2 sunUV = sunClip.xy / sunClip.w * float2(0.5f, -0.5f) + 0.5f;

    const float facing = smoothstep(0.0f, 0.3f, sunClip.w);

    const float2 uv = ViewportUV(input.Pos.xy);
    const float2 stepUV = (sunUV - uv) * saturate(act_Length) / GODRAY_TAP_COUNT;

    float2 tapUV = uv + stepUV * InterleavedGradientNoise(input.Pos.xy);

    const float aspect = g_LayerViewport.z / g_LayerViewport.w;

    float3 rays = 0.0f;
    float weight = 1.0f;

    for (int i = 0; i < GODRAY_TAP_COUNT; i++)
    {
        tapUV += stepUV;

        if (any(tapUV < 0.0f) || any(tapUV > 1.0f))
            break;

        const float2 texUV = ViewportToTexUV(tapUV, texSize);

        if (g_SR8.SampleLevel(g_SamplerPointClamp, texUV, 0).r >= 1.0f)
        {
            const float3 sky = g_SR0.SampleLevel(g_SamplerLinearClamp, texUV, 0).rgb;
            const float luma = dot(sky, float3(0.2126f, 0.7152f, 0.0722f));

            const float sunDist = length((tapUV - sunUV) * float2(aspect, 1.0f));

            float3 source = sky * saturate((luma - act_Threshold) / max(luma, 1e-4f));

            if (act_SourceRadius > 0.0f)
                source *= 1.0f - smoothstep(act_SourceRadius * 0.5f, act_SourceRadius, sunDist);

            source += g_LCol.rgb * (1.0f - smoothstep(0.0f, max(act_SunSize, 1e-4f), sunDist)) * step(1e-4f, act_SunSize);

            rays += source * weight;
        }

        weight *= saturate(act_Decay);
    }

    return float4(scene.rgb + rays / GODRAY_TAP_COUNT * act_Intensity * facing, scene.a);
}
