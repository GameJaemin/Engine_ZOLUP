// 털 껍질 PS 공용 (조명 스타일마다 PS 파일이 따로, 여기는 같이 쓰는 것만)
//   털 설정 CB (칸 2), 마스크 읽기 (FurMask), 뭉치 판정 + clip (FurClip), 표면색 (FurSurface), 민둥 자리 재질 (FurSkin)
//   DepthOnly (EarlyZ / 섀도우) / GBuffer 변형의 PSMain 도 여기 (스타일과 상관없이 같음)
//   Color 변형일 때만 FUR_SHELL_COLOR_PASS 가 정의됨 -> include 한 PS 가 자기 조명으로 PSMain 을 씀
// 출력 레이아웃 변형 (렌더러가 -D 로 넣음): OUTPUT_COLOR (기본) / OUTPUT_GBUFFER / OUTPUT_DEPTHONLY
// 텍스처: 0 = 베이스 컬러 (sRGB), 1 = 노멀 / 2 = ORM (민둥 자리 재질, FurSkin), 3 (FUR_MAP_TEX) = 털 마스크 (리니어, 값 = 털 길이 배율, 0 = 민둥. R / G / B 중 가장 큰 값을 읽으므로 회색조든 한 채널이든 같음)
// 털 색   = 틴트 (뿌리색 -> 끝색) x 물체 색, FUR_FLAG_TEX_BLEND 면 뭉치 중심의 베이스 컬러도 곱함
//           뭉치 하나는 뭉치 중심의 색 하나로 칠해짐 (무늬 경계가 뭉치 모양을 따라감)
// 피부 색 = 민둥 자리는 베이스 컬러 그대로, 털 자리는 털 색 + 뿌리 그늘 (픽셀 자리의 마스크 값으로 섞음)
// 색 흔들기: 뭉치마다 그라데이션 위치를 앞뒤로 밀고 밝기를 조금 바꿈 (팔레트 밖 색은 안 나옴), 잔털마다 아주 조금 어둡게
#ifndef FUR_SHELL_HLSLI
#define FUR_SHELL_HLSLI

#if defined(OUTPUT_COLORID) || defined(OUTPUT_ID)
#error "furShell: Color / GBuffer / DepthOnly 레이아웃만 지원"
#endif

#include "common/registers_draw.hlsli"
#include "common/lighting.hlsli"
#include "fur.hlsli"

cbuffer FurCB : OBJECT_CB(2)
{
    FUR_PARAMS
};

// 껍질 PS 의 해 그림자 가장자리 풀기 (GlobalShadowPresetSoft): 껍질 겹마다 다시 읽으니 기본 (8 탭 / 1.5 텍셀) 보다 가볍게
static const int FUR_SHADOW_TAPS = 4;
static const float FUR_SHADOW_RADIUS_TEXELS = 1.0f;


// uv 자리의 마스크 값 = 털 길이 배율 (dx / dy = 화면 한 픽셀만큼의 uv 변화, 밉 고르는 용도)
// 마스크를 다른 데서 얻는 특수화 PS 는 include 앞에 FUR_MASK_CUSTOM 을 정의하고, include 뒤에 같은 모양의 FurMask 를 직접 작성
float FurMask(float2 uv, float2 dx, float2 dy);

#ifndef FUR_MASK_CUSTOM

float FurMask(float2 uv, float2 dx, float2 dy)
{
    if ((fur_Flags & FUR_FLAG_USE_MAP) == 0)
        return 1.0f;

    const float3 mask = g_Tex[FUR_MAP_TEX].SampleGrad(g_SamplerLinearWrap, uv, dx, dy).rgb;

    return saturate(max(mask.r, max(mask.g, mask.b)));
}

#endif

// 이 껍질 높이에서 uv 자리에 털이 없으면 버림 (clip)
// 뭉치: uv x 밀도 = 칸, 칸마다 뭉치 하나 (길이 / 칸 안 위치 = 해시). 굵기 1 = 지름이 칸 하나, 1 넘으면 이웃 뭉치와 겹침 (둘레 3x3 칸을 봄, 굵기 2 / scatter 1 까지)
// 잔털: 뭉치 칸을 fineDensity 배로 더 잘게 나눈 칸마다 길이를 조금씩 다르게 (1 - fineVariation ~ 1 배). 뭉치 가장자리와 끝이 잔털 끝으로 갈라짐
// 밀도는 정수로 반올림하고 칸 번호를 그 수로 감아서 해시: uv 0 과 1 이 만나는 이음매 양쪽이 같은 뭉치를 봄
// 털 길이 배율 = 뭉치 중심의 마스크 값과 픽셀 자리의 마스크 값 중 작은 쪽
//   뭉치 중심 값: 뭉치가 통째로 길거나 짧거나 없음 (마스크 경계에서 뭉치가 안 잘림)
//   픽셀 자리 값: 뭉치보다 얇게 칠한 선 (재봉선 등) 은 지나가는 자리만 털이 낮아지거나 끊김
// 피부 (shell 0) 는 항상 통과, 가장 가까운 뭉치의 씨앗과 픽셀 자리의 마스크 값을 돌려줌
FurHit FurClip(float2 uv, float shell)
{
    const float2 dx = ddx(uv);
    const float2 dy = ddy(uv);

    const float pixelLength = FurMask(uv, dx, dy);

    const float2 cells = max(round(float2(fur_DensityU, fur_DensityV)), 1.0f);
    const int2 wrapCount = (int2)cells;

    const float fineScale = max(round(fur_FineDensity), 1.0f);
    const int2 fineCell = (int2)floor(uv * cells * fineScale);

    FurHit hit;
    hit.tuftSeed = 0;
    hit.fineSeed = FurCellSeed(fineCell, wrapCount * (int)fineScale);
    hit.centerUv = uv;
    hit.cover = pixelLength;

    const float fineLength = lerp(1.0f - saturate(fur_FineVariation), 1.0f, FurRand(hit.fineSeed));

    const float2 p = uv * cells;
    const int2 baseCell = (int2)floor(p);
    const float maxRadius = 0.5f * fur_Thickness;

    bool alive = false;
    float bestScore = 1e9f;

    for (int y = -1; y <= 1; y++)
    {
        for (int x = -1; x <= 1; x++)
        {
            const int2 cell = baseCell + int2(x, y);
            const uint seed = FurCellSeed(cell, wrapCount);
            const uint jitterSeed = FurHash(seed);

            const float2 jitter = float2(jitterSeed & 0xffffU, jitterSeed >> 16) * (1.0f / 65535.0f) - 0.5f;
            const float2 center = (float2)cell + 0.5f + jitter * fur_Scatter;
            const float2 centerUv = center / cells;
            const float d = length(p - center);

            float score = d;

            if (shell > 0.0f)
            {
                if (d >= maxRadius)
                    continue;

                const float tuftLength = lerp(fur_MinLength, 1.0f, FurRand(seed)) * fineLength * min(FurMask(centerUv, dx, dy), pixelLength);

                if (tuftLength <= 1e-4f)
                    continue;

                const float t = shell / tuftLength;

                if (t >= 1.0f)
                    continue;

                const float radius = maxRadius * FurProfile(t, fur_Body, fur_TipSharp);

                if (d >= radius)
                    continue;

                score = d / radius;
            }

            alive = true;

            if (score < bestScore)
            {
                bestScore = score;
                hit.tuftSeed = seed;
                hit.centerUv = centerUv;
            }
        }
    }

    clip(alive ? 1.0f : -1.0f);
    return hit;
}

void FurSurface(FurPSInput input, FurHit hit, out float3 albedo, out float ao)
{
    const bool skin = input.shell <= 0.0f;
    const float3 tex = g_Tex[0].Sample(g_SamplerAnisoWrap, input.uv).rgb;

    const uint colorSeed = FurHash(hit.tuftSeed ^ 0x68bc21ebU);
    const float shift = (FurRand(colorSeed) - 0.5f) * fur_ColorJitter;
    const float brightness = 1.0f + (FurRand(FurHash(colorSeed)) - 0.5f) * fur_ColorJitter * 0.5f;
    const float fineShade = 1.0f - 0.3f * fur_FineVariation * FurRand(hit.fineSeed);

    float3 fur = lerp(fur_RootColor, fur_TipColor, saturate(input.shell + shift)) * (brightness * fineShade);

    if ((fur_Flags & FUR_FLAG_TEX_BLEND) != 0)
        fur *= skin ? tex : g_Tex[0].SampleGrad(g_SamplerAnisoWrap, hit.centerUv, ddx(input.uv), ddy(input.uv)).rgb;

    const float cover = skin ? hit.cover : 1.0f;

    albedo = obj_Col.rgb * lerp(tex, fur, cover);
    ao = lerp(1.0f - fur_RootDarkness * cover, 1.0f, input.shell);
}

// 피부 (shell 0) 의 민둥 자리에 먹이는 재질: 털 아닌 면과 같은 텍스처 칸 (0 베이스 컬러 / 1 노멀 / 2 ORM) 을 같은 뜻으로 읽음
//   weight = 재질을 얼마나 섞을지 = 1 - 픽셀 자리의 마스크 값 (털 겹 / 마스크 1 인 자리 / 마스크 안 쓰는 재질은 0 -> 텍스처도 안 읽음)
//   털 메쉬는 Tangent 칸이 털끝이라 정점 탄젠트가 없음 -> 화면 미분으로 구함 (u 가 늘어나는 방향, 삼각형마다 하나)
//   화면 미분 (ddx / ddy) 을 쓰니까 분기 밖에서 부를 것
struct FurSkinMaterial
{
    float  weight;
    float3 albedo;
    float3 normal;
    float  occlusion;
    float  rough;
    float  metal;
};

FurSkinMaterial FurSkin(FurPSInput input, FurHit hit)
{
    const float3 N = normalize(input.normal);

    const float3 dPdx = ddx(input.worldPos);
    const float3 dPdy = ddy(input.worldPos);
    const float2 duvdx = ddx(input.uv);
    const float2 duvdy = ddy(input.uv);

    const float det = duvdx.x * duvdy.y - duvdx.y * duvdy.x;
    const float3 tangent = (dPdx * duvdy.y - dPdy * duvdx.y) * (det < 0.0f ? -1.0f : 1.0f);
    const float mirror = UVMirrorSign(input.worldPos, input.uv, N, tangent);

    FurSkinMaterial skin;
    skin.weight = input.shell <= 0.0f ? 1.0f - hit.cover : 0.0f;
    skin.albedo = 0.0f.xxx;
    skin.normal = N;
    skin.occlusion = 1.0f;
    skin.rough = 1.0f;
    skin.metal = 0.0f;

    if (skin.weight > 0.0f)
    {
        const float3 texColor = g_Tex[0].SampleGrad(g_SamplerAnisoWrap, input.uv, duvdx, duvdy).rgb;
        const float3 normalVal = g_Tex[1].SampleGrad(g_SamplerAnisoWrap, input.uv, duvdx, duvdy).xyz;
        const float3 orm = g_Tex[2].SampleGrad(g_SamplerAnisoWrap, input.uv, duvdx, duvdy).rgb;

        skin.albedo = texColor * obj_Col.rgb;
        skin.normal = NormalMapToWorld(normalVal, N, tangent, mirror);
        skin.occlusion = orm.r;
        skin.rough = clamp(orm.g * obj_Rough, 0.04f, 1.0f);
        skin.metal = saturate(orm.b * obj_Metal);
    }

    return skin;
}

// 언릿 뷰 모드 색: 털 색 (FurSurface 의 albedo) 과 민둥 자리 기본 색 (FurSkin 의 albedo) 을 마스크 비는 만큼 섞음. 뿌리 그늘 (ao) 은 안 곱함
float3 FurUnlitColor(FurPSInput input, FurHit hit, float3 albedo)
{
    const FurSkinMaterial skin = FurSkin(input, hit);
    return lerp(albedo, skin.albedo, skin.weight);
}


#if defined(OUTPUT_DEPTHONLY)

void PSMain(float4 position : SV_POSITION, float2 uv : TEXCOORD0, float shell : TEXCOORD1)
{
    FurClip(uv, shell);
}

#elif defined(OUTPUT_GBUFFER)

struct PSOutput
{
    float4 albedo   : SV_TARGET0;
    float4 normal   : SV_TARGET1;
    float4 orm      : SV_TARGET2;
    float4 emission : SV_TARGET3;
};

PSOutput PSMain(FurPSInput input)
{
    const FurHit hit = FurClip(input.uv, input.shell);

    float3 albedo; float ao;
    FurSurface(input, hit, albedo, ao);

    const FurSkinMaterial skin = FurSkin(input, hit);
    const float3 normal = normalize(lerp(normalize(input.normal), skin.normal, skin.weight));
    const float skinRough = SpecularAA(skin.normal, skin.rough);

    PSOutput o;
    o.albedo   = float4(lerp(albedo, skin.albedo, skin.weight), 0.0f);
    o.normal   = float4(normal * 0.5f + 0.5f, 0.0f);
    o.orm      = float4(lerp(ao, skin.occlusion, skin.weight), lerp(1.0f, skinRough, skin.weight), skin.metal * skin.weight, (float)obj_ShadowPreset);
    o.emission = float4(0.0f, 0.0f, 0.0f, 0.0f);
    return o;
}

#else

#define FUR_SHELL_COLOR_PASS

#endif

#endif // FUR_SHELL_HLSLI
