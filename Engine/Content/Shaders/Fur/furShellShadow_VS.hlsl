// 털 껍질 섀도우 VS: 껍질 VS 와 같은 위치, 행렬만 조명 시점 (액션 데이터 = DataBox_RenderShadowView)
#include "common/registers_draw.hlsli"
#include "fur.hlsli"

cbuffer ShadowViewCB : ACTION_DATA_CB
{
    matrix act_LightVP;
};

cbuffer FurCB : OBJECT_CB(2)
{
    FUR_PARAMS
};


struct FurDepthInput
{
    float4 position : SV_POSITION;
    float2 uv : TEXCOORD0;
    float  shell : TEXCOORD1;
};


FurDepthInput VSMain(float4 position : POSITION, float2 uv : TEXCOORD,
                        float3 normal : NORMAL, float3 tangent : TANGENT, float4 color : COLOR,
                        uint instance : SV_InstanceID)
{
    FurDepthInput result;

    const float shell = FurShellHeight(instance, fur_ShellCount);

    const float3 root = mul(float4(position.xyz, 1.0f), obj_W).xyz;
    const float3 n = normalize(mul(normal, (float3x3)obj_W));
    const float3 tip = tangent;

    const float3 posW = FurShellPos(root, n, tip, shell, fur_Length, fur_BendCurve);

    result.position = mul(float4(posW, 1.0f), act_LightVP);
    result.uv = uv;
    result.shell = shell;

    return result;
}
