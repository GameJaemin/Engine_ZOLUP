#include "Panels/WidgetDesignerPanel.h"

#include "AssetManager.h"
#include "Core/Log.h"
#include "FieldEditor.h"
#include "Paths.h"
#include "Reflection/TypeRegistry.h"
#include "UI/CanvasPanelSlot.h"
#include "UI/PanelSlot.h"
#include "UI/PanelWidget.h"
#include "UI/UIScale.h"
#include "UI/Widget.h"
#include "UI/WidgetLayer.h"
#include "UI/WidgetTreeFile.h"
#include "WidgetPreviewViewport.h"
#include "World.h"
#include "WorldContext.h"

#include <imgui.h>
#include <imgui_stdlib.h>

#include <algorithm>
#include <cfloat>
#include <cstdint>
#include <filesystem>
#include <memory>
#include <string>
#include <utility>

namespace
{
	// 창을 처음 열 때 트리 열과 Details 열의 너비(배율 100% 기준 픽셀)다. 쓸 때 모니터 DPI 배율을 곱한다. 이후에는 사용자가 끈 너비를 ImGui가 기억한다.
	constexpr float InitialTreeColumnWidth = 260.0f;
	constexpr float InitialDetailsColumnWidth = 340.0f;

	// 디자이너 트리 줄을 끌 때의 ImGui 끌기 자료 이름이다. 자료 내용은 쓰지 않는다.
	constexpr const char* WidgetTreeDragPayloadType = "WIDGET_TREE_NODE";

	using FieldEntries = std::vector<std::pair<std::string, FieldValue>>;

	/** fields에서 이름이 name인 항목의 값을 바꾸고, 없으면 뒤에 더한다. 파일에는 바꾼 필드만 남는다. */
	void StoreField(FieldEntries& fields, const std::string& name, FieldValue value)
	{
		const auto found = std::find_if(fields.begin(), fields.end(), [&name](const auto& entry) { return entry.first == name; });
		if (found != fields.end()) { found->second = std::move(value); }
		else { fields.emplace_back(name, std::move(value)); }
	}

	// Undo 기록 한 칸에 담는 디자이너의 상태다. 위젯에는 ID가 없어 경로로 고르므로, 경로가 가리키는 위젯이
	// 바뀌지 않도록 그 상태일 때의 선택도 함께 담는다.
	class DesignerUndoState final : public EditorUndoState
	{
	public:
		DesignerUndoState(WidgetNodeData inDocument, std::optional<std::vector<std::size_t>> inSelectedPath)
			: document(std::move(inDocument))
			, selectedPath(std::move(inSelectedPath))
		{
		}

		WidgetNodeData document;
		std::optional<std::vector<std::size_t>> selectedPath;
	};

	/** node와 그 자손 중 except가 아닌 위젯이 name을 쓰면 true다. */
	bool HasNameExcept(const WidgetNodeData& node, const WidgetNodeData& except, std::string_view name)
	{
		if (&node != &except && node.name == name) { return true; }
		return std::any_of(node.children.begin(), node.children.end(), [&except, name](const WidgetNodeData& child) { return HasNameExcept(child, except, name); });
	}
}

void WidgetDesignerPanel::Initialize(WorldContext& newPreviewContext, WidgetPreviewViewport& newPreviewViewport, EditorUndoRedo& newUndoRedo)
{
	previewContext = &newPreviewContext;
	previewViewport = &newPreviewViewport;
	undoRedo = &newUndoRedo;
}

bool WidgetDesignerPanel::HasUnsavedChanges() const
{
	// 등록하지 않은 문서는 이력이 false를 준다.
	return undoRedo->HasUnsavedChanges(*this);
}

bool WidgetDesignerPanel::Open(const std::string& newRelativePath)
{
	std::filesystem::path absolutePath;
	if (!Paths::GetAbsolutePath(newRelativePath, absolutePath))
	{
		Log::Write(LogLevel::Error, "Editor", "Could not resolve widget file path: " + newRelativePath);
		return false;
	}

	// 실패 이유는 ReadWidgetTreeFile이 로그로 남긴다.
	WidgetNodeData root;
	if (!ReadWidgetTreeFile(absolutePath, AssetManager::Get(), root)) { return false; }

	// 열려 있던 파일의 기록은 이 파일에 적용할 수 없으므로 뺀다.
	undoRedo->Unregister(*this);

	relativePath = newRelativePath;
	document = std::move(root);
	selectedPath.reset();
	pendingTreeEdit.reset();
	// 다른 파일의 같은 위치를 고를 때 이전 이름이 남지 않게 한다.
	nameBufferPath.reset();
	shouldFocusWindow = true;
	RebuildPreview();

	// 방금 읽은 파일과 document가 같다. 등록하면 지금 상태가 첫 상태이자 저장 시점이 된다.
	undoRedo->Register(*this);
	return true;
}

void WidgetDesignerPanel::Draw()
{
	// 창을 그리지 않는 프레임에는 미리보기도 그리지 않는다.
	previewViewport->ResetFrameState();
	if (relativePath.empty()) { return; }

	if (shouldFocusWindow)
	{
		ImGui::SetNextWindowFocus();
		shouldFocusWindow = false;
	}

	// 제목에 파일과 바뀜 표시(*)를 보이되, ### 뒤의 이름으로 창 위치와 크기를 파일과 상관없이 기억한다.
	const std::string title = std::string(WindowName) + " - " + relativePath + (HasUnsavedChanges() ? "*" : "") + "###WidgetDesigner";
	// 아래 창과 열 크기는 배율 100% 기준 픽셀에 모니터 DPI 배율을 곱한다.
	const float dpi = ImGui::GetStyle().FontScaleDpi;
	// 처음 열 때 크기다. 내용이 남은 영역을 채우는 표와 자식 창뿐이라 자동 맞춤에 맡기면 제목 막대만 남는다.
	ImGui::SetNextWindowSize(ImVec2{ 1280.0f * dpi, 720.0f * dpi }, ImGuiCond_FirstUseEver);
	// 떠 있는 창이 트리, 미리보기, Details를 볼 수 없을 만큼 작아지지 않게 한다.
	ImGui::SetNextWindowSizeConstraints(ImVec2{ 720.0f * dpi, 360.0f * dpi }, ImVec2{ FLT_MAX, FLT_MAX });
	bool isOpen = true;
	const bool isVisible = ImGui::Begin(title.c_str(), &isOpen);
	if (isVisible)
	{
		// 저장은 요청만 남기고 EditorApplication이 OnUpdate에서 한다. 레벨 저장과 캐시 비우기를 같은 시점에 두기 위해서다.
		if (ImGui::Button("저장")) { saveRequested = true; }
		ImGui::SameLine();
		ImGui::TextDisabled("Ctrl+S");
		// 창에 초점이 있을 때만 받는다. 초점 기준 경로가 레벨 저장의 전역 Ctrl+S보다 앞선다.
		if (ImGui::Shortcut(ImGuiMod_Ctrl | ImGuiKey_S, ImGuiInputFlags_RouteFocused)) { saveRequested = true; }
		// Delete도 창에 초점이 있을 때만 받아, 레벨 선택을 지우는 전역 Delete보다 앞선다. 글자 입력 중에는 받지 않는다. 루트는 지우지 않는다.
		const bool canDeleteSelection = selectedPath.has_value() && !selectedPath->empty() && !ImGui::GetIO().WantTextInput;
		if (canDeleteSelection && ImGui::Shortcut(ImGuiKey_Delete, ImGuiInputFlags_RouteFocused))
		{
			pendingTreeEdit = TreeEdit{ TreeEdit::Type::Delete, *selectedPath, {} };
		}
	}
	if (isVisible && ImGui::BeginTable("##DesignerLayout", 3, ImGuiTableFlags_Resizable | ImGuiTableFlags_BordersInnerV))
	{
		ImGui::TableSetupColumn("Tree", ImGuiTableColumnFlags_WidthFixed, InitialTreeColumnWidth * dpi);
		ImGui::TableSetupColumn("Preview", ImGuiTableColumnFlags_WidthStretch);
		ImGui::TableSetupColumn("Details", ImGuiTableColumnFlags_WidthFixed, InitialDetailsColumnWidth * dpi);
		ImGui::TableNextRow();

		ImGui::TableNextColumn();
		if (ImGui::BeginChild("##Tree"))
		{
			std::vector<std::size_t> path;
			DrawTreeNode(document, path);
		}
		ImGui::EndChild();
		ApplyTreeEdit();

		ImGui::TableNextColumn();
		DrawPreview();

		ImGui::TableNextColumn();
		if (ImGui::BeginChild("##Details"))
		{
			DrawDetails();
		}
		ImGui::EndChild();
		ImGui::EndTable();
	}
	ImGui::End();

	if (!isOpen)
	{
		// 바뀐 내용이 있으면 창을 남기고 저장 여부를 묻도록 요청만 남긴다. 이 프레임의 편집까지 보도록 다시 묻는다.
		if (HasUnsavedChanges())
		{
			closeRequested = true;
		}
		else
		{
			Close();
			return;
		}
	}
	if (shouldRebuildPreview)
	{
		shouldRebuildPreview = false;
		RebuildPreview();
	}
}

bool WidgetDesignerPanel::Save()
{
	if (relativePath.empty()) { return false; }

	std::filesystem::path absolutePath;
	if (!Paths::GetAbsolutePath(relativePath, absolutePath))
	{
		Log::Write(LogLevel::Error, "Editor", "Could not resolve widget file path: " + relativePath);
		return false;
	}
	// 쓰기 실패의 자세한 이유는 WriteWidgetTreeFile이 로그로 남긴다.
	if (!WriteWidgetTreeFile(absolutePath, document, AssetManager::Get()))
	{
		Log::Write(LogLevel::Error, "Editor", "Failed to save widget file: " + relativePath);
		return false;
	}

	// 에디터 안 편집이므로 캐시한 같은 트리의 값을 바꾼다. 다음에 위젯을 만드는 곳이 새 내용을 보고, 이미 띄운 위젯은 그대로다.
	// 파일은 이미 썼으므로 다시 읽기에 실패해도 저장한 것으로 둔다. 실패 이유는 ReloadWidgetTreeFile이 남긴다.
	if (AssetManager::Get().ReloadWidgetTreeFile(relativePath) == nullptr)
	{
		Log::Write(LogLevel::Warning, "Editor", "Saved, but could not reload the widget file: " + relativePath);
	}
	undoRedo->MarkSaved(*this);
	Log::Write(LogLevel::Info, "Editor", "Saved widget file: " + relativePath);
	return true;
}

void WidgetDesignerPanel::Focus()
{
	shouldFocusWindow = true;
}

bool WidgetDesignerPanel::TakeSaveRequest()
{
	return std::exchange(saveRequested, false);
}

bool WidgetDesignerPanel::TakeCloseRequest()
{
	return std::exchange(closeRequested, false);
}

void WidgetDesignerPanel::Shutdown()
{
	if (undoRedo != nullptr) { undoRedo->Unregister(*this); }
	if (previewViewport != nullptr && !previewViewport->ShutdownRenderTarget())
	{
		Log::Write(LogLevel::Error, "Editor", "Failed to request widget preview render target release");
	}
	// 미리보기 World는 엔진이 파괴하므로 떼지 않고 잊는다.
	previewRoot = nullptr;
}

void WidgetDesignerPanel::DrawTreeNode(const WidgetNodeData& node, std::vector<std::size_t>& path)
{
	ImGuiTreeNodeFlags flags = ImGuiTreeNodeFlags_OpenOnArrow | ImGuiTreeNodeFlags_OpenOnDoubleClick | ImGuiTreeNodeFlags_DefaultOpen | ImGuiTreeNodeFlags_SpanAvailWidth;
	if (node.children.empty()) { flags |= ImGuiTreeNodeFlags_Leaf | ImGuiTreeNodeFlags_NoTreePushOnOpen; }
	if (selectedPath.has_value() && *selectedPath == path) { flags |= ImGuiTreeNodeFlags_Selected; }

	// 이름은 비어 있거나 겹칠 수 있어 ID로 쓰지 않는다. 형제 안 번호가 ID다.
	const std::string label = node.name.empty() ? node.typeName : node.typeName + "  " + node.name;
	ImGui::PushID(path.empty() ? -1 : static_cast<int>(path.back()));
	const bool isOpen = ImGui::TreeNodeEx("##Node", flags, "%s", label.c_str());
	if (ImGui::IsItemClicked() && !ImGui::IsItemToggledOpen())
	{
		selectedPath = path;
		// 다음 편집을 Undo하면 이 선택으로 돌아오게 한다.
		undoRedo->RefreshRecordedState(*this);
	}
	// 끌기와 놓기는 트리 줄이 마지막 항목일 때 불러야 하므로 메뉴(열리면 메뉴 항목이 마지막이 됨)보다 먼저 부른다.
	HandleTreeDragDrop(path, label);
	DrawTreeContextMenu(path);

	if (isOpen && !node.children.empty())
	{
		for (std::size_t index = 0; index < node.children.size(); ++index)
		{
			path.push_back(index);
			DrawTreeNode(node.children[index], path);
			path.pop_back();
		}
		ImGui::TreePop();
	}
	ImGui::PopID();
}

void WidgetDesignerPanel::DrawTreeContextMenu(const std::vector<std::size_t>& path)
{
	if (!ImGui::BeginPopupContextItem()) { return; }

	// 받을 수 있는지는 지금 자식 수를 아는 미리보기 패널에 묻는다. 미리보기를 만들지 못했으면 추가하지 않는다.
	const PanelWidget* panel = dynamic_cast<const PanelWidget*>(FindPreviewWidget(path));
	if (ImGui::BeginMenu("자식 추가", panel != nullptr && panel->CanAddMoreChildren()))
	{
		// 만들 수 있는 등록 타입을 이름 순서로 보인다.
		TypeRegistry<Widget>::Get().ForEachType([this, &path](const TypeInfo<Widget>& type)
		{
			if (type.create && ImGui::MenuItem(type.name.c_str())) { pendingTreeEdit = TreeEdit{ TreeEdit::Type::AddChild, path, type.name }; }
		});
		ImGui::EndMenu();
	}
	if (ImGui::MenuItem("삭제", "Delete", false, !path.empty())) { pendingTreeEdit = TreeEdit{ TreeEdit::Type::Delete, path, {} }; }
	ImGui::EndPopup();
}

void WidgetDesignerPanel::ApplyTreeEdit()
{
	if (!pendingTreeEdit.has_value()) { return; }
	const TreeEdit edit = std::move(*pendingTreeEdit);
	pendingTreeEdit.reset();

	bool didChange = false;
	if (edit.type == TreeEdit::Type::AddChild)
	{
		std::optional<std::string> slotTypeName = ProbeSlotTypeName(edit.path, edit.widgetTypeName);
		WidgetNodeData* parentNode = FindNode(edit.path);
		if (slotTypeName.has_value() && parentNode != nullptr)
		{
			// 이름과 필드는 비워 위젯과 슬롯의 기본값을 쓴다.
			WidgetNodeData child;
			child.typeName = edit.widgetTypeName;
			child.slotTypeName = std::move(*slotTypeName);
			parentNode->children.push_back(std::move(child));

			std::vector<std::size_t> childPath = edit.path;
			childPath.push_back(parentNode->children.size() - 1);
			selectedPath = std::move(childPath);
			didChange = true;
		}
	}
	else if (edit.type == TreeEdit::Type::Delete)
	{
		// 루트는 지우지 않는다. 자손도 함께 지워지고 부모를 고른다.
		std::vector<std::size_t> parentPath = edit.path;
		if (!parentPath.empty()) { parentPath.pop_back(); }
		WidgetNodeData* parentNode = edit.path.empty() ? nullptr : FindNode(parentPath);
		if (parentNode != nullptr && edit.path.back() < parentNode->children.size())
		{
			parentNode->children.erase(parentNode->children.begin() + static_cast<std::ptrdiff_t>(edit.path.back()));
			selectedPath = std::move(parentPath);
			didChange = true;
		}
	}
	else
	{
		didChange = ApplyMove(edit);
	}

	if (didChange) { undoRedo->MarkEdited(*this); }
	// 슬롯 타입 확인이 미리보기 패널을 바꿨을 수 있어 바뀐 것이 없어도 다시 만든다.
	// 트리는 다 그렸고 Details는 아직 그리지 않았으므로, 이 시점에 미리보기를 다시 만들어도 쓰는 중인 위젯이 없다.
	RebuildPreview();
}

bool WidgetDesignerPanel::ApplyMove(const TreeEdit& edit)
{
	const std::vector<std::size_t>& source = edit.path;
	if (source.empty()) { return false; }
	const std::vector<std::size_t> sourceParentPath(source.begin(), source.end() - 1);
	const std::size_t sourceIndex = source.back();
	std::vector<std::size_t> targetParentPath = edit.targetParentPath;
	std::size_t insertIndex = edit.insertIndex;

	WidgetNodeData* sourceParent = FindNode(sourceParentPath);
	if (sourceParent == nullptr || sourceIndex >= sourceParent->children.size()) { return false; }

	// 같은 부모 안에서 제자리(앞이든 바로 뒤든)에 놓으면 바꾸지 않는다.
	const bool isSameParent = targetParentPath == sourceParentPath;
	if (isSameParent && (insertIndex == sourceIndex || insertIndex == sourceIndex + 1)) { return false; }

	// 슬롯 타입은 같은 부모면 그대로, 다르면 새 부모에 붙여 보고 정한다. 미리보기 경로가 맞도록 떼기 전에 한다.
	std::string slotTypeName = sourceParent->children[sourceIndex].slotTypeName;
	if (!isSameParent)
	{
		std::optional<std::string> probed = ProbeSlotTypeName(targetParentPath, sourceParent->children[sourceIndex].typeName);
		if (!probed.has_value()) { return false; }
		slotTypeName = std::move(*probed);
	}

	WidgetNodeData node = std::move(sourceParent->children[sourceIndex]);
	sourceParent->children.erase(sourceParent->children.begin() + static_cast<std::ptrdiff_t>(sourceIndex));

	// 뗀 자리 뒤의 형제는 번호가 하나 당겨진다. 새 부모 경로나 넣을 번호가 그 형제를 지나면 1을 뺀다.
	// 새 부모가 옮길 위젯 자신이나 자손인 경우는 MakeMoveEdit가 막았다.
	const std::size_t depth = sourceParentPath.size();
	if (targetParentPath.size() > depth && std::equal(sourceParentPath.begin(), sourceParentPath.end(), targetParentPath.begin())
		&& targetParentPath[depth] > sourceIndex)
	{
		--targetParentPath[depth];
	}
	if (isSameParent && insertIndex > sourceIndex) { --insertIndex; }

	// 새 슬롯 타입에 같은 이름의 필드가 있는 값만 남긴다(Unreal MoveWidget과 같음). 값의 종류가 다르면 미리보기를 만들 때 경고 후 기본값을 쓴다.
	if (node.slotTypeName != slotTypeName)
	{
		const TypeInfo<PanelSlot>* newSlotType = TypeRegistry<PanelSlot>::Get().FindByName(slotTypeName);
		std::erase_if(node.slotFields, [newSlotType](const auto& entry)
		{
			return newSlotType == nullptr || TypeRegistry<PanelSlot>::FindField(*newSlotType, entry.first) == nullptr;
		});
		node.slotTypeName = std::move(slotTypeName);
	}

	WidgetNodeData* targetParent = FindNode(targetParentPath);
	if (targetParent == nullptr)
	{
		// MakeMoveEdit가 확인한 경로라 오지 않지만, 노드를 잃지 않도록 원래 자리에 되돌린다. 자식을 지워도 sourceParent 노드 자체는 옮겨지지 않는다.
		Log::Write(LogLevel::Error, "Editor", "Could not find the new parent while moving a widget");
		sourceParent->children.insert(sourceParent->children.begin() + static_cast<std::ptrdiff_t>(sourceIndex), std::move(node));
		return false;
	}
	insertIndex = std::min(insertIndex, targetParent->children.size());
	targetParent->children.insert(targetParent->children.begin() + static_cast<std::ptrdiff_t>(insertIndex), std::move(node));

	targetParentPath.push_back(insertIndex);
	selectedPath = std::move(targetParentPath);
	return true;
}

std::optional<std::string> WidgetDesignerPanel::ProbeSlotTypeName(const std::vector<std::size_t>& parentPath, const std::string& widgetTypeName)
{
	PanelWidget* panel = dynamic_cast<PanelWidget*>(FindPreviewWidget(parentPath));
	const TypeInfo<Widget>* type = TypeRegistry<Widget>::Get().FindByName(widgetTypeName);
	if (panel == nullptr || type == nullptr || !type->create) { return std::nullopt; }

	PanelSlot* slot = panel->AddChild(type->create());
	const TypeInfo<PanelSlot>* slotType = slot != nullptr ? TypeRegistry<PanelSlot>::Get().Find(*slot) : nullptr;
	if (slotType == nullptr)
	{
		Log::Write(LogLevel::Warning, "Editor", "Could not add " + widgetTypeName + " to the panel in the widget tree");
		return std::nullopt;
	}
	return slotType->name;
}

std::optional<WidgetDesignerPanel::TreeEdit> WidgetDesignerPanel::MakeMoveEdit(const std::vector<std::size_t>& source, const std::vector<std::size_t>& target, DropZone& zone) const
{
	// 루트는 옮기지 않는다. 자기 자신이나 자손 위에는 놓지 않는다.
	if (source.empty()) { return std::nullopt; }
	if (target.size() >= source.size() && std::equal(source.begin(), source.end(), target.begin())) { return std::nullopt; }
	const std::vector<std::size_t> sourceParentPath(source.begin(), source.end() - 1);

	// 자식을 더 받을 수 있는지는 지금 자식 수를 아는 미리보기 패널에 묻는다. 이미 그 부모의 자식이면 순서만 바꾸므로 묻지 않는다.
	const auto canMoveInto = [this, &sourceParentPath](const std::vector<std::size_t>& parentPath) -> const PanelWidget*
	{
		const PanelWidget* panel = dynamic_cast<const PanelWidget*>(FindPreviewWidget(parentPath));
		if (panel == nullptr) { return nullptr; }
		return parentPath == sourceParentPath || panel->CanAddMoreChildren() ? panel : nullptr;
	};

	// 루트의 앞이나 뒤는 부모가 없으므로 안으로 본다. 앞이나 뒤에 놓을 수 없으면 안으로 다시 본다(Unreal 계층 창과 같음).
	if (zone != DropZone::Onto && !target.empty())
	{
		const std::vector<std::size_t> targetParentPath(target.begin(), target.end() - 1);
		if (canMoveInto(targetParentPath) != nullptr)
		{
			TreeEdit edit{ TreeEdit::Type::Move, source, {}, targetParentPath, target.back() + (zone == DropZone::Below ? 1 : 0) };
			return edit;
		}
	}
	zone = DropZone::Onto;
	if (const PanelWidget* panel = canMoveInto(target))
	{
		return TreeEdit{ TreeEdit::Type::Move, source, {}, target, panel->GetChildCount() };
	}
	return std::nullopt;
}

void WidgetDesignerPanel::HandleTreeDragDrop(const std::vector<std::size_t>& path, const std::string& label)
{
	// 루트가 아닌 줄을 끌면 경로를 기억한다.
	if (!path.empty() && ImGui::BeginDragDropSource())
	{
		treeDragSourcePath = path;
		const char unusedPayload = 0;
		ImGui::SetDragDropPayload(WidgetTreeDragPayloadType, &unusedPayload, sizeof(unusedPayload));
		ImGui::TextUnformatted(label.c_str());
		ImGui::EndDragDropSource();
	}

	if (!treeDragSourcePath.has_value() || !ImGui::BeginDragDropTarget()) { return; }
	const ImGuiPayload* payload = ImGui::GetDragDropPayload();
	if (payload != nullptr && payload->IsDataType(WidgetTreeDragPayloadType))
	{
		// 줄 위아래 경계는 줄 높이의 25%(배율 100% 기준 3~10픽셀)다. Unreal STableRow의 ZoneFromPointerPosition과 같은 기준이다.
		const float dpi = ImGui::GetStyle().FontScaleDpi;
		const ImVec2 rowMin = ImGui::GetItemRectMin();
		const ImVec2 rowMax = ImGui::GetItemRectMax();
		const float edge = std::clamp((rowMax.y - rowMin.y) * 0.25f, 3.0f * dpi, 10.0f * dpi);
		const float mouseY = ImGui::GetMousePos().y;
		DropZone zone = mouseY < rowMin.y + edge ? DropZone::Above : (mouseY > rowMax.y - edge ? DropZone::Below : DropZone::Onto);

		if (std::optional<TreeEdit> edit = MakeMoveEdit(*treeDragSourcePath, path, zone))
		{
			// 앞과 뒤는 줄 위나 아래에 선을 긋고, 안은 ImGui의 기본 사각형으로 보인다.
			ImGuiDragDropFlags flags = ImGuiDragDropFlags_None;
			if (zone != DropZone::Onto)
			{
				flags |= ImGuiDragDropFlags_AcceptNoDrawDefaultRect;
				const float lineY = zone == DropZone::Above ? rowMin.y : rowMax.y;
				ImGui::GetWindowDrawList()->AddLine(ImVec2{ rowMin.x, lineY }, ImVec2{ rowMax.x, lineY }, ImGui::GetColorU32(ImGuiCol_DragDropTarget), 2.0f * dpi);
			}
			if (ImGui::AcceptDragDropPayload(WidgetTreeDragPayloadType, flags) != nullptr) { pendingTreeEdit = std::move(*edit); }
		}
	}
	ImGui::EndDragDropTarget();
}

void WidgetDesignerPanel::DrawPreview()
{
	// 게임 기준 비율로 남은 영역 안에 가장 크게 맞춘다. 배율은 엔진이 같은 ComputeUIScale로 정한다.
	const ImVec2 available = ImGui::GetContentRegionAvail();
	const float aspect = UIDesignSize.x / UIDesignSize.y;
	const float width = (std::min)(available.x, available.y * aspect);
	const float height = width / aspect;
	// 정수 픽셀로 바꿨을 때 너비와 높이가 모두 1 이상인 경우만 준비한다.
	if (width < 1.0f || height < 1.0f) { return; }

	const std::uint32_t pixelWidth = static_cast<std::uint32_t>(width);
	const std::uint32_t pixelHeight = static_cast<std::uint32_t>(height);
	if (!previewViewport->PrepareRenderTarget(pixelWidth, pixelHeight))
	{
		ImGui::TextUnformatted("Could not prepare the preview render target.");
		return;
	}

	const Hakko::DataHub::TexID textureID = previewViewport->GetRenderTarget()->FindTextureID();
	if (textureID == 0) { return; }

	// 남는 쪽을 반씩 비워 가운데에 둔다.
	const ImVec2 cursor = ImGui::GetCursorPos();
	ImGui::SetCursorPos(ImVec2{ cursor.x + (available.x - width) * 0.5f, cursor.y + (available.y - height) * 0.5f });
	const ImVec2 imageSize{ static_cast<float>(pixelWidth), static_cast<float>(pixelHeight) };
	// 보이지 않는 버튼이 마우스를 받아, 이미지 위에서 끌 때 창이 함께 움직이지 않게 한다. 이미지는 그 자리에 그린다.
	ImGui::InvisibleButton("##PreviewInput", imageSize);
	const ImVec2 imageMin = ImGui::GetItemRectMin();
	ImGui::GetWindowDrawList()->AddImage(static_cast<ImTextureID>(textureID), imageMin, ImVec2{ imageMin.x + imageSize.x, imageMin.y + imageSize.y });

	// 이미지는 렌더 타깃과 같은 픽셀 크기로 그리므로, 이미지 안 픽셀 좌표가 곧 위젯의 절대 좌표다.
	HandlePreviewMouse(Vector2{ imageMin.x, imageMin.y });
	DrawSelectionOutline(Vector2{ imageMin.x, imageMin.y });
}

void WidgetDesignerPanel::HandlePreviewMouse(const Vector2& imageMin)
{
	const ImVec2 mouse = ImGui::GetIO().MousePos;
	const Vector2 point{ mouse.x - imageMin.x, mouse.y - imageMin.y };

	// 누른 프레임: 맨 위 위젯을 고르고, CanvasPanel 자식이면 끌기를 준비한다.
	if (ImGui::IsItemActivated() && previewRoot != nullptr)
	{
		previewDrag.reset();
		Widget* hit = FindTopWidgetAt(*previewRoot, point);
		if (hit == nullptr) { return; }
		std::optional<std::vector<std::size_t>> path = MakePreviewPath(*hit);
		if (!path.has_value()) { return; }
		selectedPath = *path;
		// 다음 편집(이어지는 끌기 포함)을 Undo하면 이 선택으로 돌아오게 한다.
		undoRedo->RefreshRecordedState(*this);

		// 루트는 슬롯이 없고, 다른 슬롯은 위치 값이 없어 선택만 한다.
		const auto* canvasSlot = dynamic_cast<const CanvasPanelSlot*>(hit->GetSlot());
		if (canvasSlot == nullptr) { return; }
		const Anchors& anchors = canvasSlot->GetAnchors();
		const float parentScale = canvasSlot->GetParent().GetCachedGeometry().GetAbsoluteScale();
		if (parentScale <= 0.0f) { return; }
		previewDrag = PreviewDrag{ std::move(*path), canvasSlot->GetOffsets(), anchors.minimum.x != anchors.maximum.x, anchors.minimum.y != anchors.maximum.y, 1.0f / parentScale, false };
		return;
	}
	if (!previewDrag.has_value()) { return; }

	// 끄는 중: 끌기 기준 거리를 넘은 뒤부터 시작 값에 움직인 거리 전체를 더해 미리보기 슬롯에만 넣는다.
	if (ImGui::IsItemActive())
	{
		if (!ImGui::IsMouseDragging(ImGuiMouseButton_Left)) { return; }
		Widget* widget = FindPreviewWidget(previewDrag->path);
		auto* canvasSlot = widget != nullptr ? dynamic_cast<CanvasPanelSlot*>(widget->GetSlot()) : nullptr;
		if (canvasSlot == nullptr)
		{
			previewDrag.reset();
			return;
		}
		const ImVec2 dragPixels = ImGui::GetMouseDragDelta(ImGuiMouseButton_Left);
		const float deltaX = dragPixels.x * previewDrag->unitsPerPixel;
		const float deltaY = dragPixels.y * previewDrag->unitsPerPixel;
		Margin offsets = previewDrag->startOffsets;
		offsets.left += deltaX;
		offsets.top += deltaY;
		// 늘어나는 축에서 right, bottom은 끝 경계에서 들인 거리라 반대로 옮겨야 크기가 유지된다. 한 점 축에서는 크기라 그대로 둔다.
		if (previewDrag->isStretchX) { offsets.right -= deltaX; }
		if (previewDrag->isStretchY) { offsets.bottom -= deltaY; }
		canvasSlot->SetOffsets(offsets);
		previewDrag->hasMoved = true;
		return;
	}

	// 놓은 프레임: 실제로 옮겼으면 미리보기 슬롯의 값을 데이터에 넣고 데이터로 미리보기를 다시 만든다.
	const PreviewDrag drag = std::move(*previewDrag);
	previewDrag.reset();
	if (!drag.hasMoved) { return; }
	WidgetNodeData* node = FindNode(drag.path);
	Widget* widget = FindPreviewWidget(drag.path);
	const auto* canvasSlot = widget != nullptr ? dynamic_cast<const CanvasPanelSlot*>(widget->GetSlot()) : nullptr;
	if (node == nullptr || canvasSlot == nullptr) { return; }
	// "offsets"는 RegisterEngineWidgetTypes(UI/EngineWidgetTypes.cpp)가 CanvasPanelSlot에 등록한 필드 이름이다.
	StoreField(node->slotFields, "offsets", canvasSlot->GetOffsets());
	undoRedo->MarkEdited(*this);
	shouldRebuildPreview = true;
}

void WidgetDesignerPanel::DrawSelectionOutline(const Vector2& imageMin)
{
	if (!selectedPath.has_value()) { return; }
	const Widget* widget = FindPreviewWidget(*selectedPath);
	if (widget == nullptr) { return; }

	// 지난 배치의 결과라, 미리보기를 다시 만든 직후 한 프레임은 크기 0이어서 보이지 않는다.
	const Geometry& geometry = widget->GetCachedGeometry();
	const Vector2 position = geometry.GetAbsolutePosition();
	const Vector2 size = geometry.GetAbsoluteSize();
	const ImVec2 minimum{ imageMin.x + position.x, imageMin.y + position.y };
	const ImVec2 maximum{ minimum.x + size.x, minimum.y + size.y };
	// 굵기는 배율 100% 기준 픽셀에 모니터 DPI 배율을 곱한다.
	ImGui::GetWindowDrawList()->AddRect(minimum, maximum, IM_COL32(255, 210, 0, 255), 0.0f, 0, 2.0f * ImGui::GetStyle().FontScaleDpi);
}

std::optional<std::vector<std::size_t>> WidgetDesignerPanel::MakePreviewPath(const Widget& widget) const
{
	// 위젯에서 부모로 올라가며 부모 안 번호를 모은 뒤 뒤집는다.
	std::vector<std::size_t> path;
	const Widget* current = &widget;
	while (current != previewRoot)
	{
		const PanelWidget* parent = current->GetParent();
		if (parent == nullptr) { return std::nullopt; }
		std::size_t index = 0;
		while (index < parent->GetChildCount() && &parent->GetChildAt(index) != current) { ++index; }
		if (index == parent->GetChildCount()) { return std::nullopt; }
		path.push_back(index);
		current = parent;
	}
	std::reverse(path.begin(), path.end());
	return path;
}

void WidgetDesignerPanel::DrawDetails()
{
	if (!selectedPath.has_value())
	{
		ImGui::TextDisabled("트리에서 위젯을 고르세요.");
		return;
	}
	WidgetNodeData* node = FindNode(*selectedPath);
	if (node == nullptr)
	{
		selectedPath.reset();
		return;
	}

	DrawNameField(*node);

	// 칸에 보이는 값은 미리보기 위젯에서 읽는다. 파일에 없는 필드는 코드 기본값이 보인다.
	Widget* widget = FindPreviewWidget(*selectedPath);
	if (widget == nullptr)
	{
		ImGui::TextWrapped("미리보기를 만들 수 없어 편집할 수 없습니다. 원인은 로그에 있습니다.");
		return;
	}

	// 배치(Slot)를 위젯 필드보다 먼저 보인다. 끌어서 옮긴 뒤 바로 보는 값이 Offsets이기 때문이다.
	// setter가 받아들인 값만 미리보기 위젯에서 다시 읽어 데이터에 넣는다. 잘못된 값은 데이터와 파일에 들어가지 않는다.
	PanelSlot* slot = widget->GetSlot();
	const TypeInfo<PanelSlot>* slotType = slot != nullptr ? TypeRegistry<PanelSlot>::Get().Find(*slot) : nullptr;
	if (slotType != nullptr)
	{
		const std::string header = "Slot (" + slotType->name + ")";
		ImGui::SeparatorText(header.c_str());
		EditFieldTable("SlotFields", *slotType, *slot, nullptr, [this, node, slot](const FieldInfo<PanelSlot>& field)
		{
			if (std::optional<FieldValue> value = field.get(*slot)) { StoreField(node->slotFields, field.name, std::move(*value)); }
			undoRedo->MarkEdited(*this);
			shouldRebuildPreview = true;
		});
	}

	if (const TypeInfo<Widget>* widgetType = TypeRegistry<Widget>::Get().Find(*widget))
	{
		ImGui::SeparatorText(widgetType->name.c_str());
		EditFieldTable("WidgetFields", *widgetType, *widget, nullptr, [this, node, widget](const FieldInfo<Widget>& field)
		{
			if (std::optional<FieldValue> value = field.get(*widget)) { StoreField(node->fields, field.name, std::move(*value)); }
			undoRedo->MarkEdited(*this);
			shouldRebuildPreview = true;
		});
	}
}

void WidgetDesignerPanel::DrawNameField(WidgetNodeData& node)
{
	// 선택이 바뀌면 입력 중이던 글자와 안내를 버린다.
	if (nameBufferPath != selectedPath)
	{
		nameBuffer = node.name;
		nameBufferPath = selectedPath;
		nameError.clear();
	}

	ImGui::TextUnformatted("Name");
	ImGui::SameLine();
	ImGui::SetNextItemWidth(-FLT_MIN);
	const bool entered = ImGui::InputText("##Name", &nameBuffer, ImGuiInputTextFlags_EnterReturnsTrue);
	// Enter를 누르거나 칸을 벗어날 때만 적용해, 입력 중인 이름이 겹침 검사에 걸리지 않게 한다.
	if (entered || ImGui::IsItemDeactivatedAfterEdit())
	{
		// FindWidget이 이름으로 찾으므로 비어 있지 않은 이름은 파일 안에서 유일해야 한다.
		if (!nameBuffer.empty() && IsNameUsedByOther(node, nameBuffer))
		{
			nameError = "'" + nameBuffer + "'은(는) 다른 위젯이 쓰는 이름입니다.";
			nameBuffer = node.name;
		}
		else
		{
			// 같은 이름으로 Enter만 누른 경우는 바뀐 것으로 치지 않는다.
			if (node.name != nameBuffer)
			{
				node.name = nameBuffer;
				undoRedo->MarkEdited(*this);
				shouldRebuildPreview = true;
			}
			nameError.clear();
		}
	}
	if (!nameError.empty()) { ImGui::TextColored(ImVec4{ 1.0f, 0.4f, 0.4f, 1.0f }, "%s", nameError.c_str()); }
}

WidgetNodeData* WidgetDesignerPanel::FindNode(const std::vector<std::size_t>& path)
{
	WidgetNodeData* node = &document;
	for (const std::size_t index : path)
	{
		if (index >= node->children.size()) { return nullptr; }
		node = &node->children[index];
	}
	return node;
}

Widget* WidgetDesignerPanel::FindPreviewWidget(const std::vector<std::size_t>& path) const
{
	Widget* widget = previewRoot;
	for (const std::size_t index : path)
	{
		if (widget == nullptr || index >= widget->GetChildCount()) { return nullptr; }
		widget = &widget->GetChildAt(index);
	}
	return widget;
}

bool WidgetDesignerPanel::IsNameUsedByOther(const WidgetNodeData& node, std::string_view name) const
{
	return HasNameExcept(document, node, name);
}

void WidgetDesignerPanel::RebuildPreview()
{
	// 끌던 위젯이 파괴되므로 끌기를 버린다.
	previewDrag.reset();
	ClearPreview();
	World* world = previewContext->GetWorld();
	if (world == nullptr) { return; }

	// 만들 수 없으면 원인을 로그로 남기고 nullptr이다. AddRootWidget은 nullptr을 받지 않고 nullptr을 돌려준다.
	previewRoot = world->GetWidgetLayer().AddRootWidget(InstantiateWidgetTree(document, relativePath));
}

void WidgetDesignerPanel::ClearPreview()
{
	World* world = previewContext->GetWorld();
	if (previewRoot != nullptr && world != nullptr)
	{
		// 돌려받은 위젯은 여기서 파괴된다.
		world->GetWidgetLayer().RemoveRootWidget(*previewRoot);
	}
	previewRoot = nullptr;
}

std::shared_ptr<const EditorUndoState> WidgetDesignerPanel::CaptureUndoState()
{
	return std::make_shared<const DesignerUndoState>(document, selectedPath);
}

bool WidgetDesignerPanel::RestoreUndoState(const EditorUndoState& state)
{
	// 이 패널이 찍은 상태만 받는다(EditorUndoRedo가 칸마다 찍은 문서를 기억한다).
	const DesignerUndoState& designerState = static_cast<const DesignerUndoState&>(state);
	document = designerState.document;
	selectedPath = designerState.selectedPath;
	// 이전 데이터의 경로를 가리키는 작업과 입력을 버린다. 끌기는 RebuildPreview가 버린다.
	pendingTreeEdit.reset();
	nameBufferPath.reset();
	RebuildPreview();
	return true;
}

void WidgetDesignerPanel::Close()
{
	// 닫은 파일의 기록은 되돌릴 대상이 없으므로 뺀다.
	undoRedo->Unregister(*this);
	relativePath.clear();
	document = WidgetNodeData{};
	// 닫은 파일에 남긴 요청을 다음 파일에 쓰지 않는다.
	saveRequested = false;
	closeRequested = false;
	previewDrag.reset();
	pendingTreeEdit.reset();
	selectedPath.reset();
	// 다른 파일의 같은 위치를 고를 때 이전 이름이 남지 않게 한다.
	nameBufferPath.reset();
	ClearPreview();
}
