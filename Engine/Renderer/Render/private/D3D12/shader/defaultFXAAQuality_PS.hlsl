#include "common/registers_edit.hlsli"
#include "common/viewport.hlsli"

cbuffer FXAAQualityCB : ACTION_DATA_CB
{
    float act_EdgeThreshold;
    float act_SubPixel;
};

struct PSInput
{
    float4 Pos : SV_POSITION;
    float2 UV : TEXCOORD0;
};


static const float FXAA_EDGE_THRESHOLD = 0.125f;
static const float FXAA_EDGE_THRESHOLD_MIN = 0.0625f;

static const int FXAA_SEARCH_STEPS = 10;
static const float FXAA_SEARCH_STEP[FXAA_SEARCH_STEPS] = { 1.0f, 1.5f, 2.0f, 2.0f, 2.0f, 2.0f, 2.0f, 2.0f, 4.0f, 8.0f };


float Luma(float3 color)
{
    return sqrt(dot(saturate(color), float3(0.299f, 0.587f, 0.114f)));
}

float3 Tap(float2 uv, float2 texSize)
{
    return g_SR0.SampleLevel(g_SamplerLinearClamp, ClampToViewport(uv, texSize, 0.5f), 0).rgb;
}

float4 PSMain(PSInput input) : SV_TARGET
{
    float2 texSize;
    g_SR0.GetDimensions(texSize.x, texSize.y);

    const float2 texel = 1.0f / texSize;
    const float2 uv = input.Pos.xy * texel;

    const float4 center = g_SR0.SampleLevel(g_SamplerLinearClamp, uv, 0);

    if (act_EdgeThreshold <= 0.0f)
        return center;

    const float lumaM = Luma(center.rgb);
    const float lumaN = Luma(Tap(uv + float2( 0.0f, -1.0f) * texel, texSize));
    const float lumaS = Luma(Tap(uv + float2( 0.0f,  1.0f) * texel, texSize));
    const float lumaW = Luma(Tap(uv + float2(-1.0f,  0.0f) * texel, texSize));
    const float lumaE = Luma(Tap(uv + float2( 1.0f,  0.0f) * texel, texSize));

    const float lumaMin = min(lumaM, min(min(lumaN, lumaS), min(lumaW, lumaE)));
    const float lumaMax = max(lumaM, max(max(lumaN, lumaS), max(lumaW, lumaE)));
    const float range = lumaMax - lumaMin;

    if (range < max(FXAA_EDGE_THRESHOLD_MIN, lumaMax * FXAA_EDGE_THRESHOLD) * act_EdgeThreshold)
        return center;

    const float lumaNW = Luma(Tap(uv + float2(-1.0f, -1.0f) * texel, texSize));
    const float lumaNE = Luma(Tap(uv + float2( 1.0f, -1.0f) * texel, texSize));
    const float lumaSW = Luma(Tap(uv + float2(-1.0f,  1.0f) * texel, texSize));
    const float lumaSE = Luma(Tap(uv + float2( 1.0f,  1.0f) * texel, texSize));

    const float edgeHorz =
        abs(lumaNW + lumaSW - 2.0f * lumaW) +
        abs(lumaN + lumaS - 2.0f * lumaM) * 2.0f +
        abs(lumaNE + lumaSE - 2.0f * lumaE);
    const float edgeVert =
        abs(lumaNW + lumaNE - 2.0f * lumaN) +
        abs(lumaW + lumaE - 2.0f * lumaM) * 2.0f +
        abs(lumaSW + lumaSE - 2.0f * lumaS);

    const bool isHorz = edgeHorz >= edgeVert;

    const float lumaNeg = isHorz ? lumaN : lumaW;
    const float lumaPos = isHorz ? lumaS : lumaE;
    const float gradNeg = abs(lumaNeg - lumaM);
    const float gradPos = abs(lumaPos - lumaM);
    const bool isNeg = gradNeg >= gradPos;

    const float gradScaled = max(gradNeg, gradPos) * 0.25f;
    const float lumaEdge = 0.5f * (lumaM + (isNeg ? lumaNeg : lumaPos));
    const float sideStep = (isHorz ? texel.y : texel.x) * (isNeg ? -1.0f : 1.0f);

    const float2 along = isHorz ? float2(texel.x, 0.0f) : float2(0.0f, texel.y);
    const float2 edgeUV = uv + (isHorz ? float2(0.0f, sideStep * 0.5f) : float2(sideStep * 0.5f, 0.0f));

    float2 uvNeg = edgeUV;
    float2 uvPos = edgeUV;
    float endNeg = 0.0f;
    float endPos = 0.0f;
    bool doneNeg = false;
    bool donePos = false;

    for (int i = 0; i < FXAA_SEARCH_STEPS; ++i)
    {
        if (!doneNeg)
        {
            uvNeg -= along * FXAA_SEARCH_STEP[i];
            endNeg = Luma(Tap(uvNeg, texSize)) - lumaEdge;
            doneNeg = abs(endNeg) >= gradScaled;
        }

        if (!donePos)
        {
            uvPos += along * FXAA_SEARCH_STEP[i];
            endPos = Luma(Tap(uvPos, texSize)) - lumaEdge;
            donePos = abs(endPos) >= gradScaled;
        }

        if (doneNeg && donePos)
            break;
    }

    const float distNeg = isHorz ? (uv.x - uvNeg.x) : (uv.y - uvNeg.y);
    const float distPos = isHorz ? (uvPos.x - uv.x) : (uvPos.y - uv.y);
    const float distNear = min(distNeg, distPos);

    float offset = 0.5f - distNear / (distNeg + distPos);

    const float endNear = distNeg < distPos ? endNeg : endPos;

    if ((endNear < 0.0f) == (lumaM < lumaEdge))
        offset = 0.0f;

    const float lumaAround = ((lumaN + lumaS + lumaW + lumaE) * 2.0f + (lumaNW + lumaNE + lumaSW + lumaSE)) / 12.0f;
    const float subPixel = smoothstep(0.0f, 1.0f, saturate(abs(lumaAround - lumaM) / range));

    offset = max(offset, subPixel * subPixel * saturate(act_SubPixel));

    const float2 finalUV = uv + (isHorz ? float2(0.0f, offset * sideStep) : float2(offset * sideStep, 0.0f));

    return float4(Tap(finalUV, texSize), center.a);
}
