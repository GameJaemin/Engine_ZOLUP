#pragma once

#include "Renderer/TextureRenderTarget2D.h"
#include "Viewport.h"

#include <cstdint>
#include <string>

/**
 * 자기 렌더 타깃에 그려 에디터 패널이 이미지로 보여 주는 뷰포트다.
 * 패널이 프레임마다 ResetFrameState 다음 PrepareRenderTarget을 부른 프레임에만 그린다. 패널이 그리지 않은 프레임에는 렌더 레이어를 쓰지 않는다.
 */
class SubViewport : public Viewport
{
public:
	/** 자기 렌더 타깃을 출력 대상으로 지정한다. newRenderTargetName은 렌더러 등록 이름이라 뷰포트마다 달라야 한다. */
	explicit SubViewport(std::wstring newRenderTargetName);

	/** 이번 프레임에 준비되지 않았으면 false다. 준비됐으면 BuildVisibleSceneView에 맡긴다. */
	bool BuildSceneView(SceneView& view) final;

	/** 프레임마다 패널이 그리기 전에 부른다. 이번 프레임에 PrepareRenderTarget이 성공하지 않으면 그리지 않는다. */
	void ResetFrameState() { isPreparedThisFrame = false; }

	/**
	 * DataHub 초기화 후 부른다. 렌더 타깃을 처음이면 만들고 아니면 크기를 바꾼다. 성공하면 이번 프레임에 그린다.
	 * true는 요청 접수이며 GPU 자원 준비 완료를 보장하지 않는다. 너비와 높이는 1 이상이어야 한다.
	 */
	bool PrepareRenderTarget(std::uint32_t width, std::uint32_t height);

	/** DataHub 종료 전에 렌더 타깃 해제를 요청한다. 만든 적이 없으면 바로 성공한다. 실패하면 타깃 상태를 유지한다. */
	bool ShutdownRenderTarget();

protected:
	/** 이번 프레임에 그리기로 한 때만 불린다. 그릴 값을 view에 채우고 true를 반환한다. 그리지 않으려면 false다. */
	virtual bool BuildVisibleSceneView(SceneView& view) = 0;

	/** 마지막 PrepareRenderTarget이 성공한 뒤 ResetFrameState가 불리지 않았으면 true다. */
	bool IsPreparedThisFrame() const { return isPreparedThisFrame; }

private:
	// DataHub가 이름을 참조하므로 렌더 타깃과 함께 보관한다.
	std::wstring renderTargetName;
	// 기반 Viewport의 출력 대상으로 지정한 렌더 타깃이다.
	TextureRenderTarget2D renderTarget;
	bool isPreparedThisFrame = false;
};
