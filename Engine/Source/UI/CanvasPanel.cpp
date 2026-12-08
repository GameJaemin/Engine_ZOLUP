#include "UI/CanvasPanel.h"

#include "UI/CanvasPanelSlot.h"

#include <algorithm>
#include <cmath>
#include <cstddef>
#include <utility>
#include <vector>

namespace
{
	// 한 축의 배치 결과다. 부모 위젯 기준 단위다.
	struct AxisLayout
	{
		float position = 0.0f;
		float size = 0.0f;
	};

	// 한 축의 위치와 크기를 계산한다. contentSize는 한 점 축에서 쓸 자식 크기다.
	AxisLayout ArrangeAxis(float anchorMin, float anchorMax, float offsetStart, float offsetEnd, float contentSize, float alignment, float parentSize)
	{
		const float anchorStart = anchorMin * parentSize;
		if (anchorMin != anchorMax)
		{
			// 늘어나는 축: 두 앵커 사이에서 양쪽 오프셋만큼 안쪽으로 들인다.
			const float position = anchorStart + offsetStart;
			return AxisLayout{ position, anchorMax * parentSize - offsetEnd - position };
		}

		// 한 점 축: 앵커에서 오프셋만큼 옮긴 점에 자식의 alignment 점을 맞춘다.
		return AxisLayout{ anchorStart + offsetStart - contentSize * alignment, contentSize };
	}

	// 한 점 축에서 쓸 자식 크기다.
	Vector2 GetContentSize(const CanvasPanelSlot& slot)
	{
		if (slot.IsSizeToContent()) { return slot.GetContent().GetDesiredSize(); }
		return Vector2{ slot.GetOffsets().right, slot.GetOffsets().bottom };
	}

	// 한 점 앵커가 부모 가장자리(0 또는 1)에 붙어 있으면 true다.
	bool IsDockedToEdge(float anchorMin, float anchorMax)
	{
		return anchorMin == anchorMax && (anchorMin == 0.0f || anchorMin == 1.0f);
	}

	// 한 축에서 자식을 설정대로 놓으려면 부모에 필요한 크기다.
	float ComputeRequiredParentSize(float anchorMin, float anchorMax, float offsetStart, float offsetEnd, float contentSize, float childDesiredSize)
	{
		if (anchorMin != anchorMax)
		{
			// 늘어나는 축: 자식 크기 = 앵커 폭 * 부모 크기 - 양쪽 오프셋을 부모 크기에 대해 푼다.
			return (childDesiredSize + offsetStart + offsetEnd) / std::fabs(anchorMax - anchorMin);
		}

		// 한 점 축: 가장자리에 붙었으면 가장자리에서 떨어진 거리만큼 더 필요하다.
		return contentSize + (IsDockedToEdge(anchorMin, anchorMax) ? std::fabs(offsetStart) : 0.0f);
	}
}

CanvasPanelSlot* CanvasPanel::AddChildToCanvas(std::unique_ptr<Widget> newChild)
{
	// CreateSlot이 항상 CanvasPanelSlot을 만들므로 안전하다.
	return static_cast<CanvasPanelSlot*>(AddChild(std::move(newChild)));
}

std::unique_ptr<PanelSlot> CanvasPanel::CreateSlot(std::unique_ptr<Widget> newChild)
{
	return std::make_unique<CanvasPanelSlot>(*this, std::move(newChild));
}

Vector2 CanvasPanel::ComputeDesiredSize(float) const
{
	// 모든 자식이 설정대로 들어가는 가장 작은 크기다. 자식의 원하는 크기에 이미 배율이 반영되어 있어 여기서는 배율을 쓰지 않는다.
	Vector2 result;
	for (std::size_t index = 0; index < GetSlotCount(); ++index)
	{
		const CanvasPanelSlot& slot = GetCanvasSlotAt(index);
		const Anchors& anchors = slot.GetAnchors();
		const Margin& offsets = slot.GetOffsets();
		const Vector2 contentSize = GetContentSize(slot);
		const Vector2& childDesiredSize = slot.GetContent().GetDesiredSize();

		result.x = std::max(result.x, ComputeRequiredParentSize(anchors.minimum.x, anchors.maximum.x, offsets.left, offsets.right, contentSize.x, childDesiredSize.x));
		result.y = std::max(result.y, ComputeRequiredParentSize(anchors.minimum.y, anchors.maximum.y, offsets.top, offsets.bottom, contentSize.y, childDesiredSize.y));
	}
	return result;
}

void CanvasPanel::ArrangeChildren(const Geometry& allottedGeometry, std::vector<Geometry>& outChildGeometries) const
{
	const Vector2& parentSize = allottedGeometry.GetLocalSize();
	for (std::size_t index = 0; index < GetSlotCount(); ++index)
	{
		const CanvasPanelSlot& slot = GetCanvasSlotAt(index);
		const Anchors& anchors = slot.GetAnchors();
		const Margin& offsets = slot.GetOffsets();
		const Vector2& alignment = slot.GetAlignment();
		const Vector2 contentSize = GetContentSize(slot);

		const AxisLayout x = ArrangeAxis(anchors.minimum.x, anchors.maximum.x, offsets.left, offsets.right, contentSize.x, alignment.x, parentSize.x);
		const AxisLayout y = ArrangeAxis(anchors.minimum.y, anchors.maximum.y, offsets.top, offsets.bottom, contentSize.y, alignment.y, parentSize.y);
		outChildGeometries.push_back(allottedGeometry.MakeChild(Vector2{ x.size, y.size }, LayoutTransform{ 1.0f, Vector2{ x.position, y.position } }));
	}
}

const CanvasPanelSlot& CanvasPanel::GetCanvasSlotAt(std::size_t index) const
{
	// CreateSlot이 항상 CanvasPanelSlot을 만들므로 안전하다.
	return static_cast<const CanvasPanelSlot&>(GetSlotAt(index));
}
