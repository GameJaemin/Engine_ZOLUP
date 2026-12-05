#pragma once

#include "UI/WidgetDrawList.h"

#include "DataHub_RTB.h"
#include "DataHub_Types.h"

#include <array>
#include <cstdint>
#include <vector>

/** WidgetDrawList를 Hakko의 화면 그리기 요청으로 보낸다. 요소가 쓰는 DataBox는 프레임 사이에 재사용한다. */
class WidgetRenderer
{
public:
	/**
	 * DataHub 초기화 후 메인 스레드에서 호출한다. 렌더 레이어 layer의 화면 요청을 비우고 drawList를 앞쪽이 아래가 되게 보낸다.
	 * outputToLayerScale은 요소의 픽셀 좌표를 레이어가 그려지는 크기의 픽셀로 바꾸는 배율이다.
	 * 텍스처 준비에 실패한 요소는 건너뛴다. DataBox 준비에 실패하면 그 요소와 뒤의 요소를 그리지 않는다.
	 */
	void Submit(const WidgetDrawList& drawList, std::uint8_t layer, const Vector2& outputToLayerScale);

private:
	// 렌더 레이어마다 쓰는 DataBox_Render2DScreen의 ID다. 요소 수가 줄어도 지우지 않고 다음 프레임에 다시 쓴다.
	std::array<std::vector<Hakko::DataHub::DataBoxID>, RENDER_LAYER_MAX> screenDataIdsByLayer;
};
