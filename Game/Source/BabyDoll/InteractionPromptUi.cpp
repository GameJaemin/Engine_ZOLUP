#include "InteractionPromptUi.h"

#include "AssetManager.h"
#include "Core/Log.h"
#include "Core/Math/Vector2.h"
#include "Core/Math/Vector3.h"
#include "UI/CanvasPanel.h"
#include "UI/CanvasPanelSlot.h"
#include "UI/ImageWidget.h"
#include "UI/Margin.h"
#include "UI/TextBlock.h"
#include "UI/WidgetLayer.h"
#include "World.h"

#include <utility>

namespace
{
	// 한글 글리프가 있는 폰트다. Game/Content에는 폰트가 없어 에디터가 쓰는 Noto Sans CJK KR을 함께 쓴다.
	constexpr const char* PromptFontPath = "Editor/Content/Fonts/NotoSansCJKkr-Regular.otf";

	// 위젯 기준 단위(엔진 UI 설계 크기 1920x1080)다.
	constexpr float PromptFontSize = 26.0f;
	constexpr float PaddingX = 18.0f;
	constexpr float PaddingY = 7.0f;
	// 화면 아래에서 줄 아래 변까지의 거리다. ImGui 하단 안내 패널(아래 95~163) 위, 자막(아래 284 위쪽) 아래에 둔다.
	constexpr float LowerLineBottom = 176.0f;
	constexpr float LineSpacing = 52.0f;

	const Vector3 TextColor{ 1.0f, 1.0f, 1.0f };
	// v5 4.8: 4 m 안 비활성 안내는 회색이다.
	const Vector3 InactiveTextColor{ 0.55f, 0.57f, 0.58f };
	const Vector3 BackgroundColor{ 0.004f, 0.008f, 0.012f };
	constexpr float BackgroundAlpha = 0.72f;

	const Anchors BottomCenter{ Vector2{ 0.5f, 1.0f }, Vector2{ 0.5f, 1.0f } };
	const Vector2 BottomCenterAlignment{ 0.5f, 1.0f };
}

InteractionPromptUi::InteractionPromptUi() = default;

// World가 이미 사라졌을 수 있으므로 층에는 손대지 않는다. 붙은 위젯은 Detach로 뺀다.
InteractionPromptUi::~InteractionPromptUi() = default;

std::string InteractionPromptUi::KeyLabel(Key key)
{
	if (key >= Key::A && key <= Key::Z)
	{
		return std::string(1, static_cast<char>('A' + (static_cast<int>(key) - static_cast<int>(Key::A))));
	}
	if (key >= Key::Number0 && key <= Key::Number9)
	{
		return std::string(1, static_cast<char>('0' + (static_cast<int>(key) - static_cast<int>(Key::Number0))));
	}
	switch (key)
	{
	case Key::Space: return "Space";
	case Key::Enter: return "Enter";
	case Key::Escape: return "Esc";
	case Key::Tab: return "Tab";
	case Key::Shift: return "Shift";
	case Key::Control: return "Ctrl";
	case Key::Alt: return "Alt";
	case Key::Up: return "↑";
	case Key::Down: return "↓";
	case Key::Left: return "←";
	case Key::Right: return "→";
	case Key::MouseLeft: return "좌클릭";
	case Key::MouseRight: return "우클릭";
	case Key::MouseMiddle: return "휠 클릭";
	case Key::Period: return ".";
	default: return "?";
	}
}

std::string InteractionPromptUi::LineText(Key key, const std::string& action)
{
	return "[ " + KeyLabel(key) + " ] " + (action.empty() ? std::string("상호작용") : action);
}

void InteractionPromptUi::Build()
{
	auto panel = std::make_unique<CanvasPanel>();
	root = panel.get();
	for (Line* line : { &interactLine, &useItemLine })
	{
		auto background = std::make_unique<ImageWidget>();
		background->SetColor(BackgroundColor);
		background->SetAlpha(BackgroundAlpha);
		line->background = background.get();
		line->backgroundSlot = root->AddChildToCanvas(std::move(background));

		auto text = std::make_unique<TextBlock>();
		text->SetFont(font);
		text->SetFontSize(PromptFontSize);
		text->SetColor(TextColor);
		line->text = text.get();
		line->textSlot = root->AddChildToCanvas(std::move(text));

		for (CanvasPanelSlot* slot : { line->backgroundSlot, line->textSlot })
		{
			if (slot == nullptr) { continue; }
			slot->SetAnchors(BottomCenter);
			slot->SetAlignment(BottomCenterAlignment);
		}
		if (line->textSlot != nullptr) { line->textSlot->SetSizeToContent(true); }
	}
	detachedRoot = std::move(panel);
}

void InteractionPromptUi::PlaceLine(Line& line, const std::string& text, bool shown, float bottom, bool active, float scale, float shake)
{
	if (line.background == nullptr || line.text == nullptr || line.backgroundSlot == nullptr || line.textSlot == nullptr) { return; }
	if (line.text->GetText() != text) { line.text->SetText(text); }
	line.text->SetColor(active ? TextColor : InactiveTextColor);
	line.text->SetFontSize(PromptFontSize * scale);
	line.text->SetAlpha(shown ? 1.0f : 0.0f);
	line.background->SetAlpha(shown ? BackgroundAlpha : 0.0f);

	// 글자 크기는 지난 배치 결과다. 문구가 처음 바뀐 한 프레임만 배경이 늦게 맞춰진다.
	const Vector2 textSize = line.text->GetDesiredSize();
	const Vector2 backgroundSize{ textSize.x + PaddingX * 2.0f, textSize.y + PaddingY * 2.0f };
	line.backgroundSlot->SetOffsets(Margin{ shake, -bottom, shown ? backgroundSize.x : 0.0f, shown ? backgroundSize.y : 0.0f });
	line.textSlot->SetOffsets(Margin{ shake, -(bottom + PaddingY), 0.0f, 0.0f });
}

void InteractionPromptUi::Update(World* world, const InteractionPromptState& state)
{
	if (world == nullptr) { return; }
	if (attachedWorld != nullptr && attachedWorld != world) { Detach(); }

	const bool visible = state.interact || state.useItem;
	if (!visible)
	{
		Detach();
		return;
	}

	if (!fontRequested)
	{
		fontRequested = true;
		font = AssetManager::Get().LoadFont(PromptFontPath);
		if (font == nullptr) { Log::Write(LogLevel::Warning, "BabyDoll", std::string("Interaction prompt font could not be loaded: ") + PromptFontPath); }
	}
	if (root == nullptr) { Build(); }

	// 아이템 줄이 아래, 상호작용 줄이 그 위다. 한 줄만 보이면 아래 자리에 둔다.
	const float interactBottom = state.useItem ? LowerLineBottom + LineSpacing : LowerLineBottom;
	PlaceLine(interactLine, LineText(state.interactKey, state.interactAction), state.interact, interactBottom, state.interactActive, state.interactScale, state.shakeOffset);
	PlaceLine(useItemLine, LineText(state.useItemKey, state.useItemAction.empty() ? std::string("내려놓기") : state.useItemAction), state.useItem, LowerLineBottom);

	if (attachedWorld == nullptr && detachedRoot)
	{
		if (world->GetWidgetLayer().AddRootWidget(std::move(detachedRoot)) != nullptr) { attachedWorld = world; }
		else
		{
			// 층이 받지 않으면 위젯은 이미 파괴되었다. 다음 프레임에 다시 만든다.
			root = nullptr;
			interactLine = {};
			useItemLine = {};
		}
	}
}

void InteractionPromptUi::Detach()
{
	if (attachedWorld == nullptr || root == nullptr) { attachedWorld = nullptr; return; }
	detachedRoot = attachedWorld->GetWidgetLayer().RemoveRootWidget(*root);
	attachedWorld = nullptr;
	if (!detachedRoot)
	{
		// 층이 이미 위젯을 놓았다. 남은 포인터를 쓰지 않도록 처음부터 다시 만든다.
		root = nullptr;
		interactLine = {};
		useItemLine = {};
	}
}
