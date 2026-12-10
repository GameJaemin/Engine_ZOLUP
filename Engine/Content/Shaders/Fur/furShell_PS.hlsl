// 털 껍질 PS (기본 조명, drawProp Fur_Shell): 감싸는 디퓨즈 (wrap) + 로컬 조명 + 환경광 디퓨즈, 스페큘러 없음
// 판정 / 표면색 / DepthOnly / GBuffer 는 furShell.hlsli
#include "furShell.hlsli"

#ifdef FUR_SHELL_COLOR_PASS

// 전역조명: N.L 을 wrap 만큼 뒤로 감싸서 어두운 쪽으로 부드럽게 넘어감 (0 = 보통 램버트)
float3 FurShade(float3 P, float3 N, float3 V, float3 albedo, float ao)
{
    const uint preset = min(obj_ShadowPreset, SHADOW_PRESET_MAX - 1);
    const float3 L = normalize(-g_LDir);
    const float wrapped = saturate((dot(N, L) + fur_Wrap) / (1.0f + fur_Wrap));

    float3 color = albedo * g_LCol.rgb * wrapped * GlobalShadowPreset(P, preset);

    const uint2 presetMask = PresetLightMask(preset);

    [unroll]
    for (uint i = 0; i < 8; i++)
        color += ShadeLocalLight(ObjLightId(i), P, N, V, albedo, 1.0f, 0.0f, preset, presetMask);

    const float3 envDiffuse = g_EnvDiffuse.SampleLevel(g_SamplerLinearClamp, EnvDirection(N), ENV_DIFFUSE_LOD).rgb * g_EnvIntensity;
    color += (g_LAmb.rgb + envDiffuse) * albedo * ao;

    return color;
}

float4 PSMain(FurPSInput input) : SV_TARGET
{
    const FurHit hit = FurClip(input.uv, input.shell);

    if ((fur_Flags & FUR_FLAG_SHOW_MASK) != 0)
        return float4(hit.cover.xxx, 1.0f);

    float3 albedo; float ao;
    FurSurface(input, hit, albedo, ao);

    ao *= ScreenAO(input.position.xy);

    const float3 N = normalize(input.normal);
    const float3 V = normalize(g_EyePos - input.worldPos);

    return float4(FurShade(input.worldPos, N, V, albedo, ao), 1.0f);
}

#endif
