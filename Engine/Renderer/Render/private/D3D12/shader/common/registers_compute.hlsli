// 렌더러 computeRootSig 와 1:1 (DX12_RootParamCompute / D3D12Renderer_ResCtrl.cpp)
// 컴퓨트 셰이더는 registers_draw.hlsli / registers_edit.hlsli 대신 이걸 include (그래픽스와 t / u 칸 배치가 달라서 같이 못 씀)
#ifndef REGISTERS_COMPUTE_HLSLI
#define REGISTERS_COMPUTE_HLSLI

// 그래픽스와 자리가 같은 것 (ConditionCB / 조명 g_Lights / 그림자 프리셋 g_ShadowPresets / 샘플러 / LAYER_DATA_CB, ACTION_DATA_CB) 은 여기서
// 섀도우맵 텍스처는 자동으로 안 묶임: 액션의 reads[k] 에 아틀라스 텍스처를 넣고 CS_READ_TEX(k) 로 선언
#include "registers_common.hlsli"

// =====================================================================
// t0, space3 : 구조버퍼 타입 (DataBoxUploadMode_Structured) 액션 데이터. 이때 ACTION_DATA_CB 는 안 묶임
// 박스 한 칸이 통째로 옴: 원소 타입은 사용 측이 선언. 예) StructuredBuffer<float4> g_Data : ACTION_DATA_SB;
// 범위 검사 없이 주소로 묶임: 박스 크기 밖을 읽지 않는 건 셰이더 책임. 구조버퍼 타입이 아닌 액션은 더미 버퍼 (256B)
// =====================================================================
#define ACTION_DATA_SB  register(t0, space3)

// =====================================================================
// b, space3 : 액션 확장 칸 (액션의 extDataBoxIds[k] 가 bk 로 옴, 최대 5칸, 상수 타입만, 칸 타입은 SetActionDataType)
// 타입은 사용 측이 선언. 예) cbuffer BoneCB : ACTION_EXT_CB(0) { matrix ext_BoneTr[SKIN_BONE_MAX]; }; (SKIN_BONE_MAX 는 skinning.hlsli)
// =====================================================================
#define ACTION_EXT_CB(k)    register(b##k, space3)

// =====================================================================
// 액션의 reads[k] / writes[k] (k = 0~3) 가 오는 자리. 타입은 사용 측이 선언
// 예) StructuredBuffer<MyData> g_In : CS_READ_BUFFER(0);     RWStructuredBuffer<MyData> g_Out : CS_WRITE_BUFFER(0);
// Texture3D<float4> g_Vol : CS_READ_TEX(0);          RWTexture3D<float4> g_OutVol : CS_WRITE_TEX(0);
// 텍스처는 2D / 2D 배열 / 3D 를 쓸 수 있음 (3D 는 깊이 전체가 한 번에 묶임, 밉 0). 선언한 종류와 넣은 텍스처 종류를 맞추는 건 사용 측
// 버퍼는 범위 검사 없이 주소로 묶임: 버퍼 밖을 읽고 쓰지 않는 건 셰이더와 디스패치 수를 넣는 쪽 책임
// =====================================================================
#define CS_READ_BUFFER(k)   register(t##k, space0)
#define CS_WRITE_BUFFER(k)  register(u##k, space0)
#define CS_READ_TEX(k)      register(t##k, space1)
#define CS_WRITE_TEX(k)     register(u##k, space1)

// =====================================================================
// t, space2 : 선행 출력 인스턴트 (RT 0~7 = g_SR0~7, DS = g_SR8), 액션 입력 칸 그대로
// =====================================================================
Texture2D g_SR0 : register(t0, space2);
Texture2D g_SR1 : register(t1, space2);
Texture2D g_SR2 : register(t2, space2);
Texture2D g_SR3 : register(t3, space2);
Texture2D g_SR4 : register(t4, space2);
Texture2D g_SR5 : register(t5, space2);
Texture2D g_SR6 : register(t6, space2);
Texture2D g_SR7 : register(t7, space2);
Texture2D g_SR8 : register(t8, space2);

#endif
