// 드로우 액션 셰이더용 (VS / PS): registers_graphics.hlsli (드로우 / 에딧 공용) + 물체 칸 + 드로우 버퍼 칸
#ifndef REGISTERS_DRAW_HLSLI
#define REGISTERS_DRAW_HLSLI

#include "registers_graphics.hlsli"

// =====================================================================
// b, space3 : 물체 칸 (요청의 dataBoxIds[k] 가 bk 로 옴, 최대 5칸)
// 커스텀 타입은 OBJECT_CB(k) 로 직접 선언. 빌트인 3DGeneral 은 아래 (칸 0), 안쓰면 REGISTERS_NO_BUILTIN_OBJECT
// =====================================================================
#define OBJECT_CB(k)    register(b##k, space3)

#ifndef REGISTERS_NO_BUILTIN_OBJECT
#define REGISTERS_DRAW_BUILTIN_OBJECT      // lighting.hlsli 의 포워드 함수 (ShadeSurface) 가 이걸 보고 생김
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
// 칸 1 (DataBox_Render3DOptional) 은 스킨 셰이더에서: cbuffer BoneCB : OBJECT_CB(1) { matrix obj_BoneTr[SKIN_BONE_MAX]; }; (SKIN_BONE_MAX / 계산은 skinning.hlsli)
// 칸 2 (DataBox_RenderPickId) 는 피킹 셰이더에서: cbuffer PickCB : OBJECT_CB(2) { uint obj_PickId; };
// 칸 2 (DataBox_RenderDebugColor) 는 디버그 셰이더에서: cbuffer DebugCB : OBJECT_CB(2) { float4 obj_DebugColor; };
#endif

// =====================================================================
// t, space3 : 물체 칸의 구조버퍼. 칸 k 가 컴퓨트 버퍼 칸 (액션 dataBoxTypeIds[k] = DataBoxType_CSBuffer, 요청 dataBoxIds[k] = CSBufferID) 이면 bk 대신 tk 로 옴
// 타입은 사용 측이 선언, 번호는 칸 번호 그대로. 예) StructuredBuffer<MyData> g_Buffer : DRAW_BUFFER(2);
// 범위 검사 없이 주소로 묶임: 버퍼 밖을 읽지 않는 건 셰이더와 인스턴스 수를 넣는 쪽 책임. 칸을 안 채운 요청은 더미 버퍼 (256B)
// 구조버퍼 타입 (DataBoxUploadMode_Structured) 데이터박스 칸도 같은 식 (tk): 요청 dataBoxIds[k] 의 박스 한 칸이 통째로. 칸마다 따로라 한 액션에서 여러 칸을 섞어 써도 됨
// =====================================================================
#define DRAW_BUFFER(k)  register(t##k, space3)

#endif
