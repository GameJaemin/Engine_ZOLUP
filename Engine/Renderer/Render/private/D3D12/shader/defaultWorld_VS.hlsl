#include "common/registers_draw.hlsli"
#include "common/skinning.hlsli"


#if VERTEX_SKINNED
cbuffer BoneCB : OBJECT_CB(1)
{
    matrix obj_BoneTr[SKIN_BONE_MAX];
};
#endif


struct PSInput
{
    float4 position : SV_POSITION;
    float2 uv : TEXCOORD0;
    float3 normal : TEXCOORD1;
    float3 tangent : TEXCOORD2;
    float3 worldPos : TEXCOORD3;
};


#if VERTEX_SKINNED
PSInput VSMain(float4 position : POSITION, float2 uv : TEXCOORD,
                float3 normal : NORMAL, float3 tangent : TANGENT,
                uint4 boneIdx : BLENDINDICES, float4 boneWeight : BLENDWEIGHT)
#else
PSInput VSMain(float4 position : POSITION, float2 uv : TEXCOORD,
                float3 normal : NORMAL, float3 tangent : TANGENT)
#endif
{
    PSInput result;

    float3 posL = position.xyz;
    float3 nrmL = normal;
    float3 tanL = tangent;

#if VERTEX_SKINNED
    if (IsSkinned(boneWeight))
    {
        const matrix skin = SkinMatrix(obj_BoneTr[boneIdx.x], obj_BoneTr[boneIdx.y], obj_BoneTr[boneIdx.z], obj_BoneTr[boneIdx.w], boneWeight);

        posL = SkinPos(posL, skin);
        nrmL = SkinDir(nrmL, skin);
        tanL = SkinDir(tanL, skin);
    }
#endif

    float4 posW = mul(float4(posL, 1.0f), obj_W);
    result.position = mul(posW, g_VP);
    result.worldPos = posW.xyz;

    result.uv = uv;
    result.normal = mul(nrmL, (float3x3)obj_W);
    result.tangent = mul(tanL, (float3x3)obj_W);

    return result;
}
