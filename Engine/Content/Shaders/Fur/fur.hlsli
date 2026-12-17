// 셸 퍼 공용: 털 설정 상수 배치 (C++ DtB_Fur 와 같은 순서), 털 방향 / 껍질 위치, 뭉치 단면 (뭉치 판정은 PS 전용이라 furShell.hlsli)
#ifndef FUR_HLSLI
#define FUR_HLSLI

#define FUR_GROUP 64

// 털 설정 (DtB_Fur, 머터리얼마다): 껍질 VS / PS 가 OBJECT_CB(2) 로 읽음. fur_ShadeColor 부터는 툰 명암 값 (plainToon_PS 도 같이 읽음)
#define FUR_PARAMS \
    float  fur_Length;          \
    uint   fur_ShellCount;      \
    float  fur_DensityU;        \
    float  fur_DensityV;        \
    float  fur_Thickness;       \
    float  fur_MinLength;       \
    float  fur_RootDarkness;    \
    float  fur_BendCurve;       \
    float3 fur_RootColor;       \
    float  fur_Body;            \
    float3 fur_TipColor;        \
    float  fur_TipSharp;        \
    float  fur_Scatter;         \
    float  fur_ColorJitter;     \
    float  fur_FineDensity;     \
    float  fur_FineVariation;   \
    uint   fur_Flags;           \
    float  fur_Wrap;            \
    float  fur_Pad0;            \
    float  fur_Pad1;            \
    float3 fur_ShadeColor;      \
    float  fur_ShadeStrength;   \
    float  fur_ShadeThreshold;  \
    float  fur_ShadeSoftness;   \
    float  fur_ShadeJitter;     \
    float  fur_EnvAmount;       \
    float  fur_RimStrength;     \
    float  fur_RimPower;        \
    float  fur_BackStrength;    \
    float  fur_BackPower;       \
    float  fur_SpecStrength;    \
    float  fur_Ambient;         \
    float  fur_Pad3;            \
    float  fur_Pad4;

// 털 시뮬 설정 (DtB_FurSim, 메쉬마다): 털 컴퓨트가 ACTION_EXT_CB(1) 로 읽음. sim_Length 는 그리는 쪽 fur_Length 와 같은 값
#define FUR_SIM_PARAMS \
    float  sim_Length;          \
    float  sim_Stiffness;       \
    float  sim_Damping;         \
    float  sim_Dt;              \
    float3 sim_Gravity;         \
    uint   sim_VertexCount;     \
    float3 sim_Comb;            \
    uint   sim_Reset;

// 털 마스크가 들어가는 texProp 칸 (C++ FUR_MAP_TEX_SLOT 과 같은 값). 기본 재질의 이미션 칸 자리: 0 ~ 2 는 디퓨즈 / 노멀 / ORM 그대로 둠
#define FUR_MAP_TEX 3

// fur_Flags 비트 (C++ FurFlag 와 같은 값)
#define FUR_FLAG_USE_MAP     1  // 털 마스크 (텍스처 FUR_MAP_TEX) 를 읽음. 꺼져 있으면 전부 털, 길이 배율 1
#define FUR_FLAG_TEX_BLEND   2  // 털 색에 베이스 텍스처 (텍스처 0) 를 곱함. 꺼져 있으면 털 색은 틴트만
#define FUR_FLAG_SHOW_MASK   4  // 확인용: 조명 없이 마스크 값을 그대로 출력
#define FUR_FLAG_UNLIT       8  // 언릿 뷰 모드: 조명 없이 털 색과 민둥 자리 기본 색만 출력 (SHOW_MASK 가 먼저)

// 껍질 VS 출력. 앞 셋 (position, uv, shell) 은 섀도우 VS 출력과 DepthOnly PS 입력이 같이 씀
struct FurPSInput
{
    float4 position : SV_POSITION;
    float2 uv : TEXCOORD0;
    float  shell : TEXCOORD1;
    float3 normal : TEXCOORD2;
    float3 worldPos : TEXCOORD3;
};

// 뭉치 판정 결과: 어느 뭉치 / 어느 잔털 자리인지 (색 흔들기 / 명암 경계 흔들기용)
//   centerUv = 뭉치 중심 uv, cover = 픽셀 자리의 마스크 값 (0 = 민둥)
struct FurHit
{
    uint   tuftSeed;
    uint   fineSeed;
    float2 centerUv;
    float  cover;
};


uint FurHash(uint x)
{
    x ^= x >> 16;
    x *= 0x7feb352dU;
    x ^= x >> 15;
    x *= 0x846ca68bU;
    x ^= x >> 16;
    return x;
}

float FurRand(uint seed)
{
    return (float)(seed >> 8) * (1.0f / 16777216.0f);
}

uint FurCellSeed(int2 cell, int2 wrapCount)
{
    const int2 wrapped = ((cell % wrapCount) + wrapCount) % wrapCount;
    return FurHash((uint)wrapped.x ^ FurHash((uint)wrapped.y + 0x9e3779b9U));
}

// 털이 쉴 때 뻗는 방향: 노멀 + 결 (comb = 물체 공간 방향 x 세기, 월드로 돌려서 더함). CS 의 쉬는 털끝 자리
float3 FurRestDir(float3 normalW, float3 comb, float3x3 world)
{
    const float strength = length(comb);

    if (strength <= 1e-5f)
        return normalW;

    return normalize(normalW + normalize(mul(comb, world)) * strength);
}

// 인스턴스 번호 -> 껍질 높이 (0 = 피부, 1 = 털끝)
// 인스턴스 0 = 피부, 1 부터는 바깥 겹 먼저 (1 = 털끝 ... 껍질 수 = 피부 바로 위): 안쪽 겹이 먼저 그려진 바깥 겹에 깊이 테스트로 걸러짐
// 인스턴스 1개만 그리면 피부만 (몸통 그림자용)
float FurShellHeight(uint instance, uint shellCount)
{
    if (instance == 0 || shellCount == 0)
        return 0.0f;

    const uint layer = shellCount + 1 - min(instance, shellCount + 1);

    return (float)layer / (float)shellCount;
}

// 껍질 높이 shell (0 = 피부, 1 = 털끝) 의 월드 위치
// 뿌리에서는 노멀로 서고, 노멀에서 벗어난 만큼 (결 + 스프링 = 털끝 - 곧게 선 끝) 을 shell ^ 곡선으로 휘어 들어감
// 곡선 1 = 곧게 기울어짐, 클수록 뿌리는 서 있다가 끝에서 꺾임 (지느러미처럼 휘는 끝)
float3 FurShellPos(float3 root, float3 normal, float3 tip, float shell, float furLength, float bendCurve)
{
    const float3 straightTip = root + normal * furLength;

    return root + normal * (furLength * shell) + (tip - straightTip) * pow(shell, max(bendCurve, 0.1f));
}

// 뭉치 단면 반지름 비율 (높이 비율 t = 0 뿌리 ~ 1 끝)
// (1 - t ^ body) ^ tipSharp: body 클수록 몸통이 끝까지 통통하게 버팀, tipSharp 클수록 끝이 오목하게 바늘처럼 빠짐
// body 2 / tipSharp 2 쯤 = 불꽃 / 지느러미 (아래 둥글고 끝 뾰족), tipSharp 1 = 끝이 둥글게 닫힘
float FurProfile(float t, float body, float tipSharp)
{
    return pow(saturate(1.0f - pow(t, max(body, 0.1f))), max(tipSharp, 0.1f));
}

#endif // FUR_HLSLI
