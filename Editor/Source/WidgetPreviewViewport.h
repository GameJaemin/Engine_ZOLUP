#pragma once

#include "SubViewport.h"

class InputState;

/**
 * 위젯 디자이너의 미리보기 World를 렌더 타깃에 그린다. 게임 입력은 주지 않아 미리보기의 버튼이 반응하지 않는다.
 * Engine::AddViewport로 넘겨 엔진이 소유하고, WidgetDesignerPanel이 빌려 쓴다.
 */
class WidgetPreviewViewport final : public SubViewport
{
public:
	WidgetPreviewViewport();

	/** 미리보기는 보기만 하므로 입력을 주지 않는다. */
	bool BuildGameInput(const InputState& windowInput, InputState& gameInput) override;

protected:
	/** 고정 카메라로 그린다. 엔진은 장면을 그린 뷰포트에만 위젯을 그리므로 빈 장면도 그린다. */
	bool BuildVisibleSceneView(SceneView& view) override;
};
