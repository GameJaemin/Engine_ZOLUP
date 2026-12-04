#include "common/registers_compute.hlsli"
#include "common/skinning.hlsli"

cbuffer BoneCB : ACTION_DATA_CB
{
    matrix act_BoneTr[SKIN_BONE_MAX];
};

StructuredBuffer<SkinnedVertex>  g_Src : CS_READ_BUFFER(0);
RWStructuredBuffer<StaticVertex> g_Dst : CS_WRITE_BUFFER(0);


[numthreads(64, 1, 1)]
void CSMain(uint3 threadId : SV_DispatchThreadID)
{
    const SkinnedVertex src = g_Src[threadId.x];

    StaticVertex dst;
    dst.pos = src.pos;
    dst.uv = src.uv;
    dst.normal = src.normal;
    dst.tangent = src.tangent;
    dst.color = src.color;

    if (IsSkinned(src.boneWeight))
    {
        const uint4 boneIdx = UnpackBoneIdx(src.boneIdx01, src.boneIdx23);
        const matrix skin = SkinMatrix(act_BoneTr[boneIdx.x], act_BoneTr[boneIdx.y], act_BoneTr[boneIdx.z], act_BoneTr[boneIdx.w], src.boneWeight);

        dst.pos = SkinPos(src.pos, skin);
        dst.normal = SkinDir(src.normal, skin);
        dst.tangent = SkinDir(src.tangent, skin);
    }

    g_Dst[threadId.x] = dst;
}
