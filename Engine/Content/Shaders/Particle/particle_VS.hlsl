// 엔진 파티클 그리기 VS: 사각형 메쉬를 입자 수만큼 인스턴스로 그림. 인스턴스 번호 = 입자 버퍼 칸 번호
// 입자 버퍼는 그리기 요청의 칸 2 (bufferId) 로 옴. 카메라를 향한 사각형 (뷰 공간에서 펼침)
// 꼬리 (streak) 모드면 화면 평면 속도 방향으로 놓고 앞끝을 입자 위치에 둠 (텍스처 앞끝은 u = 1)
// 렌더러 defaultParticle_VS 의 사본에서 시작
#define REGISTERS_NO_BUILTIN_OBJECT
#include "common/registers_draw.hlsli"
#include "particle.hlsli"


StructuredBuffer<Particle> g_Particles : DRAW_BUFFER(2);


ParticlePSInput VSMain(float4 position : POSITION, uint instanceId : SV_InstanceID)
{
    const Particle p = g_Particles[instanceId];

    float4 posV = mul(float4(p.pos, 1.0f), g_V);

    // 화면 평면 (뷰 공간 xy) 속도
    const float2 velV = mul(float4(p.vel, 0.0f), g_V).xy;
    const float speedV = length(velV);

    // 꼬리 모드 (streak > 0) 이고 화면에서 움직이면 날아가는 방향으로 놓음. 앞끝이 입자 위치
    if (p.streak > 0.0f && speedV > 1e-4f)
    {
        const float2 axis = velV / speedV;
        const float2 side = float2(-axis.y, axis.x);
        const float tail = speedV * p.streak;           // 꼬리 길이 (cm). taper 로 0 까지 줄어듦
        // x 가 -1 이면 꼬리 끝, +1 이면 입자 위치. 폭은 양옆으로 size
        posV.xy += axis * ((position.x * 0.5f - 0.5f) * tail) + side * (position.y * p.size);
    }
    else
    {
        posV.xy += position.xy * p.size;                // 둥근 점, 또는 화면에서 거의 멈춘 꼬리
    }

    ParticlePSInput result;
    result.Pos = mul(posV, g_P);
    result.Local = position.xy;
    result.Color = p.color.rgb;
    result.CenterW = p.pos;
    result.Atlas = uint2(p.atlasCell, p.atlasGrid);
    const float elapsed = max(0.0f, p.lifeMax - p.life);
    result.StreakReveal = p.streakRevealDuration > 0.0f
        ? lerp(0.18f, 1.05f, smoothstep(0.0f, p.streakRevealDuration, elapsed))
        : 1.05f;

    return result;
}
