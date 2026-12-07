#include "WidgetRenderer.h"

#include "Renderer/HakkoResources.h"

#include "DataHub.h"
#include "DataHub_Interface.h"

#include <cstddef>

namespace
{
	// 요소 하나를 렌더러의 화면 사각형 데이터로 바꾼다. 텍스처와 그리는 순서는 요청에 따로 넣는다.
	Hakko::DataHub::DataBox_Render2DScreen MakeScreenData(const WidgetDrawElement& element, const Vector2& outputToLayerScale)
	{
		Hakko::DataHub::DataBox_Render2DScreen data{};
		data.rect = {
			element.position.x * outputToLayerScale.x, element.position.y * outputToLayerScale.y,
			element.size.x * outputToLayerScale.x, element.size.y * outputToLayerScale.y };
		data.uvRect = { 0.0f, 0.0f, 1.0f, 1.0f };
		data.blendColor = { element.color.x, element.color.y, element.color.z, element.alpha };
		return data;
	}

	// 화면 사각형 하나를 그리는 요청을 만든다. order가 작을수록 아래에 그려진다.
	Hakko::DataHub::RTB_DrawRequestScreen MakeScreenRequest(Hakko::DataHub::TexID textureId, Hakko::DataHub::DataBoxID screenId, std::uint32_t order)
	{
		Hakko::DataHub::RTB_DrawRequestScreen request{};
		request.layer = order;
		request.drawProp = RESERVED_DRAWPROP_SCREEN_QUAD_ID;
		request.texture = textureId;
		request.screenId = screenId;
		return request;
	}
}

void WidgetRenderer::Submit(const WidgetDrawList& drawList, std::uint8_t layer, const Vector2& outputToLayerScale)
{
	if (layer >= screenDataIdsByLayer.size()) { return; }

	Hakko::DataHub::ClearScreenDrawRequests(layer);

	std::vector<Hakko::DataHub::DataBoxID>& screenDataIds = screenDataIdsByLayer[layer];
	std::size_t usedCount = 0;
	for (std::size_t index = 0; index < drawList.size(); ++index)
	{
		const WidgetDrawElement& element = drawList[index];

		// 텍스처가 없으면 흰색 텍스처를 써서 blendColor가 그대로 색이 되게 한다.
		Hakko::DataHub::TexID textureId = RESERVED_TEX_NONE_DIFFUSE_ID;
		if (element.texture != nullptr && !HakkoResources::PrepareTexture2D(*element.texture, textureId)) { continue; }

		Hakko::DataHub::DataBox_Render2DScreen data = MakeScreenData(element, outputToLayerScale);
		if (usedCount == screenDataIds.size())
		{
			const Hakko::DataHub::DataBoxID newId = Hakko::DataHub::AddDataBox(data);
			if (newId == 0) { break; }
			screenDataIds.push_back(newId);
		}
		else if (!Hakko::DataHub::UpdateDataBox(screenDataIds[usedCount], data)) { break; }

		Hakko::DataHub::SendRTB(MakeScreenRequest(textureId, screenDataIds[usedCount], static_cast<std::uint32_t>(index)), layer);
		++usedCount;
	}
}
