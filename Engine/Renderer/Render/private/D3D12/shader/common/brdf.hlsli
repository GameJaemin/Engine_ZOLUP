#ifndef BRDF_HLSLI
#define BRDF_HLSLI

static const float PI = 3.14159265f;

float3 FresnelSchlick(float cosTheta, float3 F0)
{
    return F0 + (1.0f - F0) * pow(1.0f - cosTheta, 5.0f);
}

float DistributionGGX(float NdotH, float alpha)
{
    const float a2 = alpha * alpha;
    const float d = NdotH * NdotH * (a2 - 1.0f) + 1.0f;
    return a2 / max(PI * d * d, 1e-6f);
}

float GeometrySmith(float NdotV, float NdotL, float rough)
{
    const float k = (rough + 1.0f) * (rough + 1.0f) / 8.0f;
    const float gv = NdotV / (NdotV * (1.0f - k) + k);
    const float gl = NdotL / (NdotL * (1.0f - k) + k);
    return gv * gl;
}

float SpecularAA(float3 N, float rough)
{
    const float3 dx = ddx(N);
    const float3 dy = ddy(N);

    const float variance = 0.25f * (dot(dx, dx) + dot(dy, dy));
    const float kernel = min(2.0f * variance, 0.18f);

    const float alpha = saturate(rough) * saturate(rough);

    return sqrt(sqrt(saturate(alpha * alpha + kernel)));
}

float3 BRDF(float3 N, float3 V, float3 L, float3 albedo, float rough, float metal, float3 energy)
{
    const float3 H = normalize(V + L);
    const float NdotL = saturate(dot(N, L));
    const float NdotV = max(dot(N, V), 1e-4f);
    const float NdotH = saturate(dot(N, H));
    const float VdotH = saturate(dot(V, H));

    const float3 F0 = lerp(0.04f.xxx, albedo, metal);
    const float3 F = FresnelSchlick(VdotH, F0);
    const float D = DistributionGGX(NdotH, rough * rough);
    const float G = GeometrySmith(NdotV, NdotL, rough);

    const float3 spec = (D * G * F) / max(4.0f * NdotV * NdotL, 1e-4f) * energy;
    const float3 kd = (1.0f - F) * (1.0f - metal);

    return (kd * albedo / PI + spec) * NdotL;
}

float3 BRDF(float3 N, float3 V, float3 L, float3 albedo, float rough, float metal)
{
    return BRDF(N, V, L, albedo, rough, metal, 1.0f.xxx);
}

float3 BRDFDiffuse(float3 N, float3 V, float3 L, float3 albedo, float metal)
{
    const float3 H = normalize(V + L);
    const float NdotL = saturate(dot(N, L));
    const float VdotH = saturate(dot(V, H));

    const float3 F0 = lerp(0.04f.xxx, albedo, metal);
    const float3 F = FresnelSchlick(VdotH, F0);
    const float3 kd = (1.0f - F) * (1.0f - metal);

    return kd * albedo / PI * NdotL;
}

float3 BRDFSpecular(float3 N, float3 V, float3 L, float3 albedo, float rough, float metal)
{
    const float3 H = normalize(V + L);
    const float NdotL = saturate(dot(N, L));
    const float NdotV = max(dot(N, V), 1e-4f);
    const float NdotH = saturate(dot(N, H));
    const float VdotH = saturate(dot(V, H));

    const float3 F0 = lerp(0.04f.xxx, albedo, metal);
    const float3 F = FresnelSchlick(VdotH, F0);
    const float D = DistributionGGX(NdotH, rough * rough);
    const float G = GeometrySmith(NdotV, NdotL, rough);

    return (D * G * F) / max(4.0f * NdotV * NdotL, 1e-4f) * NdotL;
}

float3 AreaLightSpecularL(float3 toLight, float3 R, float3 axis, float radius, float len, float rough, out float norm)
{
    const float alpha = max(rough * rough, 1e-4f);
    const float invDist = 1.0f / max(length(toLight), 1e-4f);

    float3 closest = toLight;
    norm = 1.0f;

    if (len > 0.0f)
    {
        const float3 L0 = toLight - axis * (len * 0.5f);
        const float3 Ld = axis * len;
        const float RdotLd = dot(R, Ld);
        const float t = (dot(R, L0) * RdotLd - dot(L0, Ld)) / max(len * len - RdotLd * RdotLd, 1e-6f);

        closest = L0 + Ld * saturate(t);
        norm *= alpha / saturate(alpha + len * 0.5f * invDist);
    }

    if (radius > 0.0f)
    {
        const float3 centerToRay = dot(closest, R) * R - closest;
        const float sphereAlpha = saturate(alpha + radius * 0.5f * invDist);

        closest += centerToRay * saturate(radius / max(length(centerToRay), 1e-6f));
        norm *= (alpha / sphereAlpha) * (alpha / sphereAlpha);
    }

    return normalize(closest);
}

#endif
