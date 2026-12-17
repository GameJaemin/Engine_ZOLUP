// 털 껍질 PS (기본 조명, drawProp Fur_Shell): 감싸는 디퓨즈 (wrap) + 로컬 조명 + 환경광 디퓨즈, 스페큘러 없음
//   민둥 자리 = 피부 겹에서 마스크가 비는 만큼 기본 불투명 조명 (lighting.hlsli ShadeSurface, 노멀맵 / ORM) 으로 섞음: 마스크 0 이면 기본 불투명 PS 와 같은 그림 (이미션 빼고)
// 판정 / 표면색 / 민둥 자리 재질 / DepthOnly / GBuffer 는 furShell.hlsli
#include "furShell.hlsli"

#ifdef FUR_SHELL_COLOR_PASS

// 전역조명: N.L 을 wrap 만큼 뒤로 감싸서 어두운 쪽으로 부드럽게 넘어감 (0 = 보통 램버트)
float3 FurShade(float3 P, float3 N, float3 V, float3 albedo, float ao)
{
    const uint preset = min(obj_ShadowPreset, SHADOW_PRESET_MAX - 1);
    const float3 L = normalize(-g_LDir);
    const float wrapped = saturate((dot(N, L) + fur_Wrap) / (1.0f + fur_Wrap));

    float3 color = albedo * g_LCol.rgb * wrapped * GlobalShadowPresetSoft(P, N, preset, FUR_SHADOW_TAPS, FUR_SHADOW_RADIUS_TEXELS);

    const uint2 presetMask = PresetLightMask(preset);

    [unroll]
    for (uint i = 0; i < 8; i++)
    {
        const uint lightId = ObjLightId(i);
        const float3 lightColor = LocalLightColor(lightId, P, N, V, albedo, 1.0f, 0.0f);

        if (any(lightColor))
            color += lightColor * LocalShadowSoft(lightId, P, N, preset, presetMask, FUR_SHADOW_TAPS, FUR_SHADOW_RADIUS_TEXELS);
    }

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

    if ((fur_Flags & FUR_FLAG_UNLIT) != 0)
        return float4(FurUnlitColor(input, hit, albedo), 1.0f);

    const FurSkinMaterial skin = FurSkin(input, hit);
    const float skinRough = SpecularAA(skin.normal, skin.rough);

    const float screenAO = ScreenAO(input.position.xy);
    ao *= screenAO;

    const float3 N = normalize(input.normal);
    const float3 V = normalize(g_EyePos - input.worldPos);

    float3 color = FurShade(input.worldPos, N, V, albedo, ao);

    if (skin.weight > 0.0f)
    {
        const float3 plain = ShadeSurface(input.worldPos, skin.normal, V, skin.albedo, skinRough, skin.metal, skin.occlusion * screenAO, input.normal);

        color = lerp(color, plain, skin.weight);
    }

    return float4(color, 1.0f);
}

#endif
