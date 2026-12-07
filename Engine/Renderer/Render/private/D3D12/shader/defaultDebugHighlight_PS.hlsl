#include "common/registers_edit.hlsli"
#include "common/viewport.hlsli"

cbuffer DebugHighlightCB : ACTION_DATA_CB
{
    float act_Width;
    float act_Strength;
    float act_Fill;
};

struct PSInput
{
    float4 Pos : SV_POSITION;
    float2 UV : TEXCOORD0;
};


static const int   HIGHLIGHT_RING_COUNT = 4;
static const int   HIGHLIGHT_DIR_COUNT = 8;
static const float HIGHLIGHT_TWO_PI = 6.2831853f;


float4 PSMain(PSInput input) : SV_TARGET
{
    float2 maskSize;
    g_SR7.GetDimensions(maskSize.x, maskSize.y);

    const float2 texel = 1.0f / maskSize;
    const float2 uv = input.Pos.xy * texel;

    const float4 center = g_SR7.SampleLevel(g_SamplerPointClamp, uv, 0);

    if (center.a > 0.5f)
        return float4(center.rgb, saturate(act_Fill));

    float3 color = float3(0.0f, 0.0f, 0.0f);
    float amount = 0.0f;

    [unroll]
    for (int ring = 1; ring <= HIGHLIGHT_RING_COUNT; ring++)
    {
        const float radius = act_Width * ring / HIGHLIGHT_RING_COUNT;
        const float ringAmount = 1.0f - (float)(ring - 1) / HIGHLIGHT_RING_COUNT;

        [unroll]
        for (int dir = 0; dir < HIGHLIGHT_DIR_COUNT; dir++)
        {
            const float angle = (dir + 0.5f * (ring & 1)) * HIGHLIGHT_TWO_PI / HIGHLIGHT_DIR_COUNT;
            const float2 tapUV = ClampToViewport(uv + float2(cos(angle), sin(angle)) * radius * texel, maskSize, 0.5f);

            const float4 tap = g_SR7.SampleLevel(g_SamplerPointClamp, tapUV, 0);

            if (tap.a > 0.5f && ringAmount > amount)
            {
                amount = ringAmount;
                color = tap.rgb;
            }
        }
    }

    return float4(color, amount * saturate(act_Strength));
}
