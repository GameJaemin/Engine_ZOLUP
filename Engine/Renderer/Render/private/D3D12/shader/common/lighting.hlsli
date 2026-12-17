#ifndef LIGHTING_HLSLI
#define LIGHTING_HLSLI

#include "registers_graphics.hlsli"
#include "brdf.hlsli"
#include "attenuation.hlsli"
#include "shadow.hlsli"

static const float ENV_DIFFUSE_LOD = 16.0f;

float3 SpecularEnergy(float3 N, float3 V, float3 albedo, float rough, float metal)
{
    const float3 F0 = lerp(0.04f.xxx, albedo, metal);
    const float2 envBRDF = g_EnvBRDF.SampleLevel(g_SamplerLinearClamp, float2(saturate(dot(N, V)), rough), 0.0f).rg;

    return 1.0f + F0 * (1.0f / max(envBRDF.x + envBRDF.y, 1e-3f) - 1.0f);
}


float UVMirrorSign(float3 worldPos, float2 uv, float3 vertexNormal, float3 vertexTangent)
{
    const float3 dPdx = ddx(worldPos);
    const float3 dPdy = ddy(worldPos);
    const float2 duvdx = ddx(uv);
    const float2 duvdy = ddy(uv);

    const float det = duvdx.x * duvdy.y - duvdx.y * duvdy.x;
    const float3 vDir = (dPdy * duvdx.x - dPdx * duvdy.x) * det;

    return dot(cross(vertexNormal, vertexTangent), vDir) < 0.0f ? -1.0f : 1.0f;
}

float3 NormalMapToWorld(float3 normalVal, float3 vertexNormal, float3 vertexTangent, float bitangentSign)
{
    const float3 N = normalize(vertexNormal);

    const float3 tangent = vertexTangent - N * dot(vertexTangent, N);
    const float lenSq = dot(tangent, tangent);

    if (lenSq <= 1e-6f * dot(vertexTangent, vertexTangent))
        return N;

    const float3 T = tangent / sqrt(lenSq);
    const float3 B = cross(N, T) * bitangentSign;
    const float3 tangentNormal = normalVal * 2.0f - 1.0f;

    return normalize(T * tangentNormal.x + B * tangentNormal.y + N * tangentNormal.z);
}

float3 NormalMapToWorld(float3 normalVal, float3 vertexNormal, float3 vertexTangent)
{
    return NormalMapToWorld(normalVal, vertexNormal, vertexTangent, 1.0f);
}


static const float HORIZON_BOOST = 4.0f;

float GeometryHorizon(float3 Ng, float3 N, float3 L)
{
    if (!any(Ng))
        return 1.0f;

    return saturate(HORIZON_BOOST * dot(normalize(Ng), L) / max(dot(N, L), 1e-4f));
}


float ScreenAO(float2 pixel)
{
    float2 texSize;
    g_SR4.GetDimensions(texSize.x, texSize.y);

    const float3 value = g_SR4.SampleLevel(g_SamplerPointClamp, pixel / texSize, 0).rgb;

    if (all(abs(value - float3(1.0f, 0.0f, 1.0f)) < 0.01f))
        return 1.0f;

    return value.r;
}

float3 LocalLightColor(uint lightId, float3 P, float3 N, float3 V, float3 albedo, float rough, float metal, float3 energy, float3 Ng)
{
    const Light light = g_Lights[lightId];
    const uint type = light.l_Type & 0xFF;

    float3 L;
    float3 d;
    float atten = LocalLightAtten(light, P, L, d);

    if (atten <= 0.0f)
        return 0.0f.xxx;

    atten *= GeometryHorizon(Ng, N, L);

    const bool useLength = type == 2 && light.l_SrcLength > 0.0f && dot(light.l_Dir, light.l_Dir) > 1e-8f;

    if (type == 1 || (light.l_SrcRadius <= 0.0f && !useLength))
        return BRDF(N, V, L, albedo, rough, metal, energy * light.l_SpecScale) * light.l_Col * atten * PI;

    float3 axis = 0.0f.xxx;
    float len = 0.0f;

    if (useLength)
    {
        axis = normalize(light.l_Dir);
        len = light.l_SrcLength;
    }

    float norm;
    const float3 specL = AreaLightSpecularL(d, reflect(-V, N), axis, max(light.l_SrcRadius, 0.0f), len, rough, norm);

    const float3 diffuse = BRDFDiffuse(N, V, L, albedo, metal);
    const float3 specular = BRDFSpecular(N, V, specL, albedo, rough, metal) * energy * (light.l_SpecScale * norm);

    return (diffuse + specular) * light.l_Col * atten * PI;
}

float3 LocalLightColor(uint lightId, float3 P, float3 N, float3 V, float3 albedo, float rough, float metal, float3 energy)
{
    return LocalLightColor(lightId, P, N, V, albedo, rough, metal, energy, 0.0f.xxx);
}

float3 LocalLightColor(uint lightId, float3 P, float3 N, float3 V, float3 albedo, float rough, float metal)
{
    return LocalLightColor(lightId, P, N, V, albedo, rough, metal, 1.0f.xxx, 0.0f.xxx);
}

float3 ShadeLocalLight(uint lightId, float3 P, float3 N, float3 V, float3 albedo, float rough, float metal, uint preset, uint2 presetMask, float3 energy, float3 Ng)
{
    const float3 lightColor = LocalLightColor(lightId, P, N, V, albedo, rough, metal, energy, Ng);

    if (!any(lightColor))
        return lightColor;

    return lightColor * LocalShadowSoft(lightId, P, any(Ng) ? Ng : N, preset, presetMask);
}

float3 ShadeLocalLight(uint lightId, float3 P, float3 N, float3 V, float3 albedo, float rough, float metal, uint preset, uint2 presetMask, float3 energy)
{
    return ShadeLocalLight(lightId, P, N, V, albedo, rough, metal, preset, presetMask, energy, 0.0f.xxx);
}

float3 ShadeLocalLight(uint lightId, float3 P, float3 N, float3 V, float3 albedo, float rough, float metal, uint preset, uint2 presetMask)
{
    return ShadeLocalLight(lightId, P, N, V, albedo, rough, metal, preset, presetMask, 1.0f.xxx, 0.0f.xxx);
}

float3 EnvDirection(float3 dir)
{
    return float3(dir.x * g_EnvRotation.y - dir.z * g_EnvRotation.x, dir.y, dir.x * g_EnvRotation.x + dir.z * g_EnvRotation.y);
}

float3 AmbientIBL(float3 N, float3 V, float3 albedo, float rough, float metal, float ao)
{
    const float NdotV = saturate(dot(N, V));
    const float3 F0 = lerp(0.04f.xxx, albedo, metal);

    const float3 F = F0 + (max((1.0f - rough).xxx, F0) - F0) * pow(1.0f - NdotV, 5.0f);
    const float3 kd = (1.0f - F) * (1.0f - metal);
    const float3 diffuse = kd * albedo * g_EnvDiffuse.SampleLevel(g_SamplerLinearClamp, EnvDirection(N), ENV_DIFFUSE_LOD).rgb;

    float width, height, mipCount;
    g_EnvSpecular.GetDimensions(0, width, height, mipCount);

    const float3 R = reflect(-V, N);
    const float3 prefiltered = g_EnvSpecular.SampleLevel(g_SamplerLinearClamp, EnvDirection(R), rough * (mipCount - 1.0f)).rgb;
    const float2 envBRDF = g_EnvBRDF.SampleLevel(g_SamplerLinearClamp, float2(NdotV, rough), 0.0f).rg;

    const float3 energy = 1.0f + F0 * (1.0f / max(envBRDF.x + envBRDF.y, 1e-3f) - 1.0f);
    const float specularAO = saturate(pow(NdotV + ao, exp2(-16.0f * rough * rough - 1.0f)) - 1.0f + ao);
    const float3 specular = prefiltered * (F0 * envBRDF.x + envBRDF.y) * energy * specularAO;

    return (diffuse * ao + specular) * g_EnvIntensity;
}

#ifdef REGISTERS_DRAW_BUILTIN_OBJECT
float3 ShadeSurface(float3 P, float3 N, float3 V, float3 albedo, float rough, float metal, float ao, float3 Ng)
{
    rough = clamp(rough, 0.04f, 1.0f);
    metal = saturate(metal);

    const uint preset = min(obj_ShadowPreset, SHADOW_PRESET_MAX - 1);

    const float3 energy = SpecularEnergy(N, V, albedo, rough, metal);

    const float3 globalL = normalize(-g_LDir);
    float3 color = BRDF(N, V, globalL, albedo, rough, metal, energy) * g_LCol.rgb * PI * GeometryHorizon(Ng, N, globalL) * GlobalShadowPresetSoft(P, any(Ng) ? Ng : N, preset);

    const uint2 presetMask = PresetLightMask(preset);

    [unroll]
    for (uint i = 0; i < 8; i++)
        color += ShadeLocalLight(ObjLightId(i), P, N, V, albedo, rough, metal, preset, presetMask, energy, Ng);

    color += g_LAmb.rgb * albedo * ao + AmbientIBL(N, V, albedo, rough, metal, ao);

    return color;
}

float3 ShadeSurface(float3 P, float3 N, float3 V, float3 albedo, float rough, float metal, float ao)
{
    return ShadeSurface(P, N, V, albedo, rough, metal, ao, 0.0f.xxx);
}
#endif

float3 ShadeSurfaceAllLights(float3 P, float3 N, float3 V, float3 albedo, float rough, float metal, float ao, uint shadowPreset, float3 Ng)
{
    rough = clamp(rough, 0.04f, 1.0f);
    metal = saturate(metal);

    const uint preset = min(shadowPreset, SHADOW_PRESET_MAX - 1);

    const float3 energy = SpecularEnergy(N, V, albedo, rough, metal);

    const float3 globalL = normalize(-g_LDir);
    float3 color = BRDF(N, V, globalL, albedo, rough, metal, energy) * g_LCol.rgb * PI * GeometryHorizon(Ng, N, globalL) * GlobalShadowPresetSoft(P, any(Ng) ? Ng : N, preset);

    const uint2 presetMask = PresetLightMask(preset);

    [loop]
    for (uint i = 0; i < 64; i++)
        color += ShadeLocalLight(i, P, N, V, albedo, rough, metal, preset, presetMask, energy, Ng);

    color += g_LAmb.rgb * albedo * ao + AmbientIBL(N, V, albedo, rough, metal, ao);

    return color;
}

float3 ShadeSurfaceAllLights(float3 P, float3 N, float3 V, float3 albedo, float rough, float metal, float ao, uint shadowPreset)
{
    return ShadeSurfaceAllLights(P, N, V, albedo, rough, metal, ao, shadowPreset, 0.0f.xxx);
}

#endif
