#pragma once

#include "ComponentVisualizer.h"

#include <vector>

/**
 * 에디터의 확장 지점(컴포넌트 표시, 편집 중 패널)을 담는다. EditorApplication이 값으로 소유한다.
 * 에디터가 기본 표시를 먼저 등록하고, 게임은 EditorExtensionRegistration으로 받은 등록 함수 안에서만 등록한다.
 */
class EditorExtensionRegistry
{
public:
	// 편집 중 매 프레임 부르는 ImGui 패널 함수다.
	using EditingPanelDraw = void (*)();

	/** 뷰포트 아이콘과 선 표시의 등록부다. 먼저 등록한 표시가 아이콘 우선순위에서 앞선다. */
	ComponentVisualizerRegistry& GetVisualizers() { return visualizers; }

	/** 편집 중(Play가 아닐 때) 그릴 패널을 더한다. 더한 순서대로 그린다. draw가 nullptr면 false다. */
	bool AddEditingPanel(EditingPanelDraw draw)
	{
		if (draw == nullptr) { return false; }
		editingPanels.push_back(draw);
		return true;
	}

	/** 더한 패널을 차례로 그린다. 에디터가 편집 중 OnGui에서 부른다. */
	void DrawEditingPanels() const
	{
		for (EditingPanelDraw draw : editingPanels) { draw(); }
	}

private:
	ComponentVisualizerRegistry visualizers;
	std::vector<EditingPanelDraw> editingPanels;
};

// 게임이 에디터 생성자로 넘기는 확장 등록 함수다. false면 에디터 시작이 실패한다.
using EditorExtensionRegistration = bool (*)(EditorExtensionRegistry& registry);
