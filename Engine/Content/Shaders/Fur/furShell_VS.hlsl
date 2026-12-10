// 털 껍질 VS (Static 정점): 인스턴스 하나 = 껍질 한 겹 (0 = 피부, 1 ~ 껍질 수 = 털, 순서는 fur.hlsli FurShellHeight)
// 요청 instanceCount = 껍질 수 + 1. 털 메쉬 전용 (furSim_CS 가 채움): Tangent = 털끝 (월드), Color 는 안 읽음
// 칸 2 = 털 설정 DtB_Fur
#include "common/registers_draw.hlsli"
#include "fur.hlsli"

cbuffer FurCB : OBJECT_CB(2)
{
    FUR_PARAMS
};


FurPSInput VSMain(float4 position : POSITION, float2 uv : TEXCOORD,
                    float3 normal : NORMAL, float3 tangent : TANGENT, float4 color : COLOR,
                    uint instance : SV_InstanceID)
{
    FurPSInput result;

    const float shell = FurShellHeight(instance, fur_ShellCount);

    const float3 root = mul(float4(position.xyz, 1.0f), obj_W).xyz;
    const float3 n = normalize(mul(normal, (float3x3)obj_W));
    const float3 tip = tangent;

    const float3 posW = FurShellPos(root, n, tip, shell, fur_Length, fur_BendCurve);

    result.position = mul(float4(posW, 1.0f), g_VP);
    result.uv = uv;
    result.shell = shell;
    result.normal = n;
    result.worldPos = posW;

    return result;
}
