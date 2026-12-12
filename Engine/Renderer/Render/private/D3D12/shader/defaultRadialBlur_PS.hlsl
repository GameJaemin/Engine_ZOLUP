#include "common/registers_edit.hlsli"
#include "common/viewport.hlsli"

cbuffer RadialBlurCB : ACTION_DATA_CB
{
    float act_Zoom;
    float act_Spin;
    float act_ClearRadius;
    float act_ClearFade;
    float act_CenterX;
    float act_CenterY;
};

struct PSInput
{
    float4 Pos : SV_POSITION;
    float2 UV : TEXCOORD0;
};


static const int RADIAL_TAPS = 24;


float InterleavedGradientNoise(float2 pixel)
{
    return frac(52.9829189f * frac(dot(pixel, float2(0.06711056f, 0.00583715f))));
}

float2 RadialTexUV(float2 p, float2 center, float2 texSize)
{
    const float2 viewportUV = (p + center) * 0.5f + 0.5f;

    return ClampToViewport(ViewportToTexUV(viewportUV, texSize), texSize, 0.5f);
}

float4 PSMain(PSInput input) : SV_TARGET
{
    float2 texSize;
    g_SR0.GetDimensions(texSize.x, texSize.y);

    const float4 scene = g_SR0.SampleLevel(g_SamplerLinearClamp, input.Pos.xy / texSize, 0);

    const float2 center = float2(act_CenterX, act_CenterY);
    const float2 p = ViewportUV(input.Pos.xy) * 2.0f - 1.0f - center;

    const float aspect = g_LayerViewport.z / g_LayerViewport.w;
    const float2 q = p * float2(aspect, 1.0f);
    const float r = sqrt(dot(q, q) / (aspect * aspect + 1.0f));

    float amount = step(act_ClearRadius, r);

    if (act_ClearFade > 0.0f)
        amount = smoothstep(act_ClearRadius, act_ClearRadius + act_ClearFade, r);

    const float zoom = act_Zoom * amount;
    const float spin = act_Spin * amount;

    if (abs(zoom) + abs(spin) <= 0.0f)
        return scene;

    const float jitter = InterleavedGradientNoise(input.Pos.xy);

    float3 color = 0.0f;

    for (int i = 0; i < RADIAL_TAPS; i++)
    {
        const float t = (i + jitter) / RADIAL_TAPS - 0.5f;

        float s;
        float c;
        sincos(spin * t, s, c);

        const float2 tapQ = float2(q.x * c - q.y * s, q.x * s + q.y * c) * (1.0f + zoom * t);
        const float2 tapP = tapQ / float2(aspect, 1.0f);

        color += g_SR0.SampleLevel(g_SamplerLinearClamp, RadialTexUV(tapP, center, texSize), 0).rgb;
    }

    return float4(color / RADIAL_TAPS, scene.a);
}
