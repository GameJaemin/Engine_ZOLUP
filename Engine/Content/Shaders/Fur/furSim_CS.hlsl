// 털 컴퓨트 (PreCompute 액션): 정점을 스키닝하고, 정점마다 털끝 하나를 용수철로 뿌리에 매달아 한 프레임 진행
// reads[0] = 원본 버퍼 (스킨드 정점 그대로), writes[0] = 털 메쉬 버퍼, writes[1] = 일반 메쉬 버퍼 (둘 다 스태틱 정점 배치, 메쉬로 링크됨)
//   일반 메쉬: 스키닝만 한 정점 (defaultSkinning_CS 와 같은 결과)
//   털 메쉬: pos = 스키닝한 위치, normal = 스키닝한 노멀, tangent = 털끝 (월드), color.xyz = 털끝 속도 (월드). 지난 프레임 털끝 / 속도를 여기서 다시 읽음
// 확장 칸 0 = 물체 DataBox_Render3DGeneral (월드), 1 = 시뮬 설정 DtB_FurSim, 2 = 본 행렬 DataBox_Render3DOptional (가중치 없는 정점은 안 읽음)
// dispatchX = 버퍼 칸 수 / 64 (칸 수는 64 배수, 정점 수 밖의 스레드는 그냥 나감)
#include "common/registers_compute.hlsli"
#include "common/skinning.hlsli"
#include "fur.hlsli"

cbuffer ObjectCB : ACTION_EXT_CB(0)
{
    matrix ext_W;
};

cbuffer FurSimCB : ACTION_EXT_CB(1)
{
    FUR_SIM_PARAMS
};

cbuffer BoneCB : ACTION_EXT_CB(2)
{
    matrix ext_BoneTr[SKIN_BONE_MAX];
};

// 원본 버퍼: 스킨드 정점 (84B) 그대로. 털 자리 노멀이 갈려 있으면 (하드 엣지) 거기서 껍질이 벌어짐
StructuredBuffer<SkinnedVertex> g_Source : CS_READ_BUFFER(0);
RWStructuredBuffer<StaticVertex> g_Shell : CS_WRITE_BUFFER(0);
RWStructuredBuffer<StaticVertex> g_Plain : CS_WRITE_BUFFER(1);

// 프레임 시간을 잘게 나눠서 적분 (강성이 커도 안 터지게)
#define FUR_SUBSTEP (1.0f / 120.0f)
#define FUR_SUBSTEP_MAX 8

// 털끝이 표면 아래로 파고들지 않게: 노멀과의 코사인 하한
#define FUR_MIN_COS 0.2f


[numthreads(FUR_GROUP, 1, 1)]
void CSMain(uint3 id : SV_DispatchThreadID)
{
    const uint i = id.x;

    if (i >= sim_VertexCount)
        return;

    const SkinnedVertex src = g_Source[i];

    StaticVertex plain;
    plain.pos = src.pos;
    plain.uv = src.uv;
    plain.normal = src.normal;
    plain.tangent = src.tangent;
    plain.color = src.color;

    if (IsSkinned(src.boneWeight))
    {
        const uint4 boneIdx = UnpackBoneIdx(src.boneIdx01, src.boneIdx23);
        const matrix skin = SkinMatrix(ext_BoneTr[boneIdx.x], ext_BoneTr[boneIdx.y], ext_BoneTr[boneIdx.z], ext_BoneTr[boneIdx.w], src.boneWeight);

        plain.pos = SkinPos(src.pos, skin);
        plain.normal = SkinDir(src.normal, skin);
        plain.tangent = SkinDir(src.tangent, skin);
    }

    g_Plain[i] = plain;

    const float3 root = mul(float4(plain.pos, 1.0f), ext_W).xyz;
    const float3 normal = normalize(mul(plain.normal, (float3x3)ext_W));
    const float3 rest = root + FurRestDir(normal, sim_Comb, (float3x3)ext_W) * sim_Length;

    StaticVertex shell = g_Shell[i];

    float3 tip = shell.tangent;
    float3 vel = shell.color.xyz;

    // 처음 / 순간이동: 털끝을 쉬는 자리에 놓고 멈춤
    if (sim_Reset != 0)
    {
        tip = rest;
        vel = float3(0.0f, 0.0f, 0.0f);
    }
    else if (sim_Dt > 0.0f)
    {
        const uint steps = clamp((uint)ceil(sim_Dt / FUR_SUBSTEP), 1, FUR_SUBSTEP_MAX);
        const float h = sim_Dt / (float)steps;

        for (uint k = 0; k < steps; k++)
        {
            const float3 prev = tip;

            // 가속 = 강성 x (쉬는 자리 - 털끝) - 감쇠 x 속도 + 중력
            const float3 acc = sim_Stiffness * (rest - tip) - sim_Damping * vel + sim_Gravity;
            vel += acc * h;
            tip += vel * h;

            // 털 길이 유지 + 표면 위쪽으로만
            float3 dir = tip - root;
            const float d = length(dir);
            dir = d > 1e-6f ? dir / d : normal;

            const float c = dot(dir, normal);
            if (c < FUR_MIN_COS)
                dir = normalize(dir + normal * (FUR_MIN_COS - c));

            tip = root + dir * sim_Length;
            vel = (tip - prev) / h;
        }
    }

    shell.pos = plain.pos;
    shell.uv = plain.uv;
    shell.normal = plain.normal;
    shell.tangent = tip;
    shell.color = float4(vel, 0.0f);

    g_Shell[i] = shell;
}
