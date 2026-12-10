#pragma once

#include "Core/Math/Margin.h"
#include "Core/Math/Vector2.h"
#include "EditorUndoRedo.h"
#include "UI/WidgetTree.h"

#include <cstddef>
#include <memory>
#include <optional>
#include <string>
#include <string_view>
#include <vector>

class Widget;
class WidgetPreviewViewport;
class WorldContext;

/**
 * UI 파일(.widget.json) 하나를 열어 위젯 트리와 미리보기를 보여 주는 창이다. 한 번에 파일 하나만 연다.
 * 미리보기는 열린 데이터로 위젯을 새로 만들어 미리보기 World의 위젯 층에 붙이고, 엔진의 UI 배치와 그리기로 보여 준다.
 * Details에서 값을 바꾸면 미리보기 위젯의 setter로 먼저 검사하고, 받아들여진 값만 데이터에 넣은 뒤 미리보기를 데이터에서 다시 만든다.
 * 파일이 열려 있는 동안 편집 이력(EditorUndoRedo)에 문서로 등록되어, Undo와 Redo는 이력이 부른다.
 */
class WidgetDesignerPanel : public EditorUndoTarget
{
public:
	/**
	 * 미리보기 칸, 뷰포트, 편집 이력을 받는다. 칸과 뷰포트는 엔진이 소유하며, 셋 모두 Shutdown까지 살아 있어야 한다.
	 * 칸에는 World가 있어야 한다.
	 */
	void Initialize(WorldContext& newPreviewContext, WidgetPreviewViewport& newPreviewViewport, EditorUndoRedo& newUndoRedo);

	/** 저장소 기준 UTF-8 상대 경로의 UI 파일을 디스크에서 읽어 연다. 실패하면 로그를 남기고 열려 있던 파일을 그대로 둔다. */
	bool Open(const std::string& newRelativePath);

	/**
	 * 호출자는 유효한 ImGui Context에서 NewFrame 이후, Render 전에 프레임마다 호출한다.
	 * 열린 파일이 있을 때만 창을 그린다. 창의 X 버튼을 누르면 바뀐 내용이 없을 때 파일을 닫고, 있으면 닫기 요청만 남긴다.
	 */
	void Draw();

	/** document를 열린 파일에 쓰고 그 파일의 캐시를 버린다. 성공하면 바뀜 표시를 지우고, 실패하면 로그를 남긴다. 프레임 사이에 부른다. */
	bool Save();

	/** 저장하지 않은 변경을 버리고 파일을 닫으며 미리보기를 비운다. */
	void Close();

	/** 다음 프레임에 창을 앞으로 가져온다. */
	void Focus();

	/** 저장 버튼이나 Ctrl+S가 남긴 저장 요청을 꺼내고 비운다. */
	bool TakeSaveRequest();

	/** 바뀐 내용이 있을 때 X 버튼이 남긴 닫기 요청을 꺼내고 비운다. */
	bool TakeCloseRequest();

	/** 열거나 저장한 뒤 바뀐 내용이 있으면 true다. Undo로 그 시점에 돌아오면 다시 false다. 열린 파일이 없으면 false다. */
	bool HasUnsavedChanges() const;

	/** 열린 파일의 저장소 기준 경로다. 열린 파일이 없으면 비어 있다. */
	const std::string& GetRelativePath() const { return relativePath; }

	/** 편집 이력에서 등록을 풀고 미리보기 렌더 타깃 해제를 요청한다. 미리보기 World와 뷰포트는 엔진이 정리한다. */
	void Shutdown();

	/** 열린 파일의 데이터와 선택을 찍는다. */
	std::shared_ptr<const EditorUndoState> CaptureUndoState() override;

	/** 데이터와 선택을 state로 바꾸고, 끌기, 대기 중인 트리 편집, 이름 입력을 버린 뒤 미리보기를 다시 만든다. 프레임 사이에 불린다. */
	bool RestoreUndoState(const EditorUndoState& state) override;

	/** 열린 파일이 있으면 true다. */
	bool CanRestoreUndoState() const override { return !relativePath.empty(); }

public:
	static constexpr const char* WindowName = "Widget Designer";

private:
	void DrawTreeNode(const WidgetNodeData& node, std::vector<std::size_t>& path);
	/** 트리 줄의 우클릭 메뉴(자식 추가, 삭제)다. 고른 작업은 pendingTreeEdit에 남긴다. */
	void DrawTreeContextMenu(const std::vector<std::size_t>& path);
	/** 트리 줄을 끌기 시작하고, 끌고 온 줄을 이 줄의 앞, 안, 뒤에 놓는 요청을 받는다. */
	void HandleTreeDragDrop(const std::vector<std::size_t>& path, const std::string& label);
	/** pendingTreeEdit을 document에 적용하고 미리보기를 다시 만든다. 트리를 다 그린 뒤, 미리보기와 Details를 그리기 전에 부른다. */
	void ApplyTreeEdit();
	/**
	 * parentPath의 미리보기 패널이 widgetTypeName 위젯을 받으면 그 슬롯 타입 이름을, 못 받으면 std::nullopt를 준다.
	 * 확인을 위해 미리보기 패널에 실제로 붙이므로, 부른 뒤에는 미리보기를 데이터에서 다시 만들어야 한다.
	 */
	std::optional<std::string> ProbeSlotTypeName(const std::vector<std::size_t>& parentPath, const std::string& widgetTypeName);
	void DrawPreview();
	/** 미리보기 이미지 위의 클릭으로 위젯을 고르고, CanvasPanel 자식이면 끌어서 offsets를 옮긴다. imageMin은 이미지 왼쪽 위의 화면 좌표다. */
	void HandlePreviewMouse(const Vector2& imageMin);
	/** 선택한 위젯의 영역을 미리보기 이미지 위에 테두리로 그린다. */
	void DrawSelectionOutline(const Vector2& imageMin);
	/** 미리보기 트리의 widget까지 가는 자식 번호 목록이다. previewRoot 아래가 아니면 std::nullopt다. */
	std::optional<std::vector<std::size_t>> MakePreviewPath(const Widget& widget) const;
	/** 선택한 위젯의 이름, 위젯 필드, 슬롯 필드를 그린다. 값이 바뀌면 다음 RebuildPreview를 예약한다. */
	void DrawDetails();
	void DrawNameField(WidgetNodeData& node);
	/** document에서 path의 위젯 데이터를 찾는다. 없으면 nullptr이다. */
	WidgetNodeData* FindNode(const std::vector<std::size_t>& path);
	/** 미리보기 트리에서 path의 위젯을 찾는다. 미리보기를 만들지 못했거나 없으면 nullptr이다. */
	Widget* FindPreviewWidget(const std::vector<std::size_t>& path) const;
	/** document에서 node가 아닌 위젯이 name을 쓰면 true다. */
	bool IsNameUsedByOther(const WidgetNodeData& node, std::string_view name) const;
	/** 미리보기의 이전 위젯을 떼고 document로 새로 만들어 붙인다. 만들 수 없으면 미리보기는 빈다. */
	void RebuildPreview();
	/** 미리보기 World의 위젯 층에서 붙인 위젯을 떼어 파괴한다. */
	void ClearPreview();

private:
	// 모두 비소유다.
	WorldContext* previewContext = nullptr;
	WidgetPreviewViewport* previewViewport = nullptr;
	// 편집 번호, 저장 시점, Undo 기록을 맡는다. 파일을 연 동안만 이 패널이 등록되어 있다.
	EditorUndoRedo* undoRedo = nullptr;

	// 열린 파일의 저장소 기준 경로다. 비어 있으면 열린 파일이 없다.
	std::string relativePath;
	// 열린 파일의 데이터 사본이다. AssetManager 캐시와 공유하지 않는다.
	WidgetNodeData document;
	// Draw가 남기고 EditorApplication이 꺼내는 요청이다.
	bool saveRequested = false;
	bool closeRequested = false;
	// 선택한 위젯의 위치다. 루트부터 따라갈 자식 번호의 목록이고 빈 목록이면 루트다. 선택이 없으면 std::nullopt다.
	std::optional<std::vector<std::size_t>> selectedPath;
	// 미리보기 World의 위젯 층에 붙인 루트다. 비소유이며, 만들지 못했으면 nullptr이다.
	Widget* previewRoot = nullptr;
	// 파일을 연 다음 프레임에 창을 앞으로 가져온다.
	bool shouldFocusWindow = false;
	// Details에서 값이 바뀐 프레임에 true다. 그리는 도중에 미리보기를 파괴하지 않도록 창을 다 그린 뒤 다시 만든다.
	bool shouldRebuildPreview = false;

	// 미리보기에서 끌고 있는 CanvasPanel 자식의 정보다.
	struct PreviewDrag
	{
		std::vector<std::size_t> path;
		// 끌기를 시작할 때의 offsets다. 마우스가 움직인 거리 전체를 여기에 더해 프레임마다 오차가 쌓이지 않게 한다.
		Margin startOffsets;
		// 늘어나는 축이면 true다. 이때는 시작 쪽과 끝 쪽 오프셋을 함께 옮겨 크기를 유지한다.
		bool isStretchX = false;
		bool isStretchY = false;
		// 화면 픽셀 1이 위젯 기준 단위 몇인지다. 부모 Geometry 배율의 역수다.
		float unitsPerPixel = 1.0f;
		// 끌기 기준 거리를 넘어 미리보기 슬롯을 실제로 바꿨으면 true다. 놓을 때 이 값이 true일 때만 데이터에 넣는다.
		bool hasMoved = false;
	};
	// 끄는 중이 아니면 std::nullopt다. 미리보기를 다시 만들거나 파일을 닫으면 버린다.
	std::optional<PreviewDrag> previewDrag;

	// 트리를 그리는 동안에는 document를 바꾸지 않는다. 메뉴와 단축키는 요청만 남기고, 트리를 다 그린 뒤 적용한다.
	struct TreeEdit
	{
		enum class Type : unsigned char { AddChild, Delete, Move };
		Type type = Type::AddChild;
		// AddChild는 부모, Delete는 지울 위젯, Move는 옮길 위젯의 자식 번호 목록이다.
		std::vector<std::size_t> path;
		// AddChild에서 만들 TypeRegistry<Widget> 타입 이름이다.
		std::string widgetTypeName;
		// Move에서 새 부모의 경로와 그 자식 목록에 넣을 번호다. 둘 다 옮길 위젯을 떼기 전 기준이다.
		std::vector<std::size_t> targetParentPath;
		std::size_t insertIndex = 0;
	};
	std::optional<TreeEdit> pendingTreeEdit;

	// 끌고 온 줄을 놓는 자리다. 줄 위아래 경계는 앞과 뒤, 가운데는 안(마지막 자식)이다.
	enum class DropZone : unsigned char { Above, Onto, Below };
	/** source를 target 줄의 zone에 놓는 Move 요청을 만든다. 앞이나 뒤에 놓을 수 없으면 zone을 Onto로 바꿔 다시 보고, 그래도 안 되면 std::nullopt다. */
	std::optional<TreeEdit> MakeMoveEdit(const std::vector<std::size_t>& source, const std::vector<std::size_t>& target, DropZone& zone) const;
	/** Move 요청을 적용한다. 바뀐 것이 있으면 true다. ApplyTreeEdit에서만 부른다. */
	bool ApplyMove(const TreeEdit& edit);
	// 끌고 있는 트리 줄의 경로다. 디자이너 트리 안에서만 놓으므로 끌기 자료에 싣지 않고 여기에 둔다. 끌기를 시작할 때마다 덮어쓴다.
	std::optional<std::vector<std::size_t>> treeDragSourcePath;

	// 이름 칸의 입력 중인 글자다. nameBufferPath의 위젯 이름으로 채우며, 선택이 바뀌면 다시 채운다.
	std::string nameBuffer;
	std::optional<std::vector<std::size_t>> nameBufferPath;
	// 마지막으로 거절한 이름 입력의 이유다. 비어 있으면 보이지 않는다.
	std::string nameError;
};
