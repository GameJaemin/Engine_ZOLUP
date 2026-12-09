#include "ComponentVisualizer.h"

#include "EditorSelection.h"
#include "EditorVisibility.h"
#include "GameObject.h"
#include "World.h"

#include <algorithm>
#include <cassert>
#include <memory>
#include <utility>

ComponentVisualizerRegistry* ComponentVisualizerRegistry::instance = nullptr;

ComponentVisualizerRegistry::ComponentVisualizerRegistry()
{
	assert(instance == nullptr && "ComponentVisualizerRegistry는 한 번에 하나만 존재해야 한다.");
	instance = this;
}

ComponentVisualizerRegistry::~ComponentVisualizerRegistry()
{
	if (instance == this) { instance = nullptr; }
}

ComponentVisualizerRegistry& ComponentVisualizerRegistry::Get()
{
	assert(instance != nullptr && "ComponentVisualizerRegistry가 없을 때 Get을 호출했다.");
	return *instance;
}

bool ComponentVisualizerRegistry::AddEntry(std::type_index type, std::function<bool(const Component&)> isInstance, ComponentVisualizer visualizer)
{
	if (!visualizer.drawIcon && !visualizer.drawLines) { return false; }
	if (visualizer.drawLines && visualizer.showName.empty()) { return false; }

	const bool isRegistered = std::any_of(entries.begin(), entries.end(), [type](const Entry& entry) { return entry.type == type; });
	if (isRegistered) { return false; }

	const bool isNewShowName = visualizer.drawLines && std::find(showNames.begin(), showNames.end(), visualizer.showName) == showNames.end();
	if (isNewShowName) { showNames.push_back(visualizer.showName); }

	entries.push_back(Entry{ type, std::move(isInstance), std::move(visualizer) });
	return true;
}

const ComponentVisualizer* ComponentVisualizerRegistry::FindIcon(const GameObject& gameObject) const
{
	for (const Entry& entry : entries)
	{
		if (!entry.visualizer.drawIcon) { continue; }
		for (const std::unique_ptr<Component>& component : gameObject.GetComponents())
		{
			if (entry.isInstance(*component)) { return &entry.visualizer; }
		}
	}
	return nullptr;
}

void ComponentVisualizerRegistry::DrawLines(const World& world, const EditorSelection& selection, const EditorVisibility& visibility,
	const CameraViewInfo& cameraViewInfo, const ImVec2& imageMin, const ImVec2& imageMax,
	const std::set<std::string>& hiddenShowNames) const
{
	// 색과 굵기는 표시마다 복사본에 정하므로 여기서는 기본값으로 둔다.
	GizmoView baseView;
	if (!MakeGizmoView(cameraViewInfo, imageMin, imageMax, IM_COL32_WHITE, 1.0f, baseView)) { return; }

	baseView.drawList->PushClipRect(imageMin, imageMax, true);
	for (const std::unique_ptr<GameObject>& object : world.GetGameObjects())
	{
		const GameObject& gameObject = *object;
		if (gameObject.IsPendingDestroy()) { continue; }
		if (visibility.IsHidden(gameObject) || !gameObject.IsActiveInHierarchy()) { continue; }

		VisualizerSelection relation = VisualizerSelection::None;
		if (selection.IsSelected(&gameObject)) { relation = VisualizerSelection::Selected; }
		else if (selection.HasSelectedAncestor(gameObject)) { relation = VisualizerSelection::UnderSelected; }

		for (const std::unique_ptr<Component>& component : gameObject.GetComponents())
		{
			for (const Entry& entry : entries)
			{
				if (!entry.visualizer.drawLines) { continue; }
				if (hiddenShowNames.contains(entry.visualizer.showName)) { continue; }
				if (!entry.isInstance(*component)) { continue; }
				entry.visualizer.drawLines(*component, baseView, relation);
			}
		}
	}
	baseView.drawList->PopClipRect();
}
