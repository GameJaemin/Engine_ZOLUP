#pragma once

#include "Core/Math/Margin.h"
#include "Core/Math/Vector2.h"
#include "UI/PanelSlot.h"

#include <memory>

class CanvasPanel;

/** 부모 크기에 대한 비율(0~1)이다. 축마다 minimum과 maximum이 같으면 한 점, 다르면 그 사이로 늘어난다. */
struct Anchors
{
	Vector2 minimum;
	Vector2 maximum;
};

/** CanvasPanel 안 자식 하나의 배치 정보다. */
class CanvasPanelSlot : public PanelSlot
{
	// 생성
public:
	CanvasPanelSlot(CanvasPanel& parentPanel, std::unique_ptr<Widget> newContent);

	// 앵커와 오프셋
public:
	const Anchors& GetAnchors() const { return anchors; }
	void SetAnchors(const Anchors& newAnchors);

	/**
	 * 위젯 기준 단위다. 한 점 축에서는 left, top이 앵커에서의 위치이고 right, bottom이 크기다.
	 * 늘어나는 축에서는 앵커 경계에서 안쪽으로 들인 거리다.
	 */
	const Margin& GetOffsets() const { return offsets; }
	void SetOffsets(const Margin& newOffsets);

	// 정렬과 내용 크기 맞춤
public:
	/** 위치에 맞출 자식의 점을 자식 크기에 대한 비율로 나타낸다. (0,0)은 왼쪽 위, (1,1)은 오른쪽 아래다. 늘어나는 축에는 쓰지 않는다. */
	const Vector2& GetAlignment() const { return alignment; }
	void SetAlignment(const Vector2& newAlignment);

	/** true면 오프셋의 크기 대신 자식의 원하는 크기를 쓴다. 늘어나는 축에는 쓰지 않는다. */
	bool IsSizeToContent() const { return isSizeToContent; }
	void SetSizeToContent(bool newSizeToContent);

private:
	// 기본은 부모 왼쪽 위 한 점이다.
	Anchors anchors;
	// 기본은 위치 (0,0), 크기 100x30이다. UMG 기본값과 같다.
	Margin offsets{ 0.0f, 0.0f, 100.0f, 30.0f };
	// 기본은 자식의 왼쪽 위를 위치에 맞춘다.
	Vector2 alignment;
	bool isSizeToContent = false;
};
