#include "StatsPanel.h"

#include "GameObject.h"
#include "World.h"

#include <imgui.h>

#include <cfloat>
#include <cstddef>
#include <memory>

namespace
{
	// 그래프 세로 범위의 위쪽 끝(ms)이다. 30 FPS의 프레임 시간이며, 60 FPS면 선이 가운데쯤에 온다. 더 긴 프레임은 위쪽 끝에 붙는다.
	constexpr float GraphMaxMs = 1000.0f / 30.0f;
	// 그래프 높이(배율 100% 기준 픽셀)다. 쓸 때 모니터 DPI 배율을 곱한다.
	constexpr float GraphHeight = 60.0f;
}

void StatsPanel::Draw(const World& world, bool& isOpen)
{
	if (!isOpen) { return; }

	// 창이 접혔거나 다른 탭 뒤에 있어도 그래프가 끊기지 않게 Begin 앞에서 쌓는다.
	const ImGuiIO& io = ImGui::GetIO();
	frameTimesMs[nextFrameIndex] = io.DeltaTime * 1000.0f;
	nextFrameIndex = (nextFrameIndex + 1) % FrameHistoryCount;

	if (ImGui::Begin(WindowName, &isOpen))
	{
		// Framerate는 ImGui가 최근 프레임들의 평균으로 내는 값이라 숫자가 프레임마다 떨리지 않는다.
		const float averageMs = io.Framerate > 0.0f ? 1000.0f / io.Framerate : 0.0f;
		ImGui::Text("Frame: %.2f ms (%.0f FPS)", averageMs, io.Framerate);

		// values_offset에 가장 오래된 값의 자리를 넘기면 왼쪽이 오래된 값, 오른쪽이 최신 값으로 그려진다. 너비 -FLT_MIN은 창 너비를 채운다.
		ImGui::PlotLines("##FrameTimes", frameTimesMs.data(), FrameHistoryCount, nextFrameIndex, nullptr, 0.0f, GraphMaxMs, ImVec2(-FLT_MIN, GraphHeight * ImGui::GetStyle().FontScaleDpi));

		// 삭제 예정 객체는 이번 프레임 끝에 사라지므로 세지 않는다.
		std::size_t gameObjectCount = 0;
		std::size_t componentCount = 0;
		for (const std::unique_ptr<GameObject>& object : world.GetGameObjects())
		{
			if (object->IsPendingDestroy()) { continue; }
			++gameObjectCount;
			componentCount += object->GetComponents().size();
		}
		ImGui::Text("GameObjects: %zu", gameObjectCount);
		ImGui::Text("Components: %zu", componentCount);
	}
	ImGui::End();
}
