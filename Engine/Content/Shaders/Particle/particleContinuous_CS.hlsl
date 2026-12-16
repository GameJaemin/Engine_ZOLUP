// 엔진 파티클 Continuous 계산 (PreCompute 액션): 죽은 칸이 sim_EmitRatio 비율로 계속 다시 태어남
// writes[0] = 입자 버퍼, 확장 칸 0 = DtB_ParticleSim, dispatchX = 버퍼 칸 수 / 64
// 렌더러 defaultParticle_CS 의 사본
#include "particleSim.hlsli"


RWStructuredBuffer<Particle> g_Particles : CS_WRITE_BUFFER(0);


[numthreads(PARTICLE_GROUP, 1, 1)]
void CSMain(uint3 threadId : SV_DispatchThreadID)
{
    Particle p = g_Particles[threadId.x];

    if (StepParticle(p, threadId.x))
    {
        g_Particles[threadId.x] = p;
        return;
    }

    // 칸마다 고정된 값이라 같은 칸은 늘 같은 결과: sim_EmitRatio 비율의 칸만 순환함
    uint slotSeed = threadId.x;

    if (Rand(slotSeed) >= sim_EmitRatio)
    {
        RestParticle(p);

        g_Particles[threadId.x] = p;
        return;
    }

    uint seed = SpawnSeed(threadId.x);

    // 처음 깨어나는 칸은 수명 중간에서 시작한 것처럼 기다려, 모든 칸이 한꺼번에 태어나지 않게 함
    if (p.lifeMax == 0.0f)
    {
        p.lifeMax = sim_LifeMax * Rand(seed);
        p.life = p.lifeMax;

        g_Particles[threadId.x] = p;
        return;
    }

    EmitParticle(p, seed, sim_EmitPos, sim_EmitDir, -1.0f);

    g_Particles[threadId.x] = p;
}
