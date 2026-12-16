// 엔진 파티클 계산 공용: 방출기 설정 상수 (C++ DtB_ParticleSim 과 같은 순서), 난수, 한 칸 진행, 방출
// 렌더러 기본 파티클 (Engine/Renderer 의 common/particle_sim.hlsli) 의 사본에서 시작함. 계산식은 같고 상수만 이름 있는 칸으로 받음
#ifndef ENGINE_PARTICLE_SIM_HLSLI
#define ENGINE_PARTICLE_SIM_HLSLI

#include "common/registers_compute.hlsli"
#include "particle.hlsli"

// 방출기 설정 (DtB_ParticleSim, 방출기마다): 두 계산 셰이더가 ACTION_EXT_CB(0) 로 읽음
cbuffer ParticleSimCB : ACTION_EXT_CB(0)
{
    float  sim_Dt;              // 이번에 진행할 시간 (초)
    float  sim_Time;            // 난수 씨앗, 프레임마다 달라지기만 하면 됨
    float  sim_EmitRatio;       // Continuous 만: 버퍼 칸 중 다시 태어나는 비율 (0 = 방출 멈춤)
    uint   sim_Shape;           // 0 = Cone, 1 = Sphere, 2 = Box (C++ ParticleEmitShape)

    float3 sim_EmitPos;         // 방출기 월드 위치. Continuous 및 지연 출생 위치를 따라가는 Burst 에서 읽음
    float  sim_ConeAngle;       // 축에서 벌어지는 최대 각도 (라디안), Cone 용

    float3 sim_EmitDir;         // Continuous 만: 방출 방향. Burst 는 출생 표의 방향을 씀
    float  sim_Drag;            // 초당 속도가 줄어드는 비율

    float3 sim_ShapeSize;       // Sphere: x = 반지름 / Box: 반 변 길이
    uint   sim_SpawnCount;      // Burst 만: 이번 프레임에 태어날 개수

    float3 sim_Accel;           // 가속도 (중력 포함)
    float  sim_SizeEnd;         // 수명이 끝날 때의 크기 배율

    float  sim_SpeedMin;
    float  sim_SpeedMax;
    float  sim_LifeMin;
    float  sim_LifeMax;

    float  sim_SizeMin;
    float  sim_SizeMax;
    float  sim_BrightnessScaleMin;  // 입자마다 고르는 밝기 배율 범위 (0~1)
    float  sim_BrightnessScaleMax;

    float3 sim_ColorStart;      // 태어날 때의 HDR 색
    float  sim_BurstBrightness; // 이번에 태어나는 입자의 밝기에 곱하는 Burst 배율 (Continuous 는 1)

    float3 sim_ColorEnd;        // 수명이 끝날 때의 HDR 색
    float  sim_StreakTaperStart;    // 꼬리를 줄이기 시작하는 나이 비율 (0~1), 1 이면 줄이지 않음

    float  sim_StreakScaleMin;      // 입자마다 고르는 꼬리 배율 (초) 범위, Billboard 면 0
    float  sim_StreakScaleMax;
    uint   sim_AtlasColumns;        // 아틀라스 열과 행 수 (1 이상), 1 x 1 이면 텍스처 전체
    uint   sim_AtlasRows;
    float  sim_StreakRevealDuration; // 꼬리가 펼쳐지는 시간 (초), 0이면 즉시 표시
    float3 sim_ScaleAxisX;          // 방출기 스케일 행렬의 X, Y, Z 행 (행 벡터 규칙, 스케일 1이면 단위 행렬)

    float3 sim_ScaleAxisY;
    float  sim_SizeScale;           // 입자 크기 배율 (월드 스케일 세 축 절댓값의 최댓값)

    float3 sim_ScaleAxisZ;
    uint   sim_BurstFollowEmitterUntilBirth;
    float  sim_HorizontalTurbulenceAcceleration; // 월드 XZ 가속도 상한 (cm/s^2)
    float  sim_SizeGrowDuration; // 폭과 꼬리가 0에서 자라는 시간 (초)
    float  sim_FloorBounceHeight; // 월드 Y 높이 (cm)
    float  sim_FloorBounceRestitution; // 접촉마다 되돌리는 수직 속도 비율 (0~1), 0이면 닿자마자 눕음

    uint   sim_FloorBounceEnabled;  // 1이면 평면 충돌 사용
    float  sim_FloorBounceFriction; // 바닥에 누운 입자의 수평 속도가 초당 줄어드는 비율
    float2 sim_FloorBouncePad;
};


uint Hash(uint x)
{
    x ^= x >> 16;
    x *= 0x7feb352dU;
    x ^= x >> 15;
    x *= 0x846ca68bU;
    x ^= x >> 16;
    return x;
}

float Rand(inout uint seed)
{
    seed = Hash(seed);
    return (float)(seed >> 8) * (1.0f / 16777216.0f);
}

float3 RandDirection(inout uint seed)
{
    const float z = 1.0f - 2.0f * Rand(seed);
    const float r = sqrt(max(1.0f - z * z, 0.0f));
    const float angle = Rand(seed) * 6.2831853f;

    return float3(cos(angle) * r, sin(angle) * r, z);
}

float3 RandCone(float3 axis, float halfAngle, inout uint seed)
{
    const float3 helper = abs(axis.y) < 0.99f ? float3(0.0f, 1.0f, 0.0f) : float3(1.0f, 0.0f, 0.0f);
    const float3 side0 = normalize(cross(helper, axis));
    const float3 side1 = cross(axis, side0);

    const float tilt = Rand(seed) * halfAngle;
    const float spin = Rand(seed) * 6.2831853f;

    return axis * cos(tilt) + (side0 * cos(spin) + side1 * sin(spin)) * sin(tilt);
}

// 스케일 1 기준의 오프셋, 속도, 가속도 (월드) 를 방출기 축 방향으로 늘임
float3 ScaleByEmitter(float3 value)
{
    return value.x * sim_ScaleAxisX + value.y * sim_ScaleAxisY + value.z * sim_ScaleAxisZ;
}

// 칸 번호와 시간으로 섞어 같은 칸도 프레임마다 다른 값을 받음
uint SpawnSeed(uint slot)
{
    return Hash(slot) ^ Hash(asuint(sim_Time));
}

float2 HorizontalTurbulenceDirection(uint seed)
{
    const float angle = Rand(seed) * 6.2831853f;
    return float2(cos(angle), sin(angle));
}

// 살아 있는 칸을 sim_Dt 만큼 진행. 이번에 수명이 끝났거나 이미 죽은 칸이면 false
// 출생 지연 중 (life > lifeMax) 이면 움직이지 않고, 지연이 끝난 프레임에는 남은 시간만큼만 움직임
bool StepParticle(inout Particle p, uint slot)
{
    const float wait = max(p.life - p.lifeMax, 0.0f);    // 이번 프레임 시작 때 남은 지연 (초)
    p.life -= sim_Dt;

    if (p.life <= 0.0f)
        return false;

    if (p.life > p.lifeMax)
        return true;                                     // 아직 기다림, 크기 0 그대로

    // 기다림이 끝나는 프레임에만 오프셋을 월드 위치로 바꾼다.
    if (sim_BurstFollowEmitterUntilBirth != 0 && wait > 0.0f)
        p.pos += sim_EmitPos;

    const float dt = max(sim_Dt - wait, 0.0f);           // 지연이 끝난 뒤 실제로 움직인 시간
    const float elapsed = max(0.0f, p.lifeMax - p.life);
    p.vel += ScaleByEmitter(sim_Accel) * dt;
    [branch]
    if (sim_HorizontalTurbulenceAcceleration > 0.0f)
    {
        // 같은 입자는 프레임마다 난수를 다시 뽑지 않고 0.2초 간격의 방향 사이를 보간한다.
        const uint seed = Hash(slot) ^ Hash(asuint(p.lifeMax));
        const float sampleTime = elapsed * 5.0f + ((float)(seed >> 8) * (1.0f / 16777216.0f));
        const uint sampleIndex = (uint)floor(sampleTime);
        const float weight = smoothstep(0.0f, 1.0f, frac(sampleTime));
        const float2 current = HorizontalTurbulenceDirection(seed + sampleIndex);
        const float2 next = HorizontalTurbulenceDirection(seed + sampleIndex + 1u);
        p.vel.xz += lerp(current, next, weight) * (sim_HorizontalTurbulenceAcceleration * dt);
    }
    p.vel *= saturate(1.0f - sim_Drag * dt);
    float3 nextPosition = p.pos + p.vel * dt;
    [branch]
    if (sim_FloorBounceEnabled != 0u)
    {
        if (p.floorResting != 0u)
        {
            // 바닥에 누운 입자는 높이를 고정하고 수평으로만 미끄러지며 마찰로 느려진다.
            p.vel.y = 0.0f;
            p.vel.xz *= saturate(1.0f - sim_FloorBounceFriction * dt);
            nextPosition = float3(p.pos.x + p.vel.x * dt, sim_FloorBounceHeight, p.pos.z + p.vel.z * dt);
        }
        else if (p.pos.y >= sim_FloorBounceHeight && nextPosition.y <= sim_FloorBounceHeight && nextPosition.y < p.pos.y)
        {
            // 이번 이동 구간에서 평면에 닿고 남은 시간만 위쪽으로 이동한다.
            const float hitFraction = (p.pos.y - sim_FloorBounceHeight) / (p.pos.y - nextPosition.y);
            const float reboundSpeed = -p.vel.y * sim_FloorBounceRestitution;
            // 한 프레임 동안 중력이 더하는 속도보다 작게 튀면 다음 프레임에 바로 다시 닿으므로 눕힌다.
            const float restSpeed = abs(ScaleByEmitter(sim_Accel).y) * dt;
            if (reboundSpeed <= restSpeed)
            {
                p.vel.y = 0.0f;
                nextPosition.y = sim_FloorBounceHeight;
                p.floorResting = 1u;
            }
            else
            {
                p.vel.y = reboundSpeed;
                nextPosition.y = sim_FloorBounceHeight + reboundSpeed * (1.0f - hitFraction) * dt;
            }
        }
    }
    p.pos = nextPosition;

    const float age = 1.0f - p.life / p.lifeMax;
    const float fadeAge = p.streakRevealDuration > 0.0f
        ? saturate((elapsed - p.streakRevealDuration) / max(0.001f, p.lifeMax - p.streakRevealDuration))
        : age;
    p.color = float4(lerp(sim_ColorStart, sim_ColorEnd, fadeAge) * p.brightness, 1.0f);
    float growth = 1.0f;
    float sizeAge = age;
    // 설정을 바꾼 뒤에도 기존 수명으로 태어난 입자가 남을 수 있다.
    const float growDuration = min(sim_SizeGrowDuration, p.lifeMax * 0.999f);
    if (growDuration > 0.0f)
    {
        growth = smoothstep(0.0f, growDuration, elapsed);
        sizeAge = saturate((elapsed - growDuration) / (p.lifeMax - growDuration));
    }
    p.size = p.sizeBirth * growth * lerp(1.0f, sim_SizeEnd, sizeAge);
    // taperStart 가 1 이면 smoothstep 의 두 끝이 같아 0 으로 나누므로 따로 처리
    const float taper = sim_StreakTaperStart < 1.0f ? 1.0f - smoothstep(sim_StreakTaperStart, 1.0f, age) : 1.0f;
    p.streak = p.streakBirth * growth * taper;

    return true;
}

// 죽은 채로 두는 칸은 크기 0 으로 그려지지 않게 함
void RestParticle(inout Particle p)
{
    p.size = 0.0f;
}

// origin 에서 axis 를 축으로 방출 모양에 따라 태어나게 함. axis 가 0 이면 위쪽 (+Y)
// speedLifeT 가 0 이상이면 속력과 수명을 그 위치로 함께 정하고, 음수면 따로 무작위로 고름
void EmitParticle(inout Particle p, inout uint seed, float3 origin, float3 emitAxis, float speedLifeT)
{
    const float3 axis = dot(emitAxis, emitAxis) > 0.0f ? normalize(emitAxis) : float3(0.0f, 1.0f, 0.0f);

    float3 pos = origin;
    float3 dir = axis;

    if (sim_Shape == 0)
    {
        dir = RandCone(axis, sim_ConeAngle, seed);
    }
    else if (sim_Shape == 1)
    {
        dir = RandDirection(seed);
        pos += ScaleByEmitter(dir * sim_ShapeSize.x * pow(Rand(seed), 1.0f / 3.0f));
    }
    else
    {
        const float ox = Rand(seed) * 2.0f - 1.0f;
        const float oy = Rand(seed) * 2.0f - 1.0f;
        const float oz = Rand(seed) * 2.0f - 1.0f;
        pos += ScaleByEmitter(float3(ox, oy, oz) * sim_ShapeSize);
    }

    p.pos = pos;
    const float speedT = speedLifeT >= 0.0f ? speedLifeT : Rand(seed);
    const float lifeT = speedLifeT >= 0.0f ? speedLifeT : Rand(seed);
    p.vel = ScaleByEmitter(dir) * lerp(sim_SpeedMin, sim_SpeedMax, speedT);
    p.lifeMax = lerp(sim_LifeMin, sim_LifeMax, lifeT);
    p.life = p.lifeMax;
    p.floorResting = 0u;
    p.sizeBirth = lerp(sim_SizeMin, sim_SizeMax, Rand(seed)) * sim_SizeScale;
    p.size = sim_SizeGrowDuration > 0.0f ? 0.0f : p.sizeBirth;
    // 기존 값의 난수 뒤에서 뽑아, 밝기 범위를 쓰지 않는 효과의 다른 값은 그대로임
    p.brightness = lerp(sim_BrightnessScaleMin, sim_BrightnessScaleMax, Rand(seed)) * sim_BurstBrightness;
    p.color = float4(sim_ColorStart * p.brightness, 1.0f);
    // 밝기 뒤에서 뽑아 앞 값들은 그대로임
    p.streakBirth = lerp(sim_StreakScaleMin, sim_StreakScaleMax, Rand(seed));
    p.streak = sim_SizeGrowDuration > 0.0f ? 0.0f : p.streakBirth;
    p.streakRevealDuration = sim_StreakRevealDuration;
    // 꼬리 배율 뒤에서 뽑아 앞 값들은 그대로임. Rand 가 1 에 아주 가까워도 칸 안에 들게 줄임
    const uint cellCount = sim_AtlasColumns * sim_AtlasRows;
    p.atlasCell = min(uint(Rand(seed) * cellCount), cellCount - 1);
    p.atlasGrid = sim_AtlasColumns | (sim_AtlasRows << 16);
}

#endif
