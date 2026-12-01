#include "UI/CanvasPanelSlot.h"

#include "UI/CanvasPanel.h"

#include <utility>

CanvasPanelSlot::CanvasPanelSlot(CanvasPanel& parentPanel, std::unique_ptr<Widget> newContent) : PanelSlot(parentPanel, std::move(newContent))
{
}

void CanvasPanelSlot::SetAnchors(const Anchors& newAnchors)
{
	anchors = newAnchors;
}

void CanvasPanelSlot::SetOffsets(const Margin& newOffsets)
{
	offsets = newOffsets;
}

void CanvasPanelSlot::SetAlignment(const Vector2& newAlignment)
{
	alignment = newAlignment;
}

void CanvasPanelSlot::SetSizeToContent(bool newSizeToContent)
{
	isSizeToContent = newSizeToContent;
}
