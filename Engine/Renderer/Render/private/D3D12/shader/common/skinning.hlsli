// 스키닝 (본 4개 가중 합): 레지스터 선언이 없는 파일이라 registers_draw.hlsli / registers_compute.hlsli 어느 쪽과도 같이 include 가능
// 본 행렬 배열은 쓰는 쪽이 자기 칸에 선언 (DataBox_Render3DOptional 이 그 칸에 올 때). 예) cbuffer BoneCB : OBJECT_CB(1) { matrix obj_BoneTr[SKIN_BONE_MAX]; };
// 컴퓨트는 같은 모양으로 ACTION_DATA_CB 나 ACTION_EXT_CB(k) 에
#ifndef SKINNING_HLSLI
#define SKINNING_HLSLI

#define SKIN_BONE_MAX 512   // C++ SKIN_BONE_MAX (DataHub_Types.h) 와 같은 값 = DataBox_Render3DOptional 의 행렬 수

// C++ VertexSkinned 와 같은 배치 (84B): 정점을 구조버퍼로 읽는 컴퓨트용
struct SkinnedVertex
{
    float3 pos;
    float2 uv;
    float3 normal;
    float3 tangent;
    float4 color;
    uint   boneIdx01;   // C++ uint16[4] 의 앞 둘: 아래 16비트 = 0번, 위 16비트 = 1번 (UnpackBoneIdx 로 풀기)
    uint   boneIdx23;
    float4 boneWeight;
};

// C++ VertexStatic 과 같은 배치 (60B)
struct StaticVertex
{
    float3 pos;
    float2 uv;
    float3 normal;
    float3 tangent;
    float4 color;
};

// 구조버퍼로 읽은 본 인덱스 풀기 (VS 입력 BLENDINDICES 는 이미 uint4 라 필요 없음)
uint4 UnpackBoneIdx(uint idx01, uint idx23)
{
    return uint4(idx01 & 0xFFFF, idx01 >> 16, idx23 & 0xFFFF, idx23 >> 16);
}

// 가중치 합이 0 인 정점 (본에 안 붙은 정점) 은 스킨하지 않고 그대로 씀
bool IsSkinned(float4 w)
{
    return w.x + w.y + w.z + w.w > 0.0f;
}

// 본 4개 행렬의 가중 합. 예) SkinMatrix(obj_BoneTr[i.x], obj_BoneTr[i.y], obj_BoneTr[i.z], obj_BoneTr[i.w], w)
matrix SkinMatrix(matrix b0, matrix b1, matrix b2, matrix b3, float4 w)
{
    return w.x * b0 + w.y * b1 + w.z * b2 + w.w * b3;
}

// 위치는 이동까지, 방향 (노멀 / 탄젠트) 은 3x3 만. 정규화는 안 함
float3 SkinPos(float3 p, matrix skin)
{
    return mul(float4(p, 1.0f), skin).xyz;
}

float3 SkinDir(float3 d, matrix skin)
{
    return mul(d, (float3x3)skin);
}

#endif
