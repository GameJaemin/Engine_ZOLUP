// 렌더러 defaultRenderRootSig 와 1:1 (D3D12Renderer.h 의 DX12_RootParam / D3D12Renderer_ResCtrl.cpp)
// 모든 월드/에딧 셰이더는 이걸 include 하고 자기 레지스터를 직접 쓰지 않음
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
// b, space3 : 물체 칸 (요청의 dataBoxIds[k] 가 bk 로 옴, 최대 5칸)
// 커스텀 타입은 OBJECT_CB(k) 로 직접 선언. 빌트인 3DGeneral 은 아래 (칸 0), 안쓰면 REGISTERS_NO_BUILTIN_OBJECT
// =====================================================================
#define OBJECT_CB(k)    register(b##k, space3)

#ifndef REGISTERS_NO_BUILTIN_OBJECT
cbuffer ObjectCB : OBJECT_CB(0)        // DataBox_Render3DGeneral
{
    matrix obj_W;
    float4 obj_Col;
    float  obj_Rough;
    float  obj_Metal;
    float  obj_AlphaCutoff; // ALPHA_CLIP 변형에서 알파가 이 값 미만이면 clip
    float  obj_Emission;    // 이미션 텍스처에 곱하는 배율
    uint4  obj_Light[2];    // C++ uint32[8] 연속 32B -> ObjLightId(i) 로 읽기
    uint   obj_ShadowPreset;    // 레이어의 그림자 프리셋 칸 번호, 0 = 레이어 기본 프리셋
};

// 물체가 받는 조명 칸 i (0~7) -> g_Lights 인덱스. 언롤된 루프에선 시프트 / 마스크가 상수로 접힘
uint ObjLightId(uint i)
{
    return obj_Light[i >> 2][i & 3];
}
// 칸 1 (DataBox_Render3DOptional) 은 스킨 셰이더에서: cbuffer BoneCB : OBJECT_CB(1) { matrix obj_BoneTr[SKIN_BONE_MAX]; };
#define SKIN_BONE_MAX 512
// 칸 2 (DataBox_RenderPickId) 는 피킹 셰이더에서: cbuffer PickCB : OBJECT_CB(2) { uint obj_PickId; };
// 칸 2 (DataBox_RenderDebugColor) 는 디버그 셰이더에서: cbuffer DebugCB : OBJECT_CB(2) { float4 obj_DebugColor; };
#endif

// =====================================================================
// t0, space2 : 드로우 데이터의 컴퓨트 버퍼 칸 (액션 dataBoxTypeIds[k] = DataBoxType_CSBuffer, 요청 dataBoxIds[k] = CSBufferID, 액션당 한 칸)
// 타입은 사용 측이 선언. 예) StructuredBuffer<MyData> g_Buffer : DRAW_BUFFER;
// 범위 검사 없이 주소로 묶임: 버퍼 밖을 읽지 않는 건 셰이더와 인스턴스 수를 넣는 쪽 책임. 칸을 안 채운 요청은 더미 버퍼 (256B)
// 구조버퍼 타입 (DataBoxUploadMode_Structured) 데이터박스 칸도 여기로 옴: 요청 dataBoxIds[k] 의 박스 한 칸이 통째로, 같은 액션에서 컴퓨트 버퍼 칸과 같이 못 씀
// =====================================================================
#define DRAW_BUFFER     register(t0, space2)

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
// #include "common/registers_graphics.hlsli"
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
// t, space4 : 레이어 전역 텍스처 6칸 (환경맵 큐브 2장 / 섀도우맵 2장 / BRDF LUT / 3D 자율칸, 레이어당 한번 바인딩)
// 빈 칸은 칸별 기본 텍스처: 환경맵 칸은 검은 큐브, 섀도우맵 칸은 깊이 1 (= 그림자 없음), BRDF LUT 칸은 기본 LUT, 3D 칸은 1x1x1 (rgb 0 / a 1)
// 그 텍스처에 쓰는 액션 안에서도 칸 기본 텍스처로 바뀌어 묶임
// =====================================================================
TextureCube g_EnvSpecular  : register(t0, space4);  // 레이어 ibl.specularTexId (프리필터 큐브, 밉 = 거칠기)
Texture2D   g_ShadowGlobal : register(t1, space4);  // 레이어 globalShadowTexId (전역조명 캐스케이드 아틀라스)
Texture2D   g_ShadowLocal  : register(t2, space4);  // 레이어 localShadowTexId (그림자 프리셋의 타일이 놓이는 아틀라스)
TextureCube g_EnvDiffuse   : register(t4, space4);  // 레이어 ibl.diffuseTexId (이래디언스 큐브)
Texture2D   g_EnvBRDF      : register(t5, space4);  // 레이어 ibl.brdfLutTexId (BRDF LUT)
Texture3D   g_LayerVolume  : register(t6, space4);  // 레이어 volumeTexId (3D 자율칸, 기본 제공 포그는 볼륨 포그 결과를 여기서 읽음)

#endif
