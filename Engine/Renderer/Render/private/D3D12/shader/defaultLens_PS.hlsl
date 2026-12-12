#include "common/registers_edit.hlsli"
#include "common/viewport.hlsli"

cbuffer LensCB : ACTION_DATA_CB
{
    float act_Distortion;
    float act_ChromaStrength;
    float act_ChromaEdge;
    float act_CenterX;
    float act_CenterY;
};

struct PSInput
{
    float4 Pos : SV_POSITION;
    float2 UV : TEXCOORD0;
};


static const int LENS_CHROMA_TAPS = 8;


float2 LensTexUV(float2 p, float2 center, float2 texSize)
{
    const float2 viewportUV = (p + center) * 0.5f + 0.5f;

    return ClampToViewport(ViewportToTexUV(viewportUV, texSize), texSize, 0.5f);
}

float3 SpectrumWeight(float t)
{
    return saturate(1.0f - abs(t * 2.0f - float3(2.0f, 1.0f, 0.0f)));
}

float4 PSMain(PSInput input) : SV_TARGET
{
    float2 texSize;
    g_SR0.GetDimensions(texSize.x, texSize.y);

    const float2 center = float2(act_CenterX, act_CenterY);
    const float2 p = ViewportUV(input.Pos.xy) * 2.0f - 1.0f - center;

    const float aspect = g_LayerViewport.z / g_LayerViewport.w;
    const float2 q = p * float2(aspect, 1.0f);
    const float r2 = dot(q, q) / (aspect * aspect + 1.0f);

    const float k = max(act_Distortion, -0.3f);
    const float2 lensP = p * (1.0f + k * r2) / (1.0f + max(k, 0.0f));

    if (act_ChromaStrength <= 0.0f)
        return g_SR0.SampleLevel(g_SamplerLinearClamp, LensTexUV(lensP, center, texSize), 0);

    const float spread = act_ChromaStrength * lerp(1.0f, r2, saturate(act_ChromaEdge));

    float3 color = 0.0f;
    float3 weightSum = 0.0f;

    for (int i = 0; i < LENS_CHROMA_TAPS; i++)
    {
        const float t = (i + 0.5f) / LENS_CHROMA_TAPS;
        const float3 weight = SpectrumWeight(t);

        const float2 tapP = lensP * (1.0f + spread * (t * 2.0f - 1.0f));

        color += g_SR0.SampleLevel(g_SamplerLinearClamp, LensTexUV(tapP, center, texSize), 0).rgb * weight;
        weightSum += weight;
    }

    const float alpha = g_SR0.SampleLevel(g_SamplerLinearClamp, LensTexUV(lensP, center, texSize), 0).a;

    return float4(color / weightSum, alpha);
}
