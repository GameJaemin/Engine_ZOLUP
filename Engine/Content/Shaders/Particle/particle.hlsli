// 엔진 파티클 공용: 입자 하나의 배치 (C++ ParticleRendering::ParticleStride 와 같은 84바이트), VS 가 PS 로 넘기는 값
// 렌더러 기본 파티클 (Engine/Renderer 의 common/particle.hlsli) 의 사본에서 시작함. 렌더러 쪽은 고치지 않고 여기서 바꿈
#ifndef ENGINE_PARTICLE_HLSLI
#define ENGINE_PARTICLE_HLSLI

#define PARTICLE_GROUP 64

struct Particle
{
    float3 pos;         // 월드 위치
    float  life;        // 남은 수명 (초), 0 이하면 죽은 칸
    float3 vel;         // 초당 이동량
    float  lifeMax;     // 태어날 때의 수명 (초), 0 이면 한 번도 태어나지 않은 칸
    float4 color;       // HDR 색 (a 는 1), brightness 를 곱한 값
    float  size;        // 지금 크기 (사각형 반 변 길이), 0 이면 그려도 안 보임
    float  sizeBirth;   // 태어날 때의 크기
    float  brightness;  // 태어날 때 고른 밝기 배율 (입자별 범위 * Burst 배율)
    float  streak;      // 지금 꼬리 배율 (초), 꼬리 줄이기를 반영한 값. 0 이면 둥근 점
    float  streakBirth; // 태어날 때 고른 꼬리 배율 (초)
    uint   atlasCell;   // 고른 아틀라스 칸 번호 (0 부터, 왼쪽 위에서 행 우선)
    uint   atlasGrid;   // 열 | (행 << 16), 1 x 1 이면 텍스처 전체
    float  streakRevealDuration; // 꼬리가 펼쳐지는 시간 (초), 0이면 즉시 표시
    uint   floorResting; // 1이면 충돌 평면에 누워 수평으로만 움직임. 태어날 때 0
};

// Burst 입자 하나의 출생 값 (C++ ParticleRendering::ParticleBirth 와 같은 48바이트). Burst 계산이 번호표 번호로 한 줄씩 읽음
struct ParticleBirth
{
    float3 position;    // 출발 위치 (월드)
    float  delay;       // 출생 지연 (초), 0 이면 바로. 지연 동안 크기 0 으로 기다림
    float3 direction;   // 방출 축 (정규화)
    float  speedLifeT;  // 속력과 수명의 위치 (0~1), 음수면 따로 무작위
    int    atlasCell;   // 아틀라스 칸 번호, -1 이면 무작위
    float  horizontalSpeedMax; // 월드 XZ 초기 속도에 더할 값의 상한 (cm/s)
    float2 pad;
};

// VS 출력이자 두 PS 의 입력. VS 와 PS 가 각자 선언하면 레지스터 배치가 어긋날 수 있어 이 하나만 씀
struct ParticlePSInput
{
    float4 Pos : SV_POSITION;
    float2 Local : TEXCOORD0;                   // 사각형 안 위치 (-1~1)
    float3 Color : TEXCOORD1;
    nointerpolation float3 CenterW : TEXCOORD2; // 입자 중심 (월드), Lit PS 의 조명 계산 위치
    nointerpolation uint2 Atlas : TEXCOORD3;    // x 칸 번호, y 열 | (행 << 16)
    nointerpolation float StreakReveal : TEXCOORD4; // 앞끝부터 드러난 범위
};

// 사각형 로컬 +X가 진행 방향이다. 펼쳐지는 경계만 부드럽게 처리한다.
float StreakRevealCoverage(ParticlePSInput input)
{
    const float fromTip = 0.5f * (1.0f - input.Local.x);
    return 1.0f - smoothstep(input.StreakReveal - 0.04f, input.StreakReveal + 0.04f, fromTip);
}

// 입자 텍스처를 읽음. atlas.y 의 열 x 행이 1 x 1 이면 텍스처 전체 (밉 사용)
// 그 밖에는 atlas.x 칸만, 이웃 칸이 섞이지 않게 반 텍셀 안쪽에서 원본 밉으로 읽음
float4 SampleParticleTexture(Texture2D tex, SamplerState samp, float2 local, uint2 atlas, float2 texSize)
{
    const float2 uv = float2(local.x * 0.5f + 0.5f, 0.5f - local.y * 0.5f);
    const uint2 grid = uint2(atlas.y & 0xFFFF, atlas.y >> 16);
    if (grid.x * grid.y <= 1)
        return tex.Sample(samp, uv);

    const float2 cell = float2(atlas.x % grid.x, atlas.x / grid.x);
    const float2 cellSize = texSize / float2(grid);
    const float2 atlasUV = (cell * cellSize + 0.5f + saturate(uv) * (cellSize - 1.0f)) / texSize;
    return tex.SampleLevel(samp, atlasUV, 0.0f);
}

#endif
