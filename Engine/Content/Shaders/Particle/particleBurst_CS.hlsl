// 엔진 파티클 Burst 계산 (PreCompute 액션): 이 프레임에 죽은 칸 중 번호표를 먼저 받은 sim_SpawnCount 개만 태어남
// writes[0] = 입자 버퍼, writes[1] = 번호표 버퍼 (정수 하나, 쏘는 프레임에 C++ 가 0 으로 되돌림)
// reads[0] = 출생 표 (번호표 번호마다 한 줄, 쏘는 프레임에 C++ 가 덮어씀), 확장 칸 0 = DtB_ParticleSim, dispatchX = 버퍼 칸 수 / 64
// 렌더러 defaultParticleBurst_CS 의 사본. 번호표는 방출기마다 따로라 늘 0 번 칸만 씀
#include "particleSim.hlsli"


RWStructuredBuffer<Particle> g_Particles : CS_WRITE_BUFFER(0);
RWStructuredBuffer<uint> g_Counters : CS_WRITE_BUFFER(1);
StructuredBuffer<ParticleBirth> g_Births : CS_READ_BUFFER(0);


[numthreads(PARTICLE_GROUP, 1, 1)]
void CSMain(uint3 threadId : SV_DispatchThreadID)
{
    Particle p = g_Particles[threadId.x];

    if (StepParticle(p, threadId.x))
    {
        g_Particles[threadId.x] = p;
        return;
    }

    const uint spawnCount = sim_SpawnCount;
    uint ticket = spawnCount;

    if (spawnCount > 0)
        InterlockedAdd(g_Counters[0], 1, ticket);

    if (ticket >= spawnCount)
    {
        RestParticle(p);

        g_Particles[threadId.x] = p;
        return;
    }

    // ticket 은 sim_SpawnCount 보다 작고 표는 버퍼 칸 수만큼 있어 넘지 않음
    const ParticleBirth birth = g_Births[ticket];

    uint seed = SpawnSeed(threadId.x);
    EmitParticle(p, seed, birth.position, birth.direction, birth.speedLifeT);
    if (birth.horizontalSpeedMax > 0.0f)
    {
        const float extraSpeed = Rand(seed) * birth.horizontalSpeedMax;
        const float horizontalSpeed = length(p.vel.xz);
        if (horizontalSpeed > 1e-4f)
        {
            p.vel.xz += p.vel.xz * (extraSpeed / horizontalSpeed);
        }
        else
        {
            const float angle = Rand(seed) * 6.2831853f;
            p.vel.xz += float2(cos(angle), sin(angle)) * extraSpeed;
        }
    }
    // CPU 가 섞어 정한 칸이 있으면 그 칸. 같은 프레임의 같은 설정으로 만들어 칸 수보다 작음
    if (birth.atlasCell >= 0)
        p.atlasCell = uint(birth.atlasCell);

    // 지연 동안 남은 수명이 lifeMax 보다 커서 StepParticle 이 기다리게 함. 크기 0 이라 보이지 않음
    if (birth.delay > 0.0f)
    {
        p.life += birth.delay;
        p.size = 0.0f;
        if (sim_BurstFollowEmitterUntilBirth != 0)
            p.pos -= sim_EmitPos;
    }

    g_Particles[threadId.x] = p;
}
