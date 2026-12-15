#include "SubViewportImage.h"

#include "AssetPreviewViewport.h"
#include "Core/Math/Vector3.h"
#include "PreviewScene.h"
#include "SubViewport.h"

#include <imgui.h>

#include <cmath>

namespace
{
	// 창 너비 중 미리보기 칸이 차지하는 비율이다.
	constexpr float PreviewWidthRatio = 0.5f;

	// 하늘을 끄면 배경 색 칸을 보인다. 하늘이 없을 때도 실제 배경이 색이므로 색 칸을 보인다.
	void DrawPreviewBackgroundOptions(PreviewScene& scene, AssetPreviewViewport& viewport)
	{
		bool skyVisible = scene.IsSkyVisible();
		if (ImGui::Checkbox("Sky", &skyVisible)) { scene.SetSkyVisible(skyVisible); }
		if (skyVisible) { return; }

		ImGui::SameLine();
		const Vector3& color = viewport.GetBackgroundColor();
		float values[3]{ color.x, color.y, color.z };
		if (ImGui::ColorEdit3("Background", values, ImGuiColorEditFlags_NoInputs))
		{
			viewport.SetBackgroundColor(Vector3{ values[0], values[1], values[2] });
		}
	}
}

bool DrawSubViewportImage(SubViewport& viewport, std::uint32_t width, std::uint32_t height, const char* id)
{
	if (!viewport.PrepareRenderTarget(width, height))
	{
		ImGui::TextUnformatted("Could not prepare the preview render target.");
		return false;
	}

	const Hakko::DataHub::TexID textureID = viewport.GetRenderTarget()->FindTextureID();
	if (textureID == 0) { return false; }

	// 보이지 않는 버튼이 마우스를 받아, 이미지 위에서 끌 때 창이 함께 움직이지 않게 한다. 이미지는 그 자리에 그린다.
	const ImVec2 imageSize{ static_cast<float>(width), static_cast<float>(height) };
	ImGui::InvisibleButton(id, imageSize);
	const ImVec2 imageMin = ImGui::GetItemRectMin();
	ImGui::GetWindowDrawList()->AddImage(static_cast<ImTextureID>(textureID), imageMin, ImVec2{ imageMin.x + imageSize.x, imageMin.y + imageSize.y });
	return true;
}

void DrawAssetPreviewImage(AssetPreviewViewport& viewport, float width, float height)
{
	if (width < 1.0f || height < 1.0f) { return; }
	if (!DrawSubViewportImage(viewport, static_cast<std::uint32_t>(width), static_cast<std::uint32_t>(height), "##AssetPreview")) { return; }

	// 누른 채 이미지 밖으로 나가도 버튼이 활성이라 계속 돈다.
	const ImGuiIO& io = ImGui::GetIO();
	if (ImGui::IsItemActive() && ImGui::IsMouseDragging(ImGuiMouseButton_Left, 0.0f)) { viewport.Orbit(io.MouseDelta.x, io.MouseDelta.y); }
	if (ImGui::IsItemHovered() && io.MouseWheel != 0.0f) { viewport.Zoom(io.MouseWheel); }
}

void DrawAssetPreviewPane(PreviewScene& scene, AssetPreviewViewport& viewport)
{
	const float previewWidth = std::floor(ImGui::GetContentRegionAvail().x * PreviewWidthRatio);
	if (ImGui::BeginChild("Preview", ImVec2{ previewWidth, 0.0f }))
	{
		DrawPreviewBackgroundOptions(scene, viewport);
		const ImVec2 previewSize = ImGui::GetContentRegionAvail();
		DrawAssetPreviewImage(viewport, previewSize.x, previewSize.y);
	}
	ImGui::EndChild();
	ImGui::SameLine();
}
