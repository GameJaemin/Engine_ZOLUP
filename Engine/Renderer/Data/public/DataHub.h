#pragma once

#include <cstdint>
#include <cstddef>
#include <vector>
#include <array>
#include <unordered_map>
#include <string>
#include <string_view>
#include <variant>
#include <concepts>

#include <DirectXMath.h>


// 레이어 간 데이터 인터페이스 / 프로토콜 을 정의합니다

// ------
// v0.2.5-alpha: 연출용 후처리 (심도 / 빛줄기 / 방사형 블러 / 렌즈 / 선명도 / 글리치 / 마무리 / FXAA Quality) / 톤맵 확장 (AgX, Neutral, GT 곡선 + 컬러 그레이딩) / 파티클 버스트 / 동적 컴퓨트 버퍼 (isDynamic)

// 큰 변경점, 유의사항:
// RTB_SetTonemap 사양 변경, contrast 가 곡선 앞 / 중간 회색 (0.18) 기준으로
// 액션 헬퍼 (RTB_Set~) 의 enable = false: 그 칸을 레이어 기본값으로 되돌리도록 변경

// ------
// v0.2.4-alpha: 스크린 (UI) 그리기 (사각형 / 메쉬 / 인스턴싱 / 자르기) / 동적 리소스 (isDynamic) / 비동기 리소스 로드 (isAsync) / 환경맵, 배경 회전

// 큰 변경점, 유의사항:
// 스크린 요청 (RTB_DrawSC) 추가/변경: layer 32비트 (작은 값이 아래), translucent / iid 삭제, meshId / subMeshId / instanceId / instanceCount 추가
// DrawProp_DepthUsage_Translucent 깊이 비교 LESS -> LESS_EQUAL
// RTB_DrawDebugMask 에 alphaClip 추가 (알파 클립 물체의 외곽선: Default_Debug_Fill_Clip 계열)

// ------
// v0.2.3-alpha: 포그 / 점광원 그림자 / 조명 옵션 (스페큘러 배율, 광원 크기) + MakeLight / 먼지 파티클 / 구조버퍼 데이터박스 / 디버그 하이라이트 (외곽선)

// 큰 변경점, 유의사항:
// DataBox_RenderLight 크기 변경 (64 -> 80): specularScale / volumetricScale / sourceRadius / sourceLength 추가
// DataBox_RenderCondition 에 포그 칸 (fog_*) 추가, DataBox_RenderShadowPreset 칸에 type 추가 (점광 그림자)
// 셰이더 공용 헤더 registers.hlsli -> registers_common.hlsli / registers_graphics.hlsli 로 분리

// ------
// v0.2.2-alpha: 텍스처 리드백 (RTB 요청 / STB 결과) / 컬러 피킹 / 디버그 그리기 (박스 선, 와이어프레임)

// ------
// v0.2.1-alpha: IBL (스페큘러 / 디퓨즈 / BRDF LUT) / 조명 감쇠, 스팟 안쪽 각도 옵션 / 이미션 배율 / 레이어 합성 대상 텍스처

// 큰 변경점, 유의사항:
// 레이어의 envTexId, SetLayerEnvMap 삭제 -> Layer_IBL, SetLayerIBL 로 변경
// DataBox_RenderLight 크기 변경: type 이 8비트로 줄고 falloffType / spotInnerAngle / falloff 추가
// 예약 텍스처 추가 (None_Cube, Default_BRDF_LUT)

// ------
// v0.2.0-alpha: 디폴트 셰이더 추가 / 그림자, 포스트 프로세싱, 컴퓨트 빌트인 동작 구현 / ImGui 모듈 추가

// 큰 변경점, 유의사항: 
// 기존 섀도우용, 조명행렬 타입 삭제 -> 섀도우 아틀라스용 프리셋 DtB_ShadowPreset / 섀도우 패스용 DtB_ShadowView 로 변경
// 셰이더 / 리소스 / 데이터 타입 추가에 따라 기본 순서(아이디) 재배치, RESERVED_ 매크로 이용 권장
// Default_BG_VS -> Default_PP_VS 로 변경


// 기본 헤더

#include "DataHub_Types.h"
#include "DataHub_RTB.h"
#include "DataHub_STB.h"
#include "DataHub_Resource.h"


namespace Hakko::DataHub
{
    
    #pragma region Lifecycle

    bool Init();
    void Finalize();
    
    #pragma endregion


    #pragma region Helper

    constexpr uint32_t FNV_OFFSET_BASIS = 2166136261u;
    constexpr uint32_t FNV_PRIME = 16777619u;

    constexpr uint32_t HashString(std::string_view str) {
        uint32_t hash = FNV_OFFSET_BASIS;
        for (char c : str) {
            hash ^= static_cast<uint32_t>(c);
            hash *= FNV_PRIME;
        }
        return hash;
    }

    constexpr uint32_t HashString(std::wstring_view str) {
        uint32_t hash = FNV_OFFSET_BASIS;
        for (wchar_t c : str) {
            hash ^= static_cast<uint32_t>(c);
            hash *= FNV_PRIME;
        }
        return hash;
    }

    #pragma endregion

}


// 필수 포함 헤더

#include "DataHub_RenderIdProvider.h"
#include "DataHub_DataBoxCustomizer.h"