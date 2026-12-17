// 털 껍질 PS (NPR, drawProp Fur_Shell_Toon): MMD 뷰어 툰 PS (mmdToon_PS) 의 명암 경계 / 림을 옮기고 털끝 역광을 더한 것
//   명암 경계 = N.L 이 경계 자리 (shadeThreshold) 를 지날 때 폭 (shadeSoftness) 만큼에서 그늘 -> 밝음. 폭이 0 에 가까우면 딱 끊김
//               뭉치마다 경계 자리를 shadeJitter 만큼 앞뒤로 밂 -> 그늘 경계선이 매끈한 곡선이 아니라 뭉치 모양을 따라 들쭉날쭉
//               피부는 털 덮임만큼만 밂 (민둥 자리는 뭉치 모양이 안 보이고 매끈한 경계)
//   그늘     = 빛이 0 이 되는 게 아니라 그늘 색 (shadeColor) 으로 물듦, shadeStrength 로 얼마나 먹일지 (0 = 그늘도 밝은 면과 같음)
//   로컬 조명 = 같은 경계로 끊어서 더함 (안 닿는 면엔 0), 로컬 그림자를 곱함 (그늘 색 없이 그 조명 빛만 빠짐)
//   환경광   = 노멀 쪽 하늘빛 x 양 (envAmount) + 평면 앰비언트 + 재질 앰비언트 (ambient, 조명 / 하늘빛과 무관한 바닥 밝기), 뿌리 그늘 (ao) 은 여기에만
//   림       = 윤곽 (시선과 비스듬한 면) 에 도는 빛, rimPower 클수록 윤곽 가까이에만. 받는 빛 (직접광 + 로컬 + 하늘빛 + ambient) 에 비례
//   역광     = 조명을 마주 볼 때 윤곽의 털끝이 빛남 (얇은 털끝을 빛이 뚫고 비치는 후광 흉내)
//              시선이 조명을 향한 정도 ^ backPower x 윤곽 (1 - N.V)^2 x 털끝 높이: 정면 가운데는 몸통이 빛을 막아서 안 밝아짐
//   민둥 자리 = 피부 겹에서 마스크가 비는 만큼 털 아닌 면의 툰 명암 (toonShade.hlsli PlainShadeToon, 노멀맵 / ORM) 으로 섞음: 마스크 0 이면 plainToon_PS 와 같은 그림
// 판정 / 표면색 / 민둥 자리 재질 / DepthOnly / GBuffer 는 furShell.hlsli
#include "furShell.hlsli"

#ifdef FUR_SHELL_COLOR_PASS

#include "toonShade.hlsli"

float3 FurShadeToon(float3 P, float3 N, float3 V, float3 albedo, float ao, float shell, uint tuftSeed, float tuftAmount)
{
    const uint preset = min(obj_ShadowPreset, SHADOW_PRESET_MAX - 1);
    const float3 L = normalize(-g_LDir);
    const float3 radiance = g_LCol.rgb;

    const float threshold = fur_ShadeThreshold + (FurRand(FurHash(tuftSeed ^ 0x2c1b3c6dU)) - 0.5f) * fur_ShadeJitter * tuftAmount;
    const float softness = max(fur_ShadeSoftness, 1.0f / 32.0f);
    const float ramp = smoothstep(threshold - softness, threshold + softness, dot(N, L));
    const float shadow = GlobalShadowPresetSoft(P, N, preset, FUR_SHADOW_TAPS, FUR_SHADOW_RADIUS_TEXELS);
    const float lit = ramp * shadow;

    const float3 shadeColor = lerp(1.0f.xxx, fur_ShadeColor, fur_ShadeStrength);

    float3 color = albedo * radiance * lerp(shadeColor, 1.0f.xxx, lit);

    float3 localLight = 0.0f.xxx;
    const uint2 presetMask = PresetLightMask(preset);

    [unroll]
    for (uint i = 0; i < 8; i++)
    {
        const uint lightId = ObjLightId(i);
        const Light light = g_Lights[lightId];

        float3 lightDir;
        float3 toLight;
        const float reach = LocalLightAtten(light, P, lightDir, toLight);
        const float facing = smoothstep(threshold - softness, threshold + softness, dot(N, lightDir));
        const float3 lightColor = light.l_Col * (reach * facing) * LocalShadowSoft(lightId, P, N, preset, presetMask, FUR_SHADOW_TAPS, FUR_SHADOW_RADIUS_TEXELS);

        color += albedo * lightColor;
        localLight += lightColor;
    }

    const float3 sky = g_EnvDiffuse.SampleLevel(g_SamplerLinearClamp, EnvDirection(N), ENV_DIFFUSE_LOD).rgb * (g_EnvIntensity * fur_EnvAmount);
    color += albedo * (sky + g_LAmb.rgb + fur_Ambient) * ao;

    const float edgeOn = 1.0f - saturate(dot(N, V));

    const float rim = pow(edgeOn, max(fur_RimPower, 0.1f)) * fur_RimStrength;
    color += rim * lerp(albedo, 1.0f.xxx, 0.5f) * (radiance * lit + localLight + sky + fur_Ambient);

    const float back = pow(saturate(dot(-V, L)), max(fur_BackPower, 0.1f)) * (edgeOn * edgeOn) * fur_BackStrength * shell;
    color += lerp(albedo, 1.0f.xxx, 0.3f) * radiance * back;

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

    const float screenAO = ScreenAO(input.position.xy);
    ao *= screenAO;

    const float3 N = normalize(input.normal);
    const float3 V = normalize(g_EyePos - input.worldPos);

    const float tuftAmount = input.shell > 0.0f ? 1.0f : hit.cover;

    float3 color = FurShadeToon(input.worldPos, N, V, albedo, ao, input.shell, hit.tuftSeed, tuftAmount);

    if (skin.weight > 0.0f)
    {
        const float3 plain = PlainShadeToon(input.worldPos, skin.normal, V, skin.albedo, skin.rough, skin.metal, skin.occlusion, skin.occlusion * screenAO);

        color = lerp(color, plain, skin.weight);
    }

    return float4(color, 1.0f);
}

#endif
