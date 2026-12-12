#include "common/registers_compute.hlsli"
#include "common/particle_sim.hlsli"


RWStructuredBuffer<Particle> g_Particles : CS_WRITE_BUFFER(0);


[numthreads(64, 1, 1)]
void CSMain(uint3 threadId : SV_DispatchThreadID)
{
    Particle p = g_Particles[threadId.x];

    if (StepParticle(p))
    {
        g_Particles[threadId.x] = p;
        return;
    }

    uint slotSeed = threadId.x;

    if (Rand(slotSeed) >= act_EmitRatio)
    {
        RestParticle(p);

        g_Particles[threadId.x] = p;
        return;
    }

    uint seed = SpawnSeed(threadId.x);

    if (p.lifeMax == 0.0f)
    {
        p.lifeMax = act_LifeMax * Rand(seed);
        p.life = p.lifeMax;

        g_Particles[threadId.x] = p;
        return;
    }

    EmitParticle(p, seed);

    g_Particles[threadId.x] = p;
}
