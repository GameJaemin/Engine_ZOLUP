#pragma once

#include "Renderer/TextureRenderTarget2D.h"
#include "Viewport.h"

#include <cstdint>

class InputState;

/**
 * 위젯 디자이너의 미리보기 World를 렌더 타깃에 그린다. 게임 입력은 주지 않아 미리보기의 버튼이 반응하지 않는다.
 * Engine::AddViewport로 넘겨 엔진이 소유하고, WidgetDesignerPanel이 빌려 쓴다.
 */
class WidgetPreviewViewport final : public Viewport
{
public:
	WidgetPreviewViewport();

	/** 패널이 이번 프레임에 렌더 타깃을 준비했을 때만 고정 카메라로 그린다. 엔진은 장면을 그린 뷰포트에만 위젯을 그리므로 빈 장면도 그린다. */
	bool BuildSceneView(SceneView& view) override;

	/** 미리보기는 보기만 하므로 입력을 주지 않는다. */
	bool BuildGameInput(const InputState& windowInput, InputState& gameInput) override;

	/** 프레임마다 패널이 그리기 전에 부른다. 이번 프레임에 PrepareRenderTarget이 불리지 않으면 그리지 않는다. */
	void ResetFrameState() { shouldRender = false; }

	/** 렌더 타깃을 처음이면 만들고 아니면 크기를 바꾼다. 성공하면 이번 프레임에 그린다. 너비와 높이는 1 이상이어야 한다. */
	bool PrepareRenderTarget(std::uint32_t width, std::uint32_t height);

	/** 렌더 타깃 해제를 요청한다. 만든 적이 없으면 바로 성공한다. */
	bool ShutdownRenderTarget();

private:
	TextureRenderTarget2D renderTarget;
	bool shouldRender = false;
};
