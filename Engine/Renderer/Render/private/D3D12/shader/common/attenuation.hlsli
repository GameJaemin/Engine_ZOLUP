#ifndef ATTENUATION_HLSLI
#define ATTENUATION_HLSLI

#include "registers_common.hlsli"

float LocalLightAtten(Light light, float3 P, out float3 L, out float3 toLight)
{
    const uint type = light.l_Type & 0xFF;
    const uint falloffType = (light.l_Type >> 8) & 0xFF;

    L = 0.0f.xxx;
    toLight = 0.0f.xxx;

    if (type == 0)
        return 0.0f;

    if (type == 1)
    {
        L = normalize(-light.l_Dir);
        return 1.0f;
    }

    toLight = light.l_Pos - P;
    const float dist = length(toLight);
    L = toLight / max(dist, 1e-4f);

    const float r = max(light.l_Range, 1e-4f);
    const float ratio2 = (dist * dist) / (r * r);

    if (ratio2 >= 1.0f)
        return 0.0f;

    float atten;

    if (falloffType == 1)
    {
        const float window = 1.0f - ratio2 * ratio2;
        atten = window * window / max(dist * dist, 1e-4f);
    }
    else
        atten = pow(1.0f - ratio2, light.l_Falloff);

    if (type == 3)
    {
        const float cosOuter = cos(light.l_Angle * 0.5f);
        const float cosInner = light.l_InnerAngle > 0.0f ? cos(min(light.l_InnerAngle, light.l_Angle) * 0.5f) : cosOuter + 0.05f;
        const float cd = dot(-L, normalize(light.l_Dir));
        atten *= smoothstep(cosOuter, max(cosInner, cosOuter + 1e-4f), cd);
    }

    return max(atten, 0.0f);
}

#endif
