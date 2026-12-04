// 에딧 액션 셰이더용 (풀스크린 PS): registers_graphics.hlsli (드로우 / 에딧 공용) + 액션 확장 칸
// 물체 칸이 없으니 REGISTERS_NO_BUILTIN_OBJECT 같은 건 필요 없음
#ifndef REGISTERS_EDIT_HLSLI
#define REGISTERS_EDIT_HLSLI

#include "registers_graphics.hlsli"

// =====================================================================
// b, space3 : 액션 확장 칸 (액션의 extDataBoxIds[k] 가 bk 로 옴, 최대 5칸, 칸 타입은 SetActionDataType). 드로우의 물체 칸과 같은 자리
// 타입은 사용 측이 선언. 예) cbuffer MyCB : ACTION_EXT_CB(0) { float4 ext_Param; };
// =====================================================================
#define ACTION_EXT_CB(k)    register(b##k, space3)

// =====================================================================
// t, space3 : 확장 칸의 구조버퍼. 칸 k 의 타입이 DataBoxType_CSBuffer (CSBufferID) 거나 구조버퍼 타입 데이터박스 (박스 한 칸이 통째로) 면 bk 대신 tk 로 옴
// 타입은 사용 측이 선언. 예) StructuredBuffer<MyData> g_Buffer : ACTION_EXT_BUFFER(2);
// 범위 검사 없이 주소로 묶임: 버퍼 밖을 읽지 않는 건 셰이더 책임. 이 칸을 안 쓰는 액션에선 묶인 게 보장 안 됨
// =====================================================================
#define ACTION_EXT_BUFFER(k) register(t##k, space3)

#endif
