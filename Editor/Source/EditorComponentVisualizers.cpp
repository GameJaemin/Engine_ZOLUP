#include "EditorComponentVisualizers.h"

#include "ColliderVisualizer.h"
#include "Component/AudioComponent.h"
#include "Component/AudioListenerComponent.h"
#include "Component/CameraComponent.h"
#include "Component/ParticleSystemComponent.h"
#include "ComponentVisualizer.h"
#include "LightVisualizer.h"
#include "ReflectionCaptureVisualizer.h"

#include <imgui.h>

#include <numbers>

// 아이콘만 있는 표시는 이 파일에 두고, 선처럼 자기 도우미 함수와 상수를 가진 표시는 <이름>Visualizer 파일로 나눈다.
namespace
{
	// 아이콘 모양 함수의 center는 아이콘 중심의 ImGui 화면 좌표이며 y는 아래로 갈수록 커진다.

	void DrawCameraIcon(ImDrawList& drawList, const ImVec2& center, ImU32 color)
	{
		const float x = center.x;
		const float y = center.y;
		drawList.AddRectFilled(ImVec2{ x - 7.0f, y - 4.0f }, ImVec2{ x + 2.0f, y + 4.0f }, color, 1.0f);
		drawList.AddQuadFilled(ImVec2{ x + 2.0f, y - 2.0f }, ImVec2{ x + 7.0f, y - 4.0f }, ImVec2{ x + 7.0f, y + 4.0f }, ImVec2{ x + 2.0f, y + 2.0f }, color);
	}

	/** 헤드폰 모양: 머리띠 반원과 양쪽 귀덮개. pi부터 2 * pi까지가 화면 위쪽 반원이다. */
	void DrawAudioListenerIcon(ImDrawList& drawList, const ImVec2& center, ImU32 color)
	{
		const float x = center.x;
		const float y = center.y;
		drawList.PathArcTo(ImVec2{ x, y + 1.0f }, 6.0f, std::numbers::pi_v<float>, 2.0f * std::numbers::pi_v<float>);
		drawList.PathStroke(color, 0, 1.5f);
		drawList.AddRectFilled(ImVec2{ x - 7.5f, y }, ImVec2{ x - 4.0f, y + 6.0f }, color, 1.0f);
		drawList.AddRectFilled(ImVec2{ x + 4.0f, y }, ImVec2{ x + 7.5f, y + 6.0f }, color, 1.0f);
	}

	/** 스피커 모양 */
	void DrawAudioIcon(ImDrawList& drawList, const ImVec2& center, ImU32 color)
	{
		const float x = center.x;
		const float y = center.y;
		drawList.AddRectFilled(ImVec2{ x - 6.0f, y - 3.0f }, ImVec2{ x - 2.0f, y + 3.0f }, color);
		drawList.AddQuadFilled(ImVec2{ x - 2.0f, y - 3.0f }, ImVec2{ x + 4.0f, y - 7.0f }, ImVec2{ x + 4.0f, y + 7.0f }, ImVec2{ x - 2.0f, y + 3.0f }, color);
	}

	/** 불꽃 모양: 아래쪽 큰 점과 위로 퍼지는 작은 점 세 개 */
	void DrawParticleSystemIcon(ImDrawList& drawList, const ImVec2& center, ImU32 color)
	{
		const float x = center.x;
		const float y = center.y;
		drawList.AddCircleFilled(ImVec2{ x, y + 4.0f }, 2.5f, color);
		drawList.AddCircleFilled(ImVec2{ x - 5.0f, y - 2.0f }, 1.8f, color);
		drawList.AddCircleFilled(ImVec2{ x, y - 5.0f }, 1.8f, color);
		drawList.AddCircleFilled(ImVec2{ x + 5.0f, y - 2.0f }, 1.8f, color);
	}
}

bool RegisterEditorComponentVisualizers(ComponentVisualizerRegistry& registry)
{
	// 한 객체에 여러 개가 붙으면 먼저 등록한 아이콘이 보이므로 이 순서가 아이콘 우선순위다. 선 표시의 Show 팝업 순서도 이 순서를 따른다.
	if (!registry.Register<CameraComponent>({ .drawIcon = DrawCameraIcon })) { return false; }
	if (!RegisterLightVisualizers(registry)) { return false; }
	if (!registry.Register<AudioListenerComponent>({ .drawIcon = DrawAudioListenerIcon })) { return false; }
	if (!registry.Register<AudioComponent>({ .drawIcon = DrawAudioIcon })) { return false; }
	if (!registry.Register<ParticleSystemComponent>({ .drawIcon = DrawParticleSystemIcon })) { return false; }
	if (!RegisterReflectionCaptureVisualizer(registry)) { return false; }
	return RegisterColliderVisualizer(registry);
}
