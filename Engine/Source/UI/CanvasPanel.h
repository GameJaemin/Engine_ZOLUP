#pragma once

#include "UI/PanelWidget.h"

#include <cstddef>
#include <memory>
#include <vector>

class CanvasPanelSlot;

/** 자식을 앵커와 오프셋으로 놓는 패널이다. 뒤에 추가한 자식이 위에 그려진다. */
class CanvasPanel : public PanelWidget
{
public:
	/** 자식을 붙이고 만든 캔버스 슬롯을 빌려준다. 실패 조건은 AddChild와 같다. */
	CanvasPanelSlot* AddChildToCanvas(std::unique_ptr<Widget> newChild);

protected:
	std::unique_ptr<PanelSlot> CreateSlot(std::unique_ptr<Widget> newChild) override;
	Vector2 ComputeDesiredSize(float layoutScale) const override;
	void ArrangeChildren(const Geometry& allottedGeometry, std::vector<Geometry>& outChildGeometries) const override;

private:
	/** index는 GetSlotCount()보다 작아야 한다. */
	const CanvasPanelSlot& GetCanvasSlotAt(std::size_t index) const;
};
