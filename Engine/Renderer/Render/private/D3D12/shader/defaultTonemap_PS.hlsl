#include "common/registers_edit.hlsli"

cbuffer TonemapCB : ACTION_DATA_CB
{
    float act_ExposureEV;
    float act_Mode;
    float act_GainR;
    float act_GainG;
    float act_GainB;
    float act_Contrast;
    float act_Saturation;
    float act_Gamma;
    float act_Vibrance;
    float act_ShadowR;
    float act_ShadowG;
    float act_ShadowB;
    float act_MidtoneR;
    float act_MidtoneG;
    float act_MidtoneB;
    float act_HighlightR;
    float act_HighlightG;
    float act_HighlightB;
};

struct PSInput
{
    float4 Pos : SV_POSITION;
    float2 UV : TEXCOORD0;
};


static const float3 LUMA_WEIGHT = float3(0.2126f, 0.7152f, 0.0722f);
static const float MID_GRAY = 0.18f;


float3 ApplyExposure(float3 color)
{
    return color * exp2(act_ExposureEV);
}

float3 ApplyWhiteBalance(float3 color)
{
    return color * max(float3(act_GainR, act_GainG, act_GainB), 0.0f);
}

float3 ApplyContrast(float3 color)
{
    return MID_GRAY * pow(max(color, 0.0f) / MID_GRAY, max(act_Contrast, 0.0f));
}

float3 TonemapACES(float3 x)
{
    const float a = 2.51f;
    const float b = 0.03f;
    const float c = 2.43f;
    const float d = 0.59f;
    const float e = 0.14f;

    return saturate((x * (a * x + b)) / (x * (c * x + d) + e));
}

float3 TonemapReinhard(float3 x)
{
    return x / (1.0f + x);
}

float3 TonemapAgX(float3 x)
{
    x = x.r * float3(0.842479062253094f, 0.0423282422610123f, 0.0423756549057051f) +
        x.g * float3(0.0784335999999992f, 0.878468636469772f, 0.0784336f) +
        x.b * float3(0.0792237451477643f, 0.0791661274605434f, 0.879142973793104f);

    const float minEV = -12.47393f;
    const float maxEV = 4.026069f;

    x = saturate((log2(max(x, 1e-10f)) - minEV) / (maxEV - minEV));

    const float3 x2 = x * x;
    const float3 x4 = x2 * x2;

    x = 15.5f * x4 * x2 - 40.14f * x4 * x + 31.96f * x4 - 6.868f * x2 * x + 0.4298f * x2 + 0.1191f * x - 0.00232f;

    x = x.r * float3(1.19687900512017f, -0.0528968517574562f, -0.0529716355144438f) +
        x.g * float3(-0.0980208811401368f, 1.15190312990417f, -0.0980434501171241f) +
        x.b * float3(-0.0990297440797205f, -0.0989611768448433f, 1.15107367264116f);

    return pow(saturate(x), 2.2f);
}

float3 TonemapNeutral(float3 x)
{
    const float startCompression = 0.8f - 0.04f;
    const float desaturation = 0.15f;

    const float low = min(x.r, min(x.g, x.b));
    const float offset = low < 0.08f ? low - 6.25f * low * low : 0.04f;

    x -= offset;

    const float peak = max(x.r, max(x.g, x.b));

    if (peak < startCompression)
        return x;

    const float d = 1.0f - startCompression;
    const float newPeak = 1.0f - d * d / (peak + d - startCompression);

    x *= newPeak / peak;

    const float g = 1.0f - 1.0f / (desaturation * (peak - newPeak) + 1.0f);

    return lerp(x, newPeak.xxx, g);
}

float3 TonemapGT(float3 x)
{
    const float peak = 1.0f;
    const float slope = 1.0f;
    const float linStart = 0.22f;
    const float linLength = 0.4f;
    const float toe = 1.33f;
    const float pedestal = 0.0f;

    const float linSpan = (peak - linStart) * linLength / slope;
    const float shoulderStartX = linStart + linSpan;
    const float shoulderStartY = linStart + slope * linSpan;
    const float shoulderRate = -(slope * peak / (peak - shoulderStartY)) / peak;

    x = max(x, 0.0f);

    const float3 toeWeight = 1.0f - smoothstep(0.0f, linStart, x);
    const float3 shoulderWeight = step(shoulderStartX, x);
    const float3 linWeight = 1.0f - toeWeight - shoulderWeight;

    const float3 toeCurve = linStart * pow(x / linStart, toe) + pedestal;
    const float3 linCurve = linStart + slope * (x - linStart);
    const float3 shoulderCurve = peak - (peak - shoulderStartY) * exp(shoulderRate * (x - shoulderStartX));

    return toeCurve * toeWeight + linCurve * linWeight + shoulderCurve * shoulderWeight;
}

float3 ApplyCurve(float3 color)
{
    if (act_Mode < 0.5f)
        return TonemapACES(color);
    if (act_Mode < 1.5f)
        return TonemapReinhard(color);
    if (act_Mode < 2.5f)
        return saturate(color);
    if (act_Mode < 3.5f)
        return TonemapAgX(color);

    if (act_Mode < 4.5f)
        return saturate(TonemapNeutral(color));

    return saturate(TonemapGT(color));
}

float3 ApplyTonalColor(float3 color)
{
    const float3 shadow = float3(act_ShadowR, act_ShadowG, act_ShadowB);
    const float3 midtone = float3(act_MidtoneR, act_MidtoneG, act_MidtoneB);
    const float3 highlight = float3(act_HighlightR, act_HighlightG, act_HighlightB);

    color = (color + shadow * (1.0f - color)) * max(highlight, 0.0f);

    return pow(saturate(color), 1.0f / max(midtone, 0.01f));
}

float3 ApplyGrade(float3 color)
{
    const float luma = dot(color, LUMA_WEIGHT);
    const float vivid = max(color.r, max(color.g, color.b)) - min(color.r, min(color.g, color.b));
    const float amount = max(act_Saturation, 0.0f) * (1.0f + act_Vibrance * (1.0f - vivid));

    color = saturate(lerp(luma.xxx, color, max(amount, 0.0f)));

    return pow(color, 1.0f / max(act_Gamma, 0.01f));
}

float4 PSMain(PSInput input) : SV_TARGET
{
    const float4 scene = g_SR0.Load(int3(input.Pos.xy, 0));

    float3 color = scene.rgb;

    color = ApplyExposure(color);
    color = ApplyWhiteBalance(color);
    color = ApplyContrast(color);
    color = ApplyCurve(color);
    color = ApplyTonalColor(color);
    color = ApplyGrade(color);

    return float4(color, scene.a);
}
