// 재질 툰 명암 공용 (Color 변형 전용): 털 아닌 면 (plainToon_PS) 과 털 껍질의 민둥 자리가 같은 식을 씀
//   include 하는 쪽이 먼저 준비할 것: common/registers_draw.hlsli, common/lighting.hlsli, 털 설정 CB (FUR_PARAMS)
//   읽는 털 설정: shade* / rim* / envAmount / specStrength / ambient
#ifndef TOON_SHADE_HLSLI
#define TOON_SHADE_HLSLI

// 계단식 하이라이트: 하프 벡터가 노멀에 가까운 자리만 켜짐. 거칠기가 낮으면 작고 또렷한 점, 높으면 넓어지면서 옅어지다 사라짐
float ToonHighlight(float3 N, float3 V, float3 L, float rough)
{
    const float a = rough * rough;
    const float edge = 1.0f - a * 0.5f;
    const float width = max((1.0f - edge) * 0.25f, 1e-3f);
    const float NdotH = saturate(dot(N, normalize(L + V)));

    return smoothstep(edge - width, edge + width, NdotH) * (1.0f - rough) * (1.0f - rough);
}

float3 PlainShadeToon(float3 P, float3 N, float3 V, float3 albedo, float rough, float metal, float occlusion, float ao)
{
    const uint preset = min(obj_ShadowPreset, SHADOW_PRESET_MAX - 1);
    const float3 L = normalize(-g_LDir);
    const float3 radiance = g_LCol.rgb;

    const float threshold = fur_ShadeThreshold;
    const float softness = max(fur_ShadeSoftness, 1.0f / 32.0f);
    const float ramp = smoothstep(threshold - softness, threshold + softness, dot(N, L));
    const float shadow = GlobalShadowPresetSoft(P, N, preset);
    const float lit = ramp * shadow * occlusion;

    const float3 shadeColor = lerp(1.0f.xxx, fur_ShadeColor, fur_ShadeStrength);

    const float3 diffuseColor = albedo * (1.0f - metal);
    const float3 specColor = lerp(1.0f.xxx, albedo, metal) * fur_SpecStrength;

    float3 color = diffuseColor * radiance * lerp(shadeColor, 1.0f.xxx, lit);
    color += specColor * radiance * (ToonHighlight(N, V, L, rough) * lit);

    float3 localLight = 0.0f.xxx;
    const uint2 presetMask = PresetLightMask(preset);

    // 로컬 조명은 그늘 색 없이 그림자 속에서 그 조명 빛만 빠짐
    [unroll]
    for (uint i = 0; i < 8; i++)
    {
        const uint lightId = ObjLightId(i);
        const Light light = g_Lights[lightId];

        float3 lightDir;
        float3 toLight;
        const float reach = LocalLightAtten(light, P, lightDir, toLight);
        const float facing = smoothstep(threshold - softness, threshold + softness, dot(N, lightDir));
        const float3 lightColor = light.l_Col * (reach * facing * occlusion) * LocalShadowSoft(lightId, P, N, preset, presetMask);

        color += diffuseColor * lightColor;
        color += specColor * lightColor * ToonHighlight(N, V, lightDir, rough);
        localLight += lightColor;
    }

    const float3 sky = g_EnvDiffuse.SampleLevel(g_SamplerLinearClamp, EnvDirection(N), ENV_DIFFUSE_LOD).rgb * (g_EnvIntensity * fur_EnvAmount);
    color += diffuseColor * (sky + g_LAmb.rgb + fur_Ambient) * ao;

    float width, height, mipCount;
    g_EnvSpecular.GetDimensions(0, width, height, mipCount);

    const float3 reflected = g_EnvSpecular.SampleLevel(g_SamplerLinearClamp, EnvDirection(reflect(-V, N)), rough * (mipCount - 1.0f)).rgb;
    color += albedo * reflected * (metal * fur_SpecStrength * g_EnvIntensity * fur_EnvAmount * ao);

    const float edgeOn = 1.0f - saturate(dot(N, V));

    const float rim = pow(edgeOn, max(fur_RimPower, 0.1f)) * fur_RimStrength;
    color += rim * lerp(albedo, 1.0f.xxx, 0.5f) * (radiance * lit + localLight + sky + fur_Ambient);

    return color;
}

#endif // TOON_SHADE_HLSLI
