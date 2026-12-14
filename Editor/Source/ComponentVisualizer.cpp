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
	if (visualizer.drawLines && (visualizer.showName.empty() || visualizer.showCategory.empty())) { return false; }

	const bool isRegistered = std::any_of(entries.begin(), entries.end(), [type](const Entry& entry) { return entry.type == type; });
	if (isRegistered) { return false; }

	if (visualizer.drawLines)
	{
		// 같은 showName이 이미 있으면 같은 묶음일 때만 받는다. 체크박스 하나가 두 묶음에 나뉘지 않게 한다.
		const auto hasShowName = [&visualizer](const VisualizerShowGroup& group)
		{
			return std::find(group.showNames.begin(), group.showNames.end(), visualizer.showName) != group.showNames.end();
		};
		const auto sameNameGroup = std::find_if(showGroups.begin(), showGroups.end(), hasShowName);
		if (sameNameGroup != showGroups.end() && sameNameGroup->category != visualizer.showCategory) { return false; }

		if (sameNameGroup == showGroups.end())
		{
			auto group = std::find_if(showGroups.begin(), showGroups.end(), [&visualizer](const VisualizerShowGroup& candidate) { return candidate.category == visualizer.showCategory; });
			if (group == showGroups.end()) { group = showGroups.insert(showGroups.end(), VisualizerShowGroup{ visualizer.showCategory, {} }); }
			group->showNames.push_back(visualizer.showName);
		}
	}

	// 대부분의 표시는 컴포넌트가 붙은 객체에 아이콘을 둔다. CollectIcons가 한 경로로 다루도록 기본 함수를 채운다.
	if (visualizer.drawIcon && !visualizer.iconTargets)
	{
		visualizer.iconTargets = [](const Component& component, std::vector<const GameObject*>& outTargets) { outTargets.push_back(component.GetGameObject()); };
	}

	entries.push_back(Entry{ type, std::move(isInstance), std::move(visualizer) });
	return true;
}

std::unordered_map<const GameObject*, const ComponentVisualizer*> ComponentVisualizerRegistry::CollectIcons(const World& world) const
{
	std::unordered_map<const GameObject*, const ComponentVisualizer*> icons;
	std::vector<const GameObject*> targets;
	// 등록 순서대로 돌고 이미 받은 객체는 건너뛰므로 먼저 등록한 표시가 이긴다.
	for (const Entry& entry : entries)
	{
		if (!entry.visualizer.drawIcon) { continue; }
		for (const std::unique_ptr<GameObject>& object : world.GetGameObjects())
		{
			if (object->IsPendingDestroy()) { continue; }
			for (const std::unique_ptr<Component>& component : object->GetComponents())
			{
				if (!entry.isInstance(*component)) { continue; }
				targets.clear();
				entry.visualizer.iconTargets(*component, targets);
				for (const GameObject* target : targets)
				{
					if (target != nullptr) { icons.try_emplace(target, &entry.visualizer); }
				}
			}
		}
	}
	return icons;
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
