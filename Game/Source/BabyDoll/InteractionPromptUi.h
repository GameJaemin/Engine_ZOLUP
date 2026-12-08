#pragma once

#include "Input/Key.h"

#include <memory>
#include <string>

class CanvasPanel;
class CanvasPanelSlot;
class Font;
class ImageWidget;
class TextBlock;
class Widget;
class World;

/** 이번 프레임에 보여 줄 상호작용 안내다. 키는 PrototypeInputAdapter의 실제 바인딩을 넣는다. */
struct InteractionPromptState
{
	bool interact = false;
	bool useItem = false;
	Key interactKey = Key::Unknown;
	Key useItemKey = Key::Unknown;
	// v5 4.8: 고정 행동 이름(들기, 문 열기 …). 비어 있으면 "상호작용"이다.
	std::string interactAction;
	std::string useItemAction;
	// false면 회색 비활성 안내다(사용 반경 밖 표시 반경 안, 또는 잠긴 대상). 눌러도 동작하지 않는다.
	bool interactActive = true;
	// 활성이 될 때 잠깐 커졌다 돌아오는 배율(InteractPopTime)이다.
	float interactScale = 1.0f;
	float shakeOffset = 0.0f;
};

/**
 * 엔진 위젯(WidgetLayer/CanvasPanel/TextBlock)으로 화면 아래 가운데에 상호작용 안내 줄을 그린다.
 * 위젯은 World의 WidgetLayer가 소유하고, 엔진이 그 World를 보여 주는 뷰포트마다 배치·그린다.
 * World가 사라지기 전에 Detach를 호출해야 한다. 메인 스레드에서 사용한다.
 */
class InteractionPromptUi
{
public:
	InteractionPromptUi();
	~InteractionPromptUi();

	InteractionPromptUi(const InteractionPromptUi&) = delete;
	InteractionPromptUi& operator=(const InteractionPromptUi&) = delete;

	/** world의 위젯 층에 안내를 맞춘다. 보일 줄이 없으면 층에서 뺀다. world가 nullptr이면 아무것도 하지 않는다. */
	void Update(World* world, const InteractionPromptState& state);

	/** 붙인 World의 위젯 층에서 안내를 뺀다. 그 World가 아직 살아 있을 때 호출한다. */
	void Detach();

	/** 안내 문구에 쓰는 키 이름이다. 예: Key::T -> "T". */
	static std::string KeyLabel(Key key);

	/** 안내 한 줄 문구다. 예: (T, "문 열기") -> "[ T ] 문 열기". */
	static std::string LineText(Key key, const std::string& action);

private:
	struct Line
	{
		CanvasPanelSlot* backgroundSlot = nullptr;
		ImageWidget* background = nullptr;
		CanvasPanelSlot* textSlot = nullptr;
		TextBlock* text = nullptr;
	};

	void Build();
	void PlaceLine(Line& line, const std::string& text, bool shown, float bottom, bool active = true, float scale = 1.0f, float shake = 0.0f);

private:
	// 층에서 빠져 있을 때 소유한다. 붙어 있으면 비어 있고 attachedWorld의 층이 소유한다.
	std::unique_ptr<Widget> detachedRoot;
	// 비소유. 루트 위젯과 자식 위젯이다.
	CanvasPanel* root = nullptr;
	World* attachedWorld = nullptr;
	Line interactLine;
	Line useItemLine;
	std::shared_ptr<const Font> font;
	bool fontRequested = false;
};
