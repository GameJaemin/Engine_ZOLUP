// 모니터 화면 영상 공통 본문. 베이스 컬러 텍스처를 VIDEO_COLS x VIDEO_ROWS 칸 시트로 보고,
// 프레임 번호는 ScreenVideoComponent가 재질 roughness(obj_Rough)에 넣어 준다(에디터에서는 0 = 첫 프레임).
// 조명 없이 텍스처 색을 그대로 낸다(화면이 스스로 빛나는 느낌). 이 파일을 포함하기 전에 VIDEO_COLS, VIDEO_ROWS, VIDEO_FRAMES를 정의한다.
#include "common/registers_draw.hlsli"

struct PSInput
{
    float4 position : SV_POSITION;
    float2 uv : TEXCOORD0;
    float3 normal : TEXCOORD1;
    float3 tangent : TEXCOORD2;
    float3 worldPos : TEXCOORD3;
};

float4 SampleScreen(float2 uv)
{
    const float frame = clamp(floor(obj_Rough + 0.5f), 0.0f, VIDEO_FRAMES - 1.0f);
    const float col = fmod(frame, VIDEO_COLS);
    const float row = floor(frame / VIDEO_COLS);
    // 칸 경계에서 옆 프레임이 번지지 않게 칸 안쪽으로 살짝 줄인다.
    const float2 cell = clamp(frac(uv), 0.004f, 0.996f);
    const float2 atlasUV = float2((col + cell.x) / VIDEO_COLS, (row + cell.y) / VIDEO_ROWS);
    return float4(g_Tex[0].SampleLevel(g_SamplerLinearClamp, atlasUV, 0).rgb * obj_Col.rgb, 1.0f);
}

#if defined(OUTPUT_DEPTHONLY)

void PSMain(float4 position : SV_POSITION, float2 uv : TEXCOORD0)
{
}

#elif defined(OUTPUT_GBUFFER)

struct PSOutput
{
    float4 albedo   : SV_TARGET0;
    float4 normal   : SV_TARGET1;
    float4 orm      : SV_TARGET2;
    float4 emission : SV_TARGET3;
};

PSOutput PSMain(PSInput input)
{
    const float4 c = SampleScreen(input.uv);
    PSOutput o;
    o.albedo   = float4(0.0f, 0.0f, 0.0f, 0.0f);
    o.normal   = float4(normalize(input.normal) * 0.5f + 0.5f, 0.0f);
    o.orm      = float4(1.0f, 1.0f, 0.0f, 0.0f);
    o.emission = float4(c.rgb, 0.0f);
    return o;
}

#else

float4 PSMain(PSInput input) : SV_TARGET
{
    return float4(SampleScreen(input.uv).rgb, 1.0f);
}

#endif
