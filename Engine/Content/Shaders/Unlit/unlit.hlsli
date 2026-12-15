// 언릿 뷰 모드 공용: 조명 없이 기본 색과 발광만 읽는다 (VS = 기본 월드 VS)
//   텍스처 칸은 기본 재질 그대로: 0 베이스 컬러 (sRGB) / 3 이미션. 노멀 / ORM 은 읽지 않음
#include "common/registers_draw.hlsli"

struct PSInput
{
    float4 position : SV_POSITION;
    float2 uv : TEXCOORD0;
    float3 normal : TEXCOORD1;
    float3 tangent : TEXCOORD2;
    float3 worldPos : TEXCOORD3;
};

// albedo 는 텍스처 x obj_Col (알파 포함), emission 은 이미션 텍스처 x obj_Emission
void SampleUnlitSurface(float2 uv, out float4 albedo, out float3 emission)
{
    albedo = g_Tex[0].Sample(g_SamplerAnisoWrap, uv) * obj_Col;
    emission = g_Tex[3].Sample(g_SamplerAnisoWrap, uv).rgb * obj_Emission;
}
