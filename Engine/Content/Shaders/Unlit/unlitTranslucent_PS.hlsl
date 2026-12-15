// 언릿 뷰 모드의 반투명 PS: 기본 색 + 발광을 내고 알파는 재질 알파 그대로 (안개 없음)
#if defined(OUTPUT_GBUFFER) || defined(OUTPUT_COLORID) || defined(OUTPUT_DEPTHONLY) || defined(OUTPUT_ID)
#error "unlitTranslucent_PS: Color 레이아웃만 지원"
#endif

#include "unlit.hlsli"


float4 PSMain(PSInput input) : SV_TARGET
{
    float4 albedo; float3 emission;
    SampleUnlitSurface(input.uv, albedo, emission);

    return float4(albedo.rgb + emission, albedo.a);
}
