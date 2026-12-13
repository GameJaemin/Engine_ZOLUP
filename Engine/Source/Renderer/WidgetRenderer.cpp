#include "WidgetRenderer.h"

#include "Renderer/HakkoResources.h"
#include "Renderer/TextureRenderTarget2D.h"
#include "UI/GlyphCache.h"

#include "DataHub.h"
#include "DataHub_Interface.h"

#include <cstddef>
#include <span>
#include <variant>

namespace
{
	// 요소의 위치와 크기를 레이어 픽셀의 (x, y, 너비, 높이)로 바꾼다.
	DirectX::XMFLOAT4 MakeLayerRect(const WidgetDrawElement& element, const Vector2& outputToLayerScale)
	{
		return {
			element.position.x * outputToLayerScale.x, element.position.y * outputToLayerScale.y,
			element.size.x * outputToLayerScale.x, element.size.y * outputToLayerScale.y };
	}

	// 요소 하나를 렌더러의 화면 사각형 데이터로 바꾼다. 텍스처와 그리는 순서는 요청에 따로 넣는다.
	Hakko::DataHub::DataBox_Render2DScreen MakeScreenData(const WidgetDrawElement& element, const Vector2& outputToLayerScale)
	{
		Hakko::DataHub::DataBox_Render2DScreen data{};
		data.rect = MakeLayerRect(element, outputToLayerScale);
		data.uvRect = { element.uvPosition.x, element.uvPosition.y, element.uvSize.x, element.uvSize.y };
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
	if (layer >= dataBoxesByLayer.size()) { return; }

	Hakko::DataHub::ClearScreenDrawRequests(layer);

	LayerDataBoxes& boxes = dataBoxesByLayer[layer];
	std::size_t usedScreenCount = 0;
	std::size_t usedInstanceCount = 0;
	// 묶음 번호다. 묶음은 목록에서 붙어 있는 구간이라 번호 순서로 그리면 원래 목록 순서와 같다.
	std::uint32_t order = 0;

	std::size_t begin = 0;
	while (begin < drawList.size())
	{
		Hakko::DataHub::TexID textureId = 0;
		if (!PrepareTexture(drawList[begin].texture, textureId))
		{
			++begin;
			continue;
		}

		// 텍스처가 같은 요소가 이어지는 동안, 렌더러 한계 개수까지 같은 묶음으로 둔다.
		std::size_t end = begin + 1;
		while (end < drawList.size())
		{
			const std::size_t batchSize = end - begin;
			if (batchSize >= RENDER_SCREEN_INSTANCE_MAX) { break; }
			if (drawList[end].texture != drawList[begin].texture) { break; }

			++end;
		}

		// 하나뿐이면 48KB 인스턴스 칸을 쓰지 않고 단일 사각형으로 보낸다.
		const std::span<const WidgetDrawElement> batch(drawList.data() + begin, end - begin);
		const bool submitted = batch.size() == 1
			? SubmitQuad(batch.front(), textureId, order, layer, outputToLayerScale, boxes, usedScreenCount)
			: SubmitInstanced(batch, textureId, order, layer, outputToLayerScale, boxes, usedInstanceCount);
		if (!submitted) { break; }

		++order;
		begin = end;
	}
}

bool WidgetRenderer::SubmitQuad(const WidgetDrawElement& element, Hakko::DataHub::TexID textureId, std::uint32_t order,
	std::uint8_t layer, const Vector2& outputToLayerScale, LayerDataBoxes& boxes, std::size_t& usedScreenCount)
{
	const Hakko::DataHub::DataBox_Render2DScreen data = MakeScreenData(element, outputToLayerScale);
	if (usedScreenCount == boxes.screenIds.size())
	{
		const Hakko::DataHub::DataBoxID newId = Hakko::DataHub::AddDataBox(data);
		if (newId == 0) { return false; }
		boxes.screenIds.push_back(newId);
	}
	else if (!Hakko::DataHub::UpdateDataBox(boxes.screenIds[usedScreenCount], data)) { return false; }

	Hakko::DataHub::SendRTB(MakeScreenRequest(textureId, boxes.screenIds[usedScreenCount], order), layer);
	++usedScreenCount;
	return true;
}

bool WidgetRenderer::SubmitInstanced(std::span<const WidgetDrawElement> batch, Hakko::DataHub::TexID textureId, std::uint32_t order,
	std::uint8_t layer, const Vector2& outputToLayerScale, LayerDataBoxes& boxes, std::size_t& usedInstanceCount)
{
	using Hakko::DataHub::DataBox_Render2DScreenInstance;

	// 기준 칸이 위치 (0, 0), 회전 0이면 사각형마다 넣은 rect가 그대로 레이어 픽셀 좌표가 된다.
	// 색은 사각형마다 넣으므로 기준 칸은 흰색이고, 내용이 바뀌지 않아 레이어마다 하나를 처음에만 만든다.
	if (boxes.instancedBaseId == 0)
	{
		Hakko::DataHub::DataBox_Render2DScreen base{};
		base.uvRect = { 0.0f, 0.0f, 1.0f, 1.0f };
		base.blendColor = { 1.0f, 1.0f, 1.0f, 1.0f };
		boxes.instancedBaseId = Hakko::DataHub::AddDataBox(base);
		if (boxes.instancedBaseId == 0) { return false; }
	}

	if (usedInstanceCount == boxes.instanceIds.size())
	{
		// 48KB짜리 빈 칸을 스택에 만들지 않으려고 정적 변수로 둔다. 정적 변수라 0으로 채워진다.
		// DataBox_Custom의 기본 생성자가 protected라 {} 초기화를 쓸 수 없고, const도 초기화 식이 필요해 붙이지 않는다.
		static DataBox_Render2DScreenInstance emptyInstances;
		const Hakko::DataHub::DataBoxID newId = Hakko::DataHub::AddDataBox(emptyInstances);
		if (newId == 0) { return false; }
		boxes.instanceIds.push_back(newId);
	}

	// UpdateDataBox는 1024칸(약 48KB)을 통째로 복사하므로 이번에 쓰는 칸만 목록에서 직접 고친다.
	// AddDataBox가 목록을 다시 할당할 수 있어 목록 참조는 추가가 끝난 뒤에 얻는다.
	const Hakko::DataHub::DataBoxID instanceId = boxes.instanceIds[usedInstanceCount];
	std::vector<DataBox_Render2DScreenInstance>& instanceBoxes =
		Hakko::DataHub::DataBoxCustomizer::GetDataBoxList<DataBox_Render2DScreenInstance>();
	if (instanceId >= instanceBoxes.size()) { return false; }

	Hakko::DataHub::Screen_Instance* instances = instanceBoxes[instanceId].instances;
	for (std::size_t index = 0; index < batch.size(); ++index)
	{
		const WidgetDrawElement& element = batch[index];
		instances[index].rect = MakeLayerRect(element, outputToLayerScale);
		instances[index].uvRect = { element.uvPosition.x, element.uvPosition.y, element.uvSize.x, element.uvSize.y };
		instances[index].blendColor = { element.color.x, element.color.y, element.color.z, element.alpha };
	}

	Hakko::DataHub::RTB_DrawRequestScreen request{};
	request.layer = order;
	request.drawProp = RESERVED_DRAWPROP_SCREEN_INSTANCED_ID;
	request.texture = textureId;
	request.screenId = boxes.instancedBaseId;
	request.instanceId = instanceId;
	request.instanceCount = static_cast<std::uint32_t>(batch.size());
	Hakko::DataHub::SendRTB(request, layer);

	++usedInstanceCount;
	return true;
}

bool WidgetRenderer::PrepareTexture(const WidgetTextureSource& source, Hakko::DataHub::TexID& outTextureID)
{
	// 텍스처가 없으면 흰색 텍스처를 써서 blendColor가 그대로 색이 되게 한다.
	outTextureID = RESERVED_TEX_NONE_DIFFUSE_ID;

	if (const auto* texture = std::get_if<std::shared_ptr<const Texture2D>>(&source))
	{
		if (*texture == nullptr) { return true; }
		return HakkoResources::PrepareTexture2D(**texture, outTextureID);
	}

	if (const auto* renderTarget = std::get_if<std::shared_ptr<const TextureRenderTarget2D>>(&source))
	{
		if (*renderTarget == nullptr) { return true; }
		// 아직 등록되지 않았거나 해제된 렌더 타깃을 흰색으로 그리지 않도록 이 요소를 건너뛴다.
		outTextureID = (*renderTarget)->FindTextureID();
		return outTextureID != 0;
	}

	const FontAtlasPage* page = std::get<const FontAtlasPage*>(source);
	if (page == nullptr) { return true; }

	// 같은 프레임에 뷰포트가 여럿이어도 장마다 바뀐 뒤 한 번만 보낸다.
	const std::size_t index = page->GetIndex();
	if (index >= uploadedAtlasRevisions.size()) { uploadedAtlasRevisions.resize(index + 1, 0); }
	const bool pixelsChanged = uploadedAtlasRevisions[index] != page->GetRevision();
	if (!HakkoResources::PrepareFontAtlasPage(*page, pixelsChanged, outTextureID)) { return false; }
	uploadedAtlasRevisions[index] = page->GetRevision();
	return true;
}
