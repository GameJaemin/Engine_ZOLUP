#if defined(OUTPUT_GBUFFER) || defined(OUTPUT_COLORID) || defined(OUTPUT_DEPTHONLY) || defined(OUTPUT_ID) || defined(OUTPUT_DEBUGMASK)
#error "defaultScreen_PS: Color 레이아웃만 지원"
#endif

#define REGISTERS_NO_BUILTIN_OBJECT
#define CTEX_2D_COUNT 1
#include "common/registers_draw.hlsli"
#include "common/screen.hlsli"


struct PSInput
{
    float4 Pos : SV_POSITION;
    float2 UV : TEXCOORD0;
    float4 Color : COLOR0;
};


float4 PSMain(PSInput input) : SV_TARGET
{
    const float4 tex = g_Tex[0].Sample(g_SamplerLinearClamp, input.UV);

    return tex * input.Color * obj_BlendColor;
}
