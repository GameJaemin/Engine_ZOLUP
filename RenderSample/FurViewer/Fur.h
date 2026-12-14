#pragma once

#include "DataHub_Interface.h"

#include <string>


namespace Hakko
{

#define FUR_GROUP 64
#define FUR_SHADER_DIR L"shader/"

#define FUR_DRAWPROP_SHELL "Fur_Shell"
#define FUR_DRAWPROP_SHELL_TOON "Fur_Shell_Toon"
#define FUR_DRAWPROP_SHELL_SHADOW "Fur_Shell_Shadow"
#define FUR_DRAWPROP_PLAIN_TOON "Fur_Plain_Toon"

#define FUR_SOURCE_SUFFIX L"|FurSource"
#define FUR_SHELL_SUFFIX L"|FurShell"

#define FUR_PARAMS_SLOT 2

#define FUR_COMPUTE_GENERAL_SLOT 0
#define FUR_COMPUTE_SIM_SLOT 1
#define FUR_COMPUTE_BONE_SLOT 2

#define FUR_MAP_TEX_SLOT 3


// DtB_Fur::flags 비트 (shader/fur.hlsli 의 FUR_FLAG_* 와 같은 값)
enum FurFlag : uint32_t
{
    FurFlag_UseMap = 1,         // 털 마스크 (texProp 칸 FUR_MAP_TEX_SLOT) 를 읽음. 꺼져 있으면 전부 털, 길이 배율 1
    FurFlag_TexBlend = 2,       // 털 색에 베이스 컬러 (texProp 칸 0) 를 곱함. 꺼져 있으면 털 색은 틴트만
    FurFlag_ShowMask = 4,       // 확인용: 조명 없이 마스크 값을 그대로 출력
};

// 털 설정 (머터리얼 하나에 하나, 껍질 VS / PS 가 읽음): shader/fur.hlsli 의 FUR_PARAMS 와 같은 배치
// 털 색 = 틴트 (rootColor -> tipColor), FurFlag_TexBlend 면 베이스 컬러를 곱함
struct alignas(256) DtB_Fur : DataHub::DataBox_Custom
{
    float length;
    uint32_t shellCount;
    float densityU;
    float densityV;

    float thickness;
    float minLength;
    float rootDarkness;
    float bendCurve;

    DirectX::XMFLOAT3 rootColor;
    float body;

    DirectX::XMFLOAT3 tipColor;
    float tipSharp;

    float scatter;
    float colorJitter;
    float fineDensity;
    float fineVariation;

    uint32_t flags;
    float wrap;             // 조명 스타일 Lit 만 읽음
    float pad0;
    float pad1;

    // 여기부터 툰 명암 값: 털 툰 PS 와 털 아닌 면 (plainToon_PS) 이 같이 읽음
    DirectX::XMFLOAT3 shadeColor;
    float shadeStrength;

    float shadeThreshold;
    float shadeSoftness;
    float shadeJitter;      // 털만
    float envAmount;

    float rimStrength;
    float rimPower;
    float backStrength;     // 털만
    float backPower;        // 털만

    float specStrength;     // 털 아닌 면 / 털 재질 민둥 자리의 하이라이트 / 금속 반사 세기 (툰), 털은 안 읽음
    float pad2;
    float pad3;
    float pad4;
};

// 털 시뮬 설정 (메쉬 하나에 하나, 털 컴퓨트만 읽음): shader/fur.hlsli 의 FUR_SIM_PARAMS 와 같은 배치
// length 는 그 메쉬를 그리는 DtB_Fur::length 와 같은 값을 넣을 것 (다르면 털끝이 껍질 길이와 어긋남)
struct alignas(256) DtB_FurSim : DataHub::DataBox_Custom
{
    float length;
    float stiffness;
    float damping;
    float dt;

    DirectX::XMFLOAT3 gravity;
    uint32_t vertexCount;

    DirectX::XMFLOAT3 comb;
    uint32_t reset;
};

// 털 메쉬 하나 = 원본 버퍼 + 결과 버퍼 둘 (각각 메쉬로 링크), 넘긴 메쉬 자체는 올리지 않음
//   name + FUR_SOURCE_SUFFIX: 원본 버퍼 (스킨드 정점 그대로), 털 컴퓨트만 읽음
//   name: 일반 메쉬 (스키닝만 된 스태틱 정점). 털 아닌 서브메쉬 / 기본 그림자 / 피킹은 이걸로
//   name + FUR_SHELL_SUFFIX: 털 메쉬 (스태틱 정점 칸을 빌려 씀: Tangent = 털끝, Color.xyz = 속도). 껍질 드로우프롭 전용
// 서브메쉬 번호는 두 메쉬가 같음. 스태틱 메쉬를 넘기면 가중치 없는 스킨드로 올라가서 스키닝만 건너뜀
struct FurMesh
{
    std::wstring name;
    uint32_t vertexCount = 0;
    uint32_t count = 0;
};

// 조명 스타일 = 껍질 PS (그림자 / EarlyZ 는 스타일과 상관없이 같음)
enum FurStyleType
{
    FurStyleType_Lit = 0,   // furShell_PS: 감싸는 디퓨즈
    FurStyleType_Toon,      // furShellToon_PS: 명암 경계 / 림 / 털끝 역광
};

// 매 프레임 보낼 때 필요한 것
// shellCount: 그 머터리얼 DtB_Fur::shellCount 와 같은 값 (요청의 인스턴스 수 = shellCount + 1). 0 을 넣으면 피부 한 겹만 (몸통만 그림자에 넣을 때)
// texProp: 칸 0 = 베이스 컬러 (sRGB), 칸 3 (FUR_MAP_TEX_SLOT, 기본 재질의 이미션 자리) = 털 마스크 (리니어, 값 = 털 길이 배율, 0 = 민둥)
//          칸 1 = 노멀 / 칸 2 = ORM (기본 재질과 같은 뜻): 피부 겹에서 마스크가 비는 만큼 (1 - 마스크 값) 재질로 섞임. 없으면 예약 텍스처 (None) 를 꽂을 것
struct FurDraw
{
    DataHub::DataBoxID generalId = 0;
    DataHub::DataBoxID furId = 0;
    DataHub::TexPropID texProp = 0;
    DataHub::SubMeshID subMeshId = 0;
    uint32_t shellCount = 0;
    FurStyleType style = FurStyleType_Toon;
};


DtB_Fur MakeDefaultFur();

DtB_FurSim MakeDefaultFurSim();

bool InitFur(uint8_t layer = 0);

bool CreateFurMesh(FurMesh& out, const wchar_t* name, DataHub::Mesh&& mesh);

// simId = DtB_FurSim, boneId = 본 행렬 (DtB_3DOptional), 스태틱이면 0
void SetFurCompute(const FurMesh& fur, uint8_t computeSlot, DataHub::DataBoxID generalId, DataHub::DataBoxID simId, DataHub::DataBoxID boneId = 0, uint8_t layer = 0);

void SendFurDraw(const FurMesh& fur, const FurDraw& draw, uint8_t layer = 0);

void SendFurShadow(const FurMesh& fur, const FurDraw& draw, DataHub::RTB_ActionDraw& shadowAction);

// 털 아닌 면을 털과 같은 툰 값으로 그림 (shader/plainToon_PS): opq.drawProp 은 FUR_DRAWPROP_PLAIN_TOON 으로 바뀌고 칸 FUR_PARAMS_SLOT 에 furId 가 꽂힘. 그림자는 기본 그림자 요청 그대로
void SendPlainToonDraw(DataHub::RTB_DrawOPQ opq, DataHub::DataBoxID furId, uint8_t layer = 0);

}
