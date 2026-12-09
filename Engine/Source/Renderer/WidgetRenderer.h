#pragma once

#include "UI/WidgetDrawList.h"

#include "DataHub_RTB.h"
#include "DataHub_Types.h"

#include <array>
#include <cstddef>
#include <cstdint>
#include <span>
#include <vector>

/** WidgetDrawList를 Hakko의 화면 그리기 요청으로 보낸다. 요소가 쓰는 DataBox는 프레임 사이에 재사용한다. */
class WidgetRenderer
{
public:
	/**
	 * DataHub 초기화 후 메인 스레드에서 호출한다. 렌더 레이어 layer의 화면 요청을 비우고 drawList를 앞쪽이 아래가 되게 보낸다.
	 * 연달아 같은 텍스처를 쓰는 요소는 인스턴싱 요청 하나로 묶는다.
	 * outputToLayerScale은 요소의 픽셀 좌표를 레이어가 그려지는 크기의 픽셀로 바꾸는 배율이다.
	 * 텍스처 준비에 실패한 요소는 건너뛴다. DataBox 준비에 실패하면 그 묶음과 뒤의 요소를 그리지 않는다.
	 */
	void Submit(const WidgetDrawList& drawList, std::uint8_t layer, const Vector2& outputToLayerScale);

private:
	// 렌더 레이어 하나가 쓰는 DataBox다. 수가 줄어도 지우지 않고 다음 프레임에 다시 쓴다.
	struct LayerDataBoxes
	{
		// 사각형 하나짜리 묶음이 쓰는 DataBox_Render2DScreen이다.
		std::vector<Hakko::DataHub::DataBoxID> screenIds;
		// 인스턴싱 묶음이 함께 쓰는 기준 칸이다. 위치 (0, 0), 회전 0, 잘라내기 없음, 흰색이다. 0이면 아직 없다.
		Hakko::DataHub::DataBoxID instancedBaseId = 0;
		// 인스턴싱 묶음마다 쓰는 DataBox_Render2DScreenInstance다. 칸 하나가 약 48KB다.
		std::vector<Hakko::DataHub::DataBoxID> instanceIds;
	};

	/** 요소의 텍스처를 렌더러 텍스처 ID로 바꾼다. 텍스처가 없으면 흰색 텍스처 ID다. 준비에 실패하면 false다. */
	bool PrepareTexture(const WidgetTextureSource& source, Hakko::DataHub::TexID& outTextureID);

	/** 요소 하나를 단일 사각형 요청으로 보낸다. DataBox 준비에 실패하면 false다. */
	bool SubmitQuad(const WidgetDrawElement& element, Hakko::DataHub::TexID textureId, std::uint32_t order,
		std::uint8_t layer, const Vector2& outputToLayerScale, LayerDataBoxes& boxes, std::size_t& usedScreenCount);

	/** 같은 텍스처를 쓰는 요소 2개 이상을 인스턴싱 요청 하나로 보낸다. DataBox 준비에 실패하면 false다. */
	bool SubmitInstanced(std::span<const WidgetDrawElement> batch, Hakko::DataHub::TexID textureId, std::uint32_t order,
		std::uint8_t layer, const Vector2& outputToLayerScale, LayerDataBoxes& boxes, std::size_t& usedInstanceCount);

private:
	std::array<LayerDataBoxes, RENDER_LAYER_MAX> dataBoxesByLayer;

	// 아틀라스 장 번호마다 마지막으로 렌더러에 보낸 revision이다. 처음 보는 장은 0이며, 등록되지 않은 장은 revision과 무관하게 새로 만든다.
	std::vector<std::uint64_t> uploadedAtlasRevisions;
};
