// 렌더러 defaultRenderRootSig 와 1:1 (D3D12Renderer.h 의 DX12_RootParam / D3D12Renderer_ResCtrl.cpp)
// 드로우 / 에딧 공용 바닥: 셰이더는 registers_draw.hlsli (드로우) 나 registers_edit.hlsli (에딧) 를 include
// 이걸 직접 include 하는 건 둘이 같이 쓰는 헬퍼 hlsli 와 물체 칸 / 확장 칸이 없는 렌더러 내부 패스뿐
// 컴퓨트와 자리가 같은 것 (ConditionCB / 조명 / 그림자 프리셋 / 샘플러 / 레이어, 액션 데이터 자리) 은 registers_common.hlsli 에
#ifndef REGISTERS_GRAPHICS_HLSLI
#define REGISTERS_GRAPHICS_HLSLI

#include "registers_common.hlsli"

// =====================================================================
// b4, space0 : 루트 상수
// =====================================================================
cbuffer RootConstantsCB : register(b4, space0)
{
    float4 g_RootConstants;     // 4 DWORD (배경 틴트 등, 렌더러 내부 패스용)
};

// =====================================================================
// b5, space0 : 뷰포트 (렌더러가 액션마다 알아서 넣음, 따로 보낼 것 없음)
// 픽셀 단위, xy = 왼쪽 위 원점 / zw = 크기
// 뷰포트 안의 uv = (SV_POSITION.xy - 원점) / 크기, 종횡비 = 크기.x / 크기.y
// =====================================================================
cbuffer ViewportCB : register(b5, space0)
{
    float4 g_ActionViewport;    // 지금 그리는 액션의 뷰포트
    float4 g_LayerViewport;     // 레이어의 뷰포트 (액션이 자기 뷰포트를 따로 잡아도 이건 그대로)
};

// =====================================================================
// t, space0 : 선행 출력 인스턴트 (RT 0~7 = g_SR0~7, DS = g_SR8), 액션 입력 칸 그대로
// =====================================================================
Texture2D g_SR0 : register(t0, space0);
Texture2D g_SR1 : register(t1, space0);
Texture2D g_SR2 : register(t2, space0);
Texture2D g_SR3 : register(t3, space0);
Texture2D g_SR4 : register(t4, space0);
Texture2D g_SR5 : register(t5, space0);
Texture2D g_SR6 : register(t6, space0);
Texture2D g_SR7 : register(t7, space0);
Texture2D g_SR8 : register(t8, space0);

// =====================================================================
// t, space1 : CTex (texProp 슬롯 TEXPROP_SLOT_COUNT 칸, 기본은 전부 2D = g_Tex[0~7])
// 칸 수는 렌더러가 컴파일할 때 -D TEXPROP_SLOT_COUNT 로 넣어줌 (허브 매크로와 같은 값, 아래 8 은 값이 안 들어왔을 때만)
// 2D 가 아닌 텍스처 (큐브 / 3D / 배열) 를 칸에 쓰려면: include 앞에 CTEX_2D_COUNT 를 줄여서 g_Tex 가 앞쪽 칸만 차지하게 하고, 나머지 칸은 직접 선언
// #define CTEX_2D_COUNT 4
// #include "common/registers_draw.hlsli"
// TextureCube g_MyCube : CTEX_SLOT(4);
// 0 이면 g_Tex 가 안 생김 (전 칸 직접 선언). texProp 칸에 넣는 텍스처 종류는 셰이더가 선언한 종류와 같아야 함 (디버그 모드에서 검사, 안 맞는 드로우는 무시)
// =====================================================================
#ifndef TEXPROP_SLOT_COUNT
#define TEXPROP_SLOT_COUNT 8
#endif

#ifndef CTEX_2D_COUNT
#define CTEX_2D_COUNT TEXPROP_SLOT_COUNT
#endif

#if CTEX_2D_COUNT > 0
Texture2D g_Tex[CTEX_2D_COUNT] : register(t0, space1);
#endif

#define CTEX_SLOT(k) register(t##k, space1)

// =====================================================================
// t0~t7, space4 : 레이어 전역 텍스처 8칸, 타입별로 모음 (큐브 t0~t1 / 2D t2~t5 / 3D t6~t7, 레이어당 한번 바인딩)
// 빈 칸은 칸별 기본 텍스처: 환경맵 칸은 검은 큐브, 섀도우맵 칸은 깊이 1 (= 그림자 없음), BRDF LUT 칸은 기본 LUT, 2D 자율칸은 투명, 3D 칸은 1x1x1 (rgb 0 / a 1)
// 그 텍스처에 쓰는 액션 안에서도 칸 기본 텍스처로 바뀌어 묶임
// =====================================================================
TextureCube g_EnvSpecular    : register(t0, space4);  // 레이어 ibl.specularTexId (프리필터 큐브, 밉 = 거칠기)
TextureCube g_EnvDiffuse     : register(t1, space4);  // 레이어 ibl.diffuseTexId (이래디언스 큐브)
Texture2D   g_ShadowGlobal   : register(t2, space4);  // 레이어 globalShadowTexId (전역조명 캐스케이드 아틀라스)
Texture2D   g_ShadowLocal    : register(t3, space4);  // 레이어 localShadowTexId (그림자 프리셋의 타일이 놓이는 아틀라스)
Texture2D   g_EnvBRDF        : register(t4, space4);  // 레이어 ibl.brdfLutTexId (BRDF LUT)
Texture2D   g_LayerCustom2D  : register(t5, space4);  // 2D 자율칸: 자리만 뚫어둠 (레이어에 넣는 칸이 아직 없어서 항상 투명 텍스처)
Texture3D   g_LayerVolume    : register(t6, space4);  // 레이어 volumeTexId (3D 자율칸, 기본 제공 포그는 볼륨 포그 결과를 여기서 읽음)
Texture3D   g_LayerCustom3D  : register(t7, space4);  // 3D 자율칸: 자리만 뚫어둠 (레이어에 넣는 칸이 아직 없어서 항상 빈 3D)

#endif
