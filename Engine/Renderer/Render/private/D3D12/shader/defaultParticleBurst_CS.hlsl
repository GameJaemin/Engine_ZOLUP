#include "common/registers_compute.hlsli"
#include "common/particle_sim.hlsli"


RWStructuredBuffer<Particle> g_Particles : CS_WRITE_BUFFER(0);
RWStructuredBuffer<uint> g_Counters : CS_WRITE_BUFFER(1);


[numthreads(64, 1, 1)]
void CSMain(uint3 threadId : SV_DispatchThreadID)
{
    Particle p = g_Particles[threadId.x];

    if (StepParticle(p))
    {
        g_Particles[threadId.x] = p;
        return;
    }

    const uint spawnCount = (uint)max(act_SpawnCount, 0.0f);
    uint ticket = spawnCount;

    if (spawnCount > 0)
        InterlockedAdd(g_Counters[(uint)act_CounterIndex], 1, ticket);

    if (ticket >= spawnCount)
    {
        RestParticle(p);

        g_Particles[threadId.x] = p;
        return;
    }

    uint seed = SpawnSeed(threadId.x);
    EmitParticle(p, seed);

    g_Particles[threadId.x] = p;
}
