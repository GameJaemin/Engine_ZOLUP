#include "HierarchyPanel.h"

#include "AssetManager.h"
#include "Component/ComponentTypeRegistry.h"
#include "Component/PrefabInstanceComponent.h"
#include "Component/RigidBodyComponent.h"
#include "Component/TransformComponent.h"
#include "Core/Log.h"
#include "Core/Math/Transform.h"
#include "EditorAssetDragDrop.h"
#include "EditorSelection.h"
#include "EditorVisibility.h"
#include "GameObject.h"
#include "Paths.h"
#include "Prefab/Prefab.h"
#include "World.h"

#include <imgui.h>
#include <imgui_internal.h>
#include <imgui_stdlib.h>

#include <algorithm>
#include <cctype>
#include <cfloat>
#include <cmath>
#include <cstddef>
#include <cstring>
#include <filesystem>
#include <format>
#include <functional>
#include <memory>
#include <string_view>
#include <system_error>
#include <typeinfo>
#include <utility>
#include <vector>

namespace
{
	constexpr const char* CreatePrefabPopupName = "프리팹 만들기###Create Prefab";
	// Prefab을 저장할 수 있는 저장소 기준 폴더다. 저장 폴더 나무의 맨 위다.
	constexpr std::string_view PrefabContentRoot = "Game/Content";
	// 처음 고를 폴더가 PrefabContentRoot 아래가 아닐 때 대신 고르는 폴더다.
	constexpr std::string_view FallbackPrefabFolder = "Game/Content/Prefabs";
	// LoadEditorFont가 합친 Font Awesome 7 Free Solid의 글자를 UTF-8로 적은 것이다.
	constexpr const char* FolderIcon = "\xEF\x81\xBB";     // U+F07B folder
	constexpr const char* GameObjectIcon = "\xEF\x86\xB2"; // U+F1B2 cube
	constexpr const char* EyeIcon = "\xEF\x81\xAE";        // U+F06E eye
	constexpr const char* EyeSlashIcon = "\xEF\x81\xB0";   // U+F070 eye-slash

	// child의 월드 위치, 회전, 크기를 유지하도록 로컬 Transform을 바꾸고 newParent에 붙인다. nullptr면 루트로 뗀다.
	// 새 부모 행렬을 되돌릴 수 없거나 SetParent가 거절하면 아무것도 바꾸지 않고 false를 반환한다.
	bool SetParentKeepingWorldTransform(GameObject& child, GameObject* newParent)
	{
		// 같은 부모면 다시 계산하지 않는다. 행렬을 나누는 과정의 float 오차로 값이 조금씩 바뀌는 것을 막는다.
		if (newParent == child.GetParent()) { return true; }

		TransformComponent* transform = child.GetComponent<TransformComponent>();

		// 루트가 되면 월드 행렬이 곧 로컬 행렬이다.
		Matrix4x4 localMatrix = transform->GetWorldMatrix();
		if (newParent != nullptr)
		{
			Matrix4x4 inverseParent;
			if (!newParent->GetComponent<TransformComponent>()->GetWorldMatrix().GetAffineInverse(inverseParent)) { return false; }

			// 행 벡터 규칙이라 왼쪽 행렬부터 적용된다. 내 월드 변환을 한 뒤 새 부모의 월드 변환을 되돌린다.
			localMatrix = localMatrix * inverseParent;
		}

		Transform local = Transform::CreateFromMatrix(localMatrix);

		// 부모 크기가 축마다 다르고 회전이 섞이면 기울임 때문에 회전의 길이가 1에서 벗어날 수 있어 1로 맞춘다.
		const Quaternion& rotation = local.rotation;
		const float length = std::sqrt(rotation.x * rotation.x + rotation.y * rotation.y + rotation.z * rotation.z + rotation.w * rotation.w);
		if (!std::isfinite(length) || length <= 0.0f) { return false; }
		local.rotation = Quaternion{ rotation.x / length, rotation.y / length, rotation.z / length, rotation.w / length };

		// 계산이 모두 끝난 뒤에 관계를 바꿔, 실패하면 아무것도 바뀌지 않게 한다.
		if (!child.SetParent(newParent)) { return false; }
		transform->SetTransform(local);
		return true;
	}

	// 이름에 문제가 있으면 창에 보일 이유를, 없으면 nullptr를 돌려준다.
	const char* FindPrefabNameProblem(std::string_view name, const std::string& prefabPath)
	{
		if (const char* problem = Paths::FindFileNameProblem(name)) { return problem; }

		std::filesystem::path absolutePath;
		if (!Paths::GetAbsolutePath(prefabPath, absolutePath)) { return "프리팹 경로를 확인할 수 없습니다."; }
		std::error_code existsError;
		if (std::filesystem::exists(absolutePath, existsError)) { return "같은 이름의 프리팹이 이미 있습니다."; }
		if (existsError) { return "프리팹 파일이 있는지 확인할 수 없습니다."; }

		return nullptr;
	}

	// 넘치면 잘라 넣고 항상 널 문자로 끝낸다. UTF-8 글자 중간에서 잘릴 수 있지만 이름 창에서 고칠 수 있다.
	void CopyToBuffer(std::string_view text, std::array<char, 128>& buffer)
	{
		const std::size_t length = std::min(text.size(), buffer.size() - 1);
		std::copy_n(text.data(), length, buffer.data());
		buffer[length] = '\0';
	}

	// 폴더 경로를 /로 잘라 빈 칸은 버린다. "/Lights//Interior/" -> Lights, Interior. 반환 값은 folderPath를 빌려 쓴다.
	std::vector<std::string_view> SplitFolderPath(std::string_view folderPath)
	{
		std::vector<std::string_view> segments;
		std::size_t start = 0;
		while (start <= folderPath.size())
		{
			std::size_t end = folderPath.find('/', start);
			if (end == std::string_view::npos) { end = folderPath.size(); }
			if (end > start) { segments.push_back(folderPath.substr(start, end - start)); }
			start = end + 1;
		}
		return segments;
	}

	// 잘라 낸 칸을 /로 잇는다. 나무의 폴더 경로와 드러낼 경로를 같은 규칙으로 만들어 비교하기 위해 쓴다.
	std::string JoinFolderPath(const std::vector<std::string_view>& segments)
	{
		std::string path;
		for (const std::string_view segment : segments)
		{
			if (!path.empty()) { path += '/'; }
			path += segment;
		}
		return path;
	}

	// folderPath가 revealFolderPath와 같거나 그 위쪽 폴더면 true다. /까지 비교해 Light 폴더가 Lights/... 를 펼치지 않게 한다.
	bool IsSameOrParentFolder(std::string_view folderPath, std::string_view revealFolderPath)
	{
		if (revealFolderPath == folderPath) { return true; }
		return revealFolderPath.size() > folderPath.size()
			&& revealFolderPath.starts_with(folderPath)
			&& revealFolderPath[folderPath.size()] == '/';
	}

	// 정리된 경로의 부모 경로를 돌려준다. 맨 위 폴더면 빈 문자열이다. 예: Lights/Interior -> Lights
	std::string ParentFolderPath(std::string_view folderPath)
	{
		const std::size_t slash = folderPath.rfind('/');
		return (slash == std::string_view::npos) ? std::string() : std::string(folderPath.substr(0, slash));
	}

	// 폴더 이름 한 칸에 문제가 있으면 창에 보일 이유를, 없으면 nullptr를 돌려준다. nameExists는 같은 위치에 같은 이름 폴더가 있는지다.
	const char* FindFolderNameProblem(std::string_view name, bool nameExists)
	{
		if (name.find_first_not_of(' ') == std::string_view::npos) { return "이름을 입력해 주세요."; }
		if (name.find('/') != std::string_view::npos) { return "폴더 이름에 /를 사용할 수 없습니다."; }
		// 같은 이름을 허용하면 두 폴더가 말없이 합쳐지고, 되돌리기가 없어 나눌 수 없다.
		if (nameExists) { return "같은 이름의 폴더가 이미 있습니다."; }
		return nullptr;
	}

	// 모드마다 제목은 다르지만 ### 뒤가 같아 ImGui는 같은 창으로 본다.
	constexpr const char* MoveToNewFolderPopupTitle = "새 폴더로 이동###HierarchyFolderName";
	constexpr const char* NewFolderPopupTitle = "새 폴더###HierarchyFolderName";
	constexpr const char* RenameFolderPopupTitle = "폴더 이름 변경###HierarchyFolderName";

	// text에 pattern이 들어 있으면 true다. ASCII 글자만 대소문자를 무시한다. pattern이 비면 true다.
	bool ContainsIgnoreCase(std::string_view text, std::string_view pattern)
	{
		if (pattern.empty()) { return true; }

		const auto equalIgnoreCase = [](char a, char b) { return std::tolower(static_cast<unsigned char>(a)) == std::tolower(static_cast<unsigned char>(b)); };
		return std::search(text.begin(), text.end(), pattern.begin(), pattern.end(), equalIgnoreCase) != text.end();
	}

	// 이름이나 붙은 컴포넌트의 타입 이름(Inspector 머리글과 같은 이름)에 text가 들어 있으면 true다.
	bool MatchesSearch(const GameObject& object, std::string_view text)
	{
		if (ContainsIgnoreCase(object.GetName(), text)) { return true; }

		const ComponentTypeRegistry& registry = ComponentTypeRegistry::Get();
		for (const std::unique_ptr<Component>& component : object.GetComponents())
		{
			const ComponentTypeInfo* typeInfo = registry.Find(*component);
			const char* typeName = typeInfo != nullptr ? typeInfo->name.c_str() : typeid(*component).name();
			if (ContainsIgnoreCase(typeName, text)) { return true; }
		}
		return false;
	}

	// 선택에 없으면 끝에 더하고, 이미 있으면 뺐다가 다시 넣어 끝으로 옮긴다. 목록 끝이 대표 객체다.
	void AddAsPrimary(EditorSelection& selection, GameObject& gameObject)
	{
		if (selection.IsSelected(&gameObject)) { selection.ToggleSelection(&gameObject); }
		selection.ToggleSelection(&gameObject);
	}
}

struct HierarchyPanel::FolderNode
{
	// 경로 한 칸의 이름이다. 줄에 보일 글자이자 같은 부모 안에서 줄을 구분하는 ImGui ID다. 맨 위 노드는 빈 문자열이다.
	std::string name;
	// 맨 위부터 이은 정리된 경로다. 예: Lights/Interior. 선택 객체를 드러낼 때 비교에만 쓴다.
	std::string path;
	// 하위 폴더다. 이름순(바이트 비교)으로 둔다.
	std::vector<FolderNode> folders;
	// 이 폴더에 바로 들어 있는 루트 객체다. World 등록 순서이며 이 Draw 동안만 빌려 쓴다.
	std::vector<GameObject*> objects;
};

HierarchyPanel::FolderNode HierarchyPanel::BuildFolderTree(World& world)
{
	FolderNode root;

	// 맨 위에서 출발해 경로 한 칸씩 내려간다. 없는 폴더는 이름순 자리에 만든다.
	// 돌려준 참조는 다음 호출이 같은 folders에 폴더를 끼워 넣기 전까지만 쓴다.
	const auto findOrAddFolder = [&root](std::string_view folderPath) -> FolderNode&
	{
		FolderNode* current = &root;
		for (const std::string_view segment : SplitFolderPath(folderPath))
		{
			std::vector<FolderNode>& folders = current->folders;
			auto found = std::lower_bound(folders.begin(), folders.end(), segment, [](const FolderNode& folder, std::string_view name) { return folder.name < name; });
			if (found == folders.end() || found->name != segment)
			{
				FolderNode folder;
				folder.name = std::string(segment);
				folder.path = current->path.empty() ? folder.name : std::format("{}/{}", current->path, folder.name);
				found = folders.insert(found, std::move(folder));
			}
			current = &*found;
		}
		return *current;
	};

	// World 목록의 폴더는 객체가 없어도 보인다.
	for (const std::string& folderPath : world.GetFolderPaths())
	{
		findOrAddFolder(folderPath);
	}

	for (const std::unique_ptr<GameObject>& object : world.GetGameObjects())
	{
		if (object->GetParent() != nullptr) { continue; }
		if (object->IsPendingDestroy()) { continue; }
		findOrAddFolder(object->GetFolderPath()).objects.push_back(object.get());
	}
	return root;
}

void HierarchyPanel::BuildSearchResult(World& world)
{
	searchMatches.clear();
	searchShownObjects.clear();
	searchShownFolders.clear();
	if (!IsSearching()) { return; }

	for (const std::unique_ptr<GameObject>& object : world.GetGameObjects())
	{
		if (object->IsPendingDestroy() || !MatchesSearch(*object, searchText)) { continue; }
		searchMatches.insert(object.get());

		// 자신부터 루트까지 보이게 한다. 폴더는 루트에만 있으므로 루트의 폴더와 그 위쪽 폴더를 보이게 한다.
		const GameObject* root = object.get();
		for (const GameObject* current = object.get(); current != nullptr; current = current->GetParent())
		{
			searchShownObjects.insert(current);
			root = current;
		}
		for (std::string path = JoinFolderPath(SplitFolderPath(root->GetFolderPath())); !path.empty(); path = ParentFolderPath(path))
		{
			searchShownFolders.insert(path);
		}
	}
}

void HierarchyPanel::DrawFolderNode(const FolderNode& folder, EditorSelection& selection, EditorVisibility& visibility, const std::vector<const GameObject*>& revealPath, const std::string& revealFolderPath)
{
	for (const FolderNode& child : folder.folders)
	{
		if (IsSearching() && !searchShownFolders.contains(child.path)) { continue; }

		// 선택 객체가 이 폴더 안(더 깊은 폴더 포함)에 있거나 검색어가 바뀐 프레임이면 펼친다.
		if (expandSearchResults || (!revealFolderPath.empty() && IsSameOrParentFolder(child.path, revealFolderPath)))
		{
			ImGui::SetNextItemOpen(true);
		}

		// 처음에는 펼쳐 두어 객체가 접힌 폴더에 숨지 않게 한다. 폴더 아이콘으로 객체 줄과 구분한다.
		// 한 번 클릭은 선택에 쓰므로 펼치기와 접기는 화살표나 더블클릭으로 한다(Unreal Outliner와 같다).
		ImGuiTreeNodeFlags folderFlags = ImGuiTreeNodeFlags_DefaultOpen | ImGuiTreeNodeFlags_SpanAvailWidth
			| ImGuiTreeNodeFlags_OpenOnArrow | ImGuiTreeNodeFlags_OpenOnDoubleClick;
		if (selection.IsFolderSelected(child.path)) { folderFlags |= ImGuiTreeNodeFlags_Selected; }
		const bool isOpen = ImGui::TreeNodeEx(child.name.c_str(), folderFlags, "%s %s", FolderIcon, child.name.c_str());
		visibleRows.push_back({ nullptr, child.path });

		// 화살표나 더블클릭으로 펼친 클릭은 선택으로 보지 않는다. Shift면 범위 선택을 순회 뒤로 미룬다.
		if (ImGui::IsItemClicked(ImGuiMouseButton_Left) && !ImGui::IsItemToggledOpen())
		{
			const ImGuiIO& io = ImGui::GetIO();
			if (io.KeyShift) { rangeSelectEnd = VisibleRow{ nullptr, child.path }; }
			else
			{
				if (io.KeyCtrl) { selection.ToggleFolderSelection(child.path); }
				else { selection.SelectFolder(child.path); }
				rangeAnchorID = ObjectID{};
				rangeAnchorFolderPath = child.path;
			}
		}

		// 객체를 폴더 줄에 놓으면 그 폴더로 옮기는 요청만 남긴다. 적용은 Draw의 순회가 끝난 뒤에 한다.
		if (ImGui::BeginDragDropTarget())
		{
			if (const ImGuiPayload* payload = ImGui::AcceptDragDropPayload(GameObjectDragPayloadType))
			{
				folderMoveRequest = FolderMoveRequest{ ReadDraggedObjectID(*payload), child.path };
			}
			ImGui::EndDragDropTarget();
		}

		// 이름 창은 메뉴 안에서 바로 열지 않고 다음 Draw에서 연다. 메뉴 안에서 열면 창 ID가 이 폴더 줄 범위에 묶인다.
		if (ImGui::BeginPopupContextItem())
		{
			if (ImGui::MenuItem("새 폴더..."))
			{
				folderNamePopup = FolderNamePopup{ FolderNamePopupMode::NewFolder, ObjectID{}, child.path, {} };
				CopyToBuffer("New Folder", folderNameBuffer);
				openFolderNamePopup = true;
			}
			if (ImGui::MenuItem("이름 변경..."))
			{
				folderNamePopup = FolderNamePopup{ FolderNamePopupMode::Rename, ObjectID{}, folder.path, child.path };
				CopyToBuffer(child.name, folderNameBuffer);
				openFolderNamePopup = true;
			}
			// 선택된 폴더를 우클릭했으면 선택 전체를, 아니면 이 폴더만 지운다. 객체 줄의 Delete와 같은 규칙이다.
			if (ImGui::MenuItem("폴더 삭제"))
			{
				if (selection.IsFolderSelected(child.path)) { deleteSelectionRequested = true; }
				else { folderDeleteRequest = FolderDeleteRequest{ child.path, folder.path }; }
			}
			ImGui::EndPopup();
		}

		if (isOpen)
		{
			DrawFolderNode(child, selection, visibility, revealPath, revealFolderPath);
			ImGui::TreePop();
		}
	}

	for (GameObject* object : folder.objects)
	{
		if (IsSearching() && !searchShownObjects.contains(object)) { continue; }
		DrawGameObjectNode(*object, selection, visibility, revealPath);
	}
}

const HierarchyPanel::FolderNode* HierarchyPanel::FindFolder(const FolderNode& rootFolder, std::string_view path)
{
	const FolderNode* current = &rootFolder;
	for (const std::string_view segment : SplitFolderPath(path))
	{
		const auto found = std::find_if(current->folders.begin(), current->folders.end(), [segment](const FolderNode& folder) { return folder.name == segment; });
		if (found == current->folders.end()) { return nullptr; }
		current = &*found;
	}
	return current;
}

void HierarchyPanel::DrawFolderNamePopup(const FolderNode& rootFolder)
{
	if (!folderNamePopup.has_value()) { return; }

	// 창이 열려 있는 동안 메뉴가 folderNamePopup을 바꿀 수 없지만, 닫을 때 비우므로 복사해 둔다.
	const FolderNamePopup popup = *folderNamePopup;
	const bool isRename = popup.mode == FolderNamePopupMode::Rename;
	const char* title = isRename ? RenameFolderPopupTitle : (popup.mode == FolderNamePopupMode::NewFolder ? NewFolderPopupTitle : MoveToNewFolderPopupTitle);
	if (std::exchange(openFolderNamePopup, false)) { ImGui::OpenPopup(title); }
	if (!ImGui::BeginPopupModal(title, nullptr, ImGuiWindowFlags_AlwaysAutoResize)) { return; }

	if (ImGui::IsWindowAppearing()) { ImGui::SetKeyboardFocusHere(); }
	const bool enterPressed = ImGui::InputText("이름", folderNameBuffer.data(), folderNameBuffer.size(), ImGuiInputTextFlags_EnterReturnsTrue);

	const std::string name = folderNameBuffer.data();
	const std::string newPath = popup.parentPath.empty() ? name : std::format("{}/{}", popup.parentPath, name);

	// 부모 폴더가 그사이 사라졌으면(객체가 모두 빠짐) 같은 이름 폴더도 없다.
	const FolderNode* parent = FindFolder(rootFolder, popup.parentPath);
	const bool nameExists = parent != nullptr && std::any_of(parent->folders.begin(), parent->folders.end(), [&name](const FolderNode& folder) { return folder.name == name; });
	const char* problem = FindFolderNameProblem(name, nameExists);
	ImGui::TextDisabled("%s", problem != nullptr ? problem : newPath.c_str());

	ImGui::BeginDisabled(problem != nullptr);
	if (ImGui::Button(isRename ? "이름 변경" : "만들기") || (enterPressed && problem == nullptr))
	{
		if (isRename) { folderRenameRequest = FolderRenameRequest{ popup.oldPath, newPath }; }
		else
		{
			// 만든 폴더는 목록에 남겨, 나중에 객체가 모두 빠져도 사라지지 않게 한다.
			folderCreateRequest = newPath;
			if (popup.mode == FolderNamePopupMode::MoveToNewFolder) { folderMoveRequest = FolderMoveRequest{ popup.objectID, newPath }; }
		}
		folderNamePopup.reset();
		ImGui::CloseCurrentPopup();
	}
	ImGui::EndDisabled();
	ImGui::SameLine();
	if (ImGui::Button("취소") || ImGui::IsKeyPressed(ImGuiKey_Escape))
	{
		folderNamePopup.reset();
		ImGui::CloseCurrentPopup();
	}

	ImGui::EndPopup();
}

void HierarchyPanel::ApplyFolderCreateRequest(World& world)
{
	const std::optional<std::string> request = std::exchange(folderCreateRequest, std::nullopt);
	if (!request) { return; }

	// 파일에서 읽은 경로는 정리되지 않았을 수 있으므로 정리한 모양으로 비교한다.
	std::vector<std::string> folderPaths = world.GetFolderPaths();
	const bool exists = std::any_of(folderPaths.begin(), folderPaths.end(), [&request](const std::string& folderPath) { return JoinFolderPath(SplitFolderPath(folderPath)) == *request; });
	if (exists) { return; }

	folderPaths.push_back(*request);
	world.SetFolderPaths(std::move(folderPaths));
	didModifyWorld = true;
}

void HierarchyPanel::ApplyFolderMoveRequest(World& world)
{
	const std::optional<FolderMoveRequest> request = std::exchange(folderMoveRequest, std::nullopt);
	if (!request) { return; }

	// 같은 프레임에 삭제되었거나 다른 World의 객체면 아무것도 바꾸지 않는다.
	GameObject* object = world.FindGameObject(request->objectID);
	if (object == nullptr || object->IsPendingDestroy()) { return; }

	// 폴더는 루트 객체에만 있으므로 자식이면 먼저 뗀다. 프리팹 인스턴스 안쪽을 떼면 저장할 때 인스턴스를 접을 수 없다.
	if (object->GetParent() != nullptr)
	{
		if (IsInsidePrefabInstance(*object, AssetManager::Get()))
		{
			Log::Write(LogLevel::Warning, "Editor", std::format("Could not move {} to a folder: inside a prefab instance", object->GetName()));
			return;
		}
		if (!SetParentKeepingWorldTransform(*object, nullptr))
		{
			Log::Write(LogLevel::Warning, "Editor", std::format("Could not move {} to a folder: could not detach it from its parent", object->GetName()));
			return;
		}
		didModifyWorld = true;
	}

	if (object->GetFolderPath() == request->folderPath) { return; }
	// 위에서 루트로 만들었으므로 항상 받아들인다.
	object->SetFolderPath(request->folderPath);
	didModifyWorld = true;
}

void HierarchyPanel::ApplyFolderRenameRequest(World& world)
{
	const std::optional<FolderRenameRequest> request = std::exchange(folderRenameRequest, std::nullopt);
	if (!request) { return; }

	if (ReplaceFolderPathPrefix(world, request->oldPath, request->newPath)) { didModifyWorld = true; }
}

void HierarchyPanel::ApplyFolderDeleteRequest(World& world)
{
	const std::optional<FolderDeleteRequest> request = std::exchange(folderDeleteRequest, std::nullopt);
	if (!request) { return; }

	// 폴더 지우기는 안의 경로를 부모 경로로 바꾸는 것과 같다. 예: Lights/Interior를 지우면 Lights/Interior/Lamp -> Lights/Lamp
	if (ReplaceFolderPathPrefix(world, request->path, request->parentPath)) { didModifyWorld = true; }
}

bool HierarchyPanel::ReplaceFolderPathPrefix(World& world, const std::string& oldPath, const std::string& newPath)
{
	// 새 경로가 빈 문자열이면 앞에 /가 남으므로 다시 정리한다. 예: "" + "/Lamp" -> Lamp
	const auto replacePrefix = [&oldPath, &newPath](const std::string& current)
	{
		return JoinFolderPath(SplitFolderPath(newPath + current.substr(oldPath.size())));
	};

	bool didChange = false;
	for (const std::unique_ptr<GameObject>& object : world.GetGameObjects())
	{
		if (object->GetParent() != nullptr || object->IsPendingDestroy()) { continue; }

		// 표시와 같은 규칙으로 정리한 경로로 비교한다. 예: 옛 경로 Lights, 새 경로 Light이면 Lights/Interior -> Light/Interior
		const std::string current = JoinFolderPath(SplitFolderPath(object->GetFolderPath()));
		if (!IsSameOrParentFolder(oldPath, current)) { continue; }

		object->SetFolderPath(replacePrefix(current));
		didChange = true;
	}

	// 목록의 빈 폴더도 같은 규칙으로 바꾼다. 지우기로 같은 이름 폴더와 합쳐지면 겹치는 경로는 하나만, 맨 위(빈 경로)가 되면 빼고 남긴다.
	std::vector<std::string> folderPaths;
	bool didChangeListedFolder = false;
	for (const std::string& folderPath : world.GetFolderPaths())
	{
		std::string current = JoinFolderPath(SplitFolderPath(folderPath));
		if (IsSameOrParentFolder(oldPath, current))
		{
			current = replacePrefix(current);
			didChangeListedFolder = true;
		}
		if (current.empty() || std::find(folderPaths.begin(), folderPaths.end(), current) != folderPaths.end()) { continue; }
		folderPaths.push_back(std::move(current));
	}
	if (didChangeListedFolder)
	{
		world.SetFolderPaths(std::move(folderPaths));
		didChange = true;
	}
	return didChange;
}

std::optional<HierarchyCreatePrefabRequest> HierarchyPanel::TakeCreatePrefabRequest()
{
	return std::exchange(createPrefabRequest, std::nullopt);
}

void HierarchyPanel::OpenCreatePrefabPopup(const GameObject& root, std::string_view folder)
{
	// 메뉴는 이 경우를 비활성으로 막지만, 콘텐츠 브라우저에 놓을 때는 아무 객체나 올 수 있어 여기서도 거절한다.
	if (root.GetComponent<PrefabInstanceComponent>() != nullptr || IsInsidePrefabInstance(root, AssetManager::Get()))
	{
		Log::Write(LogLevel::Warning, "Editor", std::format("Cannot create a prefab from {}: it is a prefab instance or inside one", root.GetName()));
		return;
	}

	createPrefabRootID = root.GetObjectID();
	createPrefabFolder = IsSameOrParentFolder(PrefabContentRoot, folder) ? std::string(folder) : std::string(FallbackPrefabFolder);
	CopyToBuffer(root.GetName(), prefabNameBuffer);
	openCreatePrefabPopup = true;
}

bool HierarchyPanel::DeleteSelectedFolders(World& world, EditorSelection& selection)
{
	std::vector<std::string> paths = selection.GetSelectedFolderPaths();
	if (paths.empty()) { return false; }

	// 지운 경로에 하위 폴더가 올라와 합쳐질 수 있으므로, 지우기 전에 선택에서 뺀다.
	for (const std::string& path : paths) { selection.ToggleFolderSelection(path); }

	// 자식 경로는 부모 경로보다 사전순으로 뒤이므로, 내림차순이면 깊은 폴더부터 지운다(Unreal DeleteFoldersEnd와 같다).
	std::ranges::sort(paths, std::ranges::greater{});
	bool didChange = false;
	for (const std::string& path : paths)
	{
		// 함께 지우는 폴더를 건너뛰고, 남는 가장 가까운 상위 폴더를 찾는다. 빈 문자열은 맨 위다.
		std::string parentPath = ParentFolderPath(path);
		while (!parentPath.empty() && std::ranges::find(paths, parentPath) != paths.end()) { parentPath = ParentFolderPath(parentPath); }
		if (ReplaceFolderPathPrefix(world, path, parentPath)) { didChange = true; }
	}
	return didChange;
}

void HierarchyPanel::Draw(World& world, EditorSelection& selection, EditorVisibility& visibility)
{
	// 창이 접혀 일찍 끝나도 지난 프레임의 결과가 남지 않게 맨 앞에서 비운다.
	didModifyWorld = false;

	if (ImGui::Begin(WindowName))
	{
		if (ImGui::Button("빈 오브젝트 만들기"))
		{
			GameObject* object = world.CreateGameObject("Empty Object", Transform{});
			if (object != nullptr)
			{
				didModifyWorld = true;
				selection.Select(object);
			}
		}

		ImGui::SetNextItemWidth(-FLT_MIN);
		// 검색어를 모두 지운 프레임은 평소 트리를 그리므로 펼치지 않는다.
		if (ImGui::InputTextWithHint("##HierarchySearch", "이름 또는 컴포넌트 검색", &searchText)) { expandSearchResults = IsSearching(); }
		BuildSearchResult(world);

		// 글자 입력 중이 아니고 모달 창이 없을 때만 받는다. 창이 가려져 있으면 여기까지 오지 않으므로 무시된다.
		bool startedRename = false;
		if (ImGui::Shortcut(ImGuiKey_F2, ImGuiInputFlags_RouteGlobal) && !ImGui::GetIO().WantTextInput
			&& ImGui::GetTopMostPopupModal() == nullptr)
		{
			const GameObject* selected = selection.GetSelectedGameObject();
			if (selected != nullptr && !selected->IsPendingDestroy())
			{
				renamingObjectID = selected->GetObjectID();
				renameBuffer = selected->GetName();
				focusRenameInput = true;
				startedRename = true;
			}
		}
		// 다른 객체를 고르거나 선택이 비면 고치던 이름은 버린다.
		if (renamingObjectID.IsValid())
		{
			const GameObject* selected = selection.GetSelectedGameObject();
			if (selected == nullptr || selected->GetObjectID() != renamingObjectID) { renamingObjectID = ObjectID{}; }
		}

		// 선택 번호가 바뀐 뒤 창이 처음 그려질 때만 선택 객체와 조상들을 모은다. 맨 앞이 선택 객체다.
		// F2로 이름 고치기를 시작한 프레임에도 모아서, 접힌 조상 안의 줄을 펼쳐 입력 칸이 보이게 한다.
		// 가려진 탭은 여기까지 오지 않으므로 다음에 보일 때 드러난다.
		std::vector<const GameObject*> revealPath;
		if (selection.GetSelectionVersion() != revealedSelectionVersion || startedRename)
		{
			for (const GameObject* object = selection.GetSelectedGameObject(); object != nullptr; object = object->GetParent())
			{
				revealPath.push_back(object);
			}
		}

		// 루트 객체를 폴더별로 먼저 모은 뒤 그린다. 등록 순서대로 바로 그리면 같은 폴더의 객체가 흩어지기 때문이다.
		const FolderNode rootFolder = BuildFolderTree(world);

		// 사라진 폴더(마지막 객체가 빠졌거나 Undo, Stop으로 경로가 없어진 폴더)는 선택에서 뺀다.
		// 남겨 두면 같은 경로의 폴더가 다시 생길 때 클릭 없이 선택된다.
		const std::vector<std::string> selectedFolderPaths = selection.GetSelectedFolderPaths(); // 빼는 동안 원본이 바뀌므로 복사한다
		for (const std::string& folderPath : selectedFolderPaths)
		{
			if (FindFolder(rootFolder, folderPath) == nullptr) { selection.ToggleFolderSelection(folderPath); }
		}

		// revealPath의 마지막은 선택 객체의 루트 조상이다. 폴더는 루트에만 있으므로 그 경로로 펼칠 폴더를 정한다.
		std::string revealFolderPath;
		if (!revealPath.empty()) { revealFolderPath = JoinFolderPath(SplitFolderPath(revealPath.back()->GetFolderPath())); }

		// 목록만 자식 창에서 스크롤해, 위의 버튼과 검색 칸은 스크롤해도 남게 한다.
		if (ImGui::BeginChild("##HierarchyList"))
		{
			visibleRows.clear();
			drewRenameRow = false;
			// 목록 전체를 눈 칸 폭만큼 밀고, 밀기 전 위치를 눈 칸으로 쓴다. 두 아이콘의 폭이 달라도 칸이 움직이지 않게 넓은 쪽에 맞춘다.
			const float visibilityColumnWidth = ImGui::CalcTextSize(EyeSlashIcon).x + ImGui::GetStyle().FramePadding.x * 2.0f + ImGui::GetStyle().ItemSpacing.x;
			visibilityColumnX = ImGui::GetCursorPosX();
			ImGui::Indent(visibilityColumnWidth);
			// 검색 중의 펼침 상태를 평소 트리와 나눠, 검색어를 지우면 원래 접힘 상태로 돌아가게 한다.
			const bool isSearching = IsSearching();
			if (isSearching) { ImGui::PushID("Search"); }
			DrawFolderNode(rootFolder, selection, visibility, revealPath, revealFolderPath);
			if (isSearching) { ImGui::PopID(); }
			expandSearchResults = false;
			ImGui::Unindent(visibilityColumnWidth);
			ApplyRangeSelection(selection);
			// 고치던 객체의 줄을 그리지 못했으면(삭제 예정, Undo로 사라짐 등) 끝낸다.
			if (!drewRenameRow) { renamingObjectID = ObjectID{}; }

			// 선택 객체를 찾지 못했어도(삭제 예정 등) 한 번만 시도한다. 그래야 다음 프레임부터 사용자가 조상 노드를 접을 수 있다.
			// 순회 중 노드 클릭으로 바뀐 선택은 이미 보이는 줄이므로 함께 처리된 것으로 본다.
			revealedSelectionVersion = selection.GetSelectionVersion();

			// 목록 아래 남은 공간에 놓으면 루트로 뗀다. 목록이 창을 채워도 놓을 수 있게 한 줄 높이는 남긴다.
			const float rootDropHeight = std::max(ImGui::GetContentRegionAvail().y, ImGui::GetFrameHeight());
			ImGui::InvisibleButton("##HierarchyRootDrop", ImVec2(-FLT_MIN, rootDropHeight));
			if (ImGui::BeginDragDropTarget())
			{
				if (const ImGuiPayload* payload = ImGui::AcceptDragDropPayload(GameObjectDragPayloadType))
				{
					reparentRequest = ReparentRequest{ ReadDraggedObjectID(*payload), ObjectID{} };
				}
				ImGui::EndDragDropTarget();
			}

			// 빈 곳 우클릭은 맨 위에 폴더를 만든다. 창은 폴더 줄 메뉴와 같이 다음 Draw에서 연다.
			if (ImGui::BeginPopupContextItem())
			{
				if (ImGui::MenuItem("새 폴더..."))
				{
					folderNamePopup = FolderNamePopup{ FolderNamePopupMode::NewFolder, ObjectID{}, {}, {} };
					CopyToBuffer("New Folder", folderNameBuffer);
					openFolderNamePopup = true;
				}
				ImGui::EndPopup();
			}
		}
		// BeginChild의 결과와 상관없이 항상 짝을 맞춘다.
		ImGui::EndChild();

		// 이름 창은 자식 창 밖, Hierarchy 창 범위에서 연다.
		DrawCreatePrefabPopup();
		DrawFolderNamePopup(rootFolder);
		ApplyReparentRequest(world);
		ApplyFolderCreateRequest(world);
		ApplyFolderMoveRequest(world);
		// 이름 바꾸기는 거절되는 경우가 없으므로 적용 전에 선택 경로를 같이 바꿔 강조를 유지한다.
		if (folderRenameRequest.has_value()) { selection.RenameSelectedFolders(folderRenameRequest->oldPath, folderRenameRequest->newPath); }
		ApplyFolderRenameRequest(world);
		// 지운 경로에 하위 폴더가 올라올 수 있어(Props/Props에서 바깥 Props 지우기) 그릴 때의 정리에 맡기지 않고 적용 전에 뺀다.
		if (folderDeleteRequest.has_value())
		{
			const std::vector<std::string> pathsBeforeDelete = selection.GetSelectedFolderPaths(); // 빼는 동안 원본이 바뀌므로 복사한다
			for (const std::string& folderPath : pathsBeforeDelete)
			{
				if (IsSameOrParentFolder(folderDeleteRequest->path, folderPath)) { selection.ToggleFolderSelection(folderPath); }
			}
		}
		ApplyFolderDeleteRequest(world);
		// 선택된 객체는 삭제 예정으로 표시하고(실패한 객체는 함수가 로그로 남긴다) 선택된 폴더는 지운다. Delete 키와 같은 처리다.
		if (std::exchange(deleteSelectionRequested, false))
		{
			if (DestroySelectedGameObjects(selection)) { didModifyWorld = true; }
			if (DeleteSelectedFolders(world, selection)) { didModifyWorld = true; }
		}
	}

	ImGui::End();
}

void HierarchyPanel::ApplyRangeSelection(EditorSelection& selection)
{
	const std::optional<VisibleRow> end = std::exchange(rangeSelectEnd, std::nullopt);
	if (!end.has_value()) { return; }

	// 객체 줄은 주소로, 폴더 줄은 경로로 같은 줄인지 본다.
	const auto endIt = std::ranges::find_if(visibleRows, [&end](const VisibleRow& row)
	{
		return row.object == end->object && (row.object != nullptr || row.folderPath == end->folderPath);
	});
	if (endIt == visibleRows.end()) { return; }

	// 이미 선택된 줄은 그대로 둔다.
	const auto addRow = [&selection](const VisibleRow& row)
	{
		if (row.object == nullptr)
		{
			if (!selection.IsFolderSelected(row.folderPath)) { selection.ToggleFolderSelection(row.folderPath); }
		}
		else if (!selection.IsSelected(row.object)) { selection.ToggleSelection(row.object); }
	};
	// 클릭한 줄은 마지막에 넣는다. 객체면 목록 끝으로 옮겨 대표 객체가 되게 한다.
	const auto addEndRow = [&selection, &addRow](const VisibleRow& row)
	{
		if (row.object != nullptr) { AddAsPrimary(selection, *row.object); }
		else { addRow(row); }
	};

	const auto anchorIt = std::ranges::find_if(visibleRows, [this](const VisibleRow& row)
	{
		if (row.object == nullptr) { return !rangeAnchorFolderPath.empty() && row.folderPath == rangeAnchorFolderPath; }
		return rangeAnchorID.IsValid() && row.object->GetObjectID() == rangeAnchorID;
	});
	if (anchorIt == visibleRows.end())
	{
		// Unreal은 맨 위 줄부터 고르지만, 뜻하지 않게 많이 선택되지 않도록 클릭한 줄만 더한다.
		addEndRow(*endIt);
		rangeAnchorID = (endIt->object != nullptr) ? endIt->object->GetObjectID() : ObjectID{};
		rangeAnchorFolderPath = endIt->folderPath;
		return;
	}

	const std::ptrdiff_t step = (endIt >= anchorIt) ? 1 : -1;
	for (auto it = anchorIt; it != endIt; it += step)
	{
		addRow(*it);
	}
	addEndRow(*endIt);
}

void HierarchyPanel::DrawCreatePrefabPopup()
{
	if (std::exchange(openCreatePrefabPopup, false)) { ImGui::OpenPopup(CreatePrefabPopupName); }
	if (!ImGui::BeginPopupModal(CreatePrefabPopupName, nullptr, ImGuiWindowFlags_AlwaysAutoResize)) { return; }

	// 창이 열린 첫 프레임에만 폴더를 읽고, 고른 폴더가 보이게 펼친다.
	const bool isAppearing = ImGui::IsWindowAppearing();
	if (isAppearing) { prefabFolderTree = BuildPrefabFolderTree(); }

	ImGui::TextUnformatted("폴더");
	const float fontSize = ImGui::GetFontSize();
	if (ImGui::BeginChild("PrefabFolders", ImVec2(fontSize * 24.0f, fontSize * 14.0f), ImGuiChildFlags_Borders))
	{
		DrawPrefabFolderNode(prefabFolderTree, isAppearing);
	}
	ImGui::EndChild();

	if (isAppearing) { ImGui::SetKeyboardFocusHere(); }
	const bool enterPressed = ImGui::InputText("이름", prefabNameBuffer.data(), prefabNameBuffer.size(), ImGuiInputTextFlags_EnterReturnsTrue);

	const std::string name = prefabNameBuffer.data();
	const std::string prefabPath = std::format("{}/{}.prefab.json", createPrefabFolder, name);
	// 이름이 비었거나 쓸 수 없는 글자가 있거나 파일이 이미 있으면 이유를 보여 주고 Create를 막는다. 세션도 같은 파일 검사를 한다.
	const char* problem = FindPrefabNameProblem(name, prefabPath);
	ImGui::TextDisabled("%s", problem != nullptr ? problem : prefabPath.c_str());

	ImGui::BeginDisabled(problem != nullptr);
	if (ImGui::Button("만들기") || (enterPressed && problem == nullptr))
	{
		createPrefabRequest = HierarchyCreatePrefabRequest{ createPrefabRootID, prefabPath };
		ImGui::CloseCurrentPopup();
	}
	ImGui::EndDisabled();
	ImGui::SameLine();
	if (ImGui::Button("취소") || ImGui::IsKeyPressed(ImGuiKey_Escape)) { ImGui::CloseCurrentPopup(); }

	ImGui::EndPopup();
}

HierarchyPanel::PrefabFolderNode HierarchyPanel::BuildPrefabFolderTree()
{
	PrefabFolderNode root{ std::string(PrefabContentRoot), std::string(PrefabContentRoot), {} };
	ReadPrefabFolderChildren(root);
	return root;
}

void HierarchyPanel::ReadPrefabFolderChildren(PrefabFolderNode& node)
{
	std::filesystem::path directory;
	if (!Paths::GetAbsolutePath(node.path, directory))
	{
		Log::Write(LogLevel::Warning, "Editor", std::format("Could not resolve the folder {}", node.path));
		return;
	}

	std::error_code error;
	std::filesystem::directory_iterator iterator(directory, error);
	for (const std::filesystem::directory_iterator end; !error && iterator != end; iterator.increment(error))
	{
		// 링크를 따라가지 않고 항목 자체의 종류를 본다. 링크와 junction은 폴더로 보지 않아
		// 자기 위쪽을 가리키는 링크가 있어도 끝없이 읽지 않는다. 콘텐츠 브라우저도 이런 항목을 뺀다.
		std::error_code typeError;
		if (iterator->symlink_status(typeError).type() != std::filesystem::file_type::directory) { continue; }

		// Windows의 시스템 코드 페이지 대신 UTF-8로 이름을 받는다.
		const std::u8string nameUtf8 = iterator->path().filename().generic_u8string();
		std::string name(nameUtf8.begin(), nameUtf8.end());
		std::string path = std::format("{}/{}", node.path, name);
		node.children.push_back(PrefabFolderNode{ std::move(name), std::move(path), {} });
	}
	// 실패하면 그때까지 읽은 폴더만 쓴다.
	if (error) { Log::Write(LogLevel::Warning, "Editor", std::format("Could not read the folder {}: {}", node.path, error.message())); }

	std::ranges::sort(node.children, {}, &PrefabFolderNode::name);
	for (PrefabFolderNode& child : node.children)
	{
		ReadPrefabFolderChildren(child);
	}
}

void HierarchyPanel::DrawPrefabFolderNode(const PrefabFolderNode& node, bool reveal)
{
	const bool isSelected = node.path == createPrefabFolder;

	// 고른 폴더의 위쪽 폴더는 창이 열릴 때 펼친다. 그 뒤로는 사용자가 펼치고 접은 상태를 따른다.
	if (reveal && !isSelected && IsSameOrParentFolder(node.path, createPrefabFolder)) { ImGui::SetNextItemOpen(true); }

	// 한 번 클릭은 폴더 고르기에 쓰므로 펼치기와 접기는 화살표나 더블클릭으로 한다. Hierarchy 폴더 줄과 같다.
	ImGuiTreeNodeFlags flags = ImGuiTreeNodeFlags_SpanAvailWidth | ImGuiTreeNodeFlags_OpenOnArrow | ImGuiTreeNodeFlags_OpenOnDoubleClick;
	if (node.children.empty()) { flags |= ImGuiTreeNodeFlags_Leaf; }
	if (isSelected) { flags |= ImGuiTreeNodeFlags_Selected; }
	// 맨 위 폴더는 처음에 펼쳐 둔다. 고른 폴더가 맨 위 폴더이면 펼칠 위쪽이 없어 나무가 접힌 채 보이기 때문이다.
	if (node.path == PrefabContentRoot) { flags |= ImGuiTreeNodeFlags_DefaultOpen; }
	// 경로는 나무 안에서 겹치지 않으므로 줄 ID로 쓴다.
	const bool isOpen = ImGui::TreeNodeEx(node.path.c_str(), flags, "%s %s", FolderIcon, node.name.c_str());

	if (ImGui::IsItemClicked(ImGuiMouseButton_Left) && !ImGui::IsItemToggledOpen()) { createPrefabFolder = node.path; }
	// 폴더가 많으면 위쪽을 펼쳐도 고른 줄이 상자 밖에 있을 수 있다.
	if (reveal && isSelected) { ImGui::SetScrollHereY(); }

	if (!isOpen) { return; }
	for (const PrefabFolderNode& child : node.children)
	{
		DrawPrefabFolderNode(child, reveal);
	}
	ImGui::TreePop();
}

void HierarchyPanel::ApplyReparentRequest(World& world)
{
	const std::optional<ReparentRequest> request = std::exchange(reparentRequest, std::nullopt);
	if (!request) { return; }

	// 같은 프레임에 삭제되었거나 다른 World의 객체면 찾지 못하므로 아무것도 바꾸지 않는다.
	GameObject* child = world.FindGameObject(request->childID);
	GameObject* newParent = request->newParentID.IsValid() ? world.FindGameObject(request->newParentID) : nullptr;
	if (child == nullptr || (request->newParentID.IsValid() && newParent == nullptr)) { return; }

	// 지금 부모 위에 다시 놓으면 관계는 바뀌지 않으므로 검사와 로그 없이 끝낸다.
	// 다만 이미 루트인 객체를 빈 곳에 놓은 것은 폴더에서 빼 맨 위로 보내라는 뜻으로 본다.
	if (newParent == child->GetParent())
	{
		if (newParent == nullptr && !child->GetFolderPath().empty())
		{
			child->SetFolderPath({});
			didModifyWorld = true;
		}
		return;
	}

	// 프리팹 인스턴스 안쪽 객체를 옮기거나 그 아래에 붙이면 저장할 때 인스턴스를 접을 수 없다. 인스턴스 루트 아래는 허용한다.
	AssetManager& assets = AssetManager::Get();
	if (IsInsidePrefabInstance(*child, assets) || (newParent != nullptr && IsInsidePrefabInstance(*newParent, assets)))
	{
		Log::Write(LogLevel::Warning, "Editor", std::format("Could not move {}: inside a prefab instance", child->GetName()));
		return;
	}

	// 동적 물리 바디는 루트 객체에만 등록되고 자세도 루트에만 반영된다. 자식이 되면 시뮬레이션 결과가 객체에 반영되지 않는다.
	const RigidBodyComponent* rigidBody = child->GetComponent<RigidBodyComponent>();
	if (newParent != nullptr && rigidBody != nullptr && rigidBody->IsSimulatingPhysics())
	{
		Log::Write(LogLevel::Warning, "Editor", std::format("Could not move {}: simulated rigid bodies must stay root objects", child->GetName()));
		return;
	}

	// 순환, 삭제 예정, 크기가 0이라 되돌릴 수 없는 부모는 거절된다.
	if (!SetParentKeepingWorldTransform(*child, newParent))
	{
		const std::string parentName = newParent != nullptr ? newParent->GetName() : "root";
		Log::Write(LogLevel::Warning, "Editor", std::format("Could not move {} under {}", child->GetName(), parentName));
		return;
	}
	// 위에서 같은 부모를 걸렀으므로 여기까지 오면 부모가 실제로 바뀌었다.
	didModifyWorld = true;
	if (newParent != nullptr) { openParentID = newParent->GetObjectID(); }
}

void HierarchyPanel::DrawGameObjectNode(GameObject& gameObject, EditorSelection& selection, EditorVisibility& visibility, const std::vector<const GameObject*>& revealPath)
{
	if (gameObject.IsPendingDestroy()) { return; }

	visibleRows.push_back({ &gameObject, {} });

	bool hasVisibleChild = false;
	for (GameObject* child : gameObject.GetChildren())
	{
		if (child->IsPendingDestroy()) { continue; }
		if (IsSearching() && !searchShownObjects.contains(child)) { continue; }

		hasVisibleChild = true;
		break;
	}

	ImGuiTreeNodeFlags flags = ImGuiTreeNodeFlags_OpenOnArrow | ImGuiTreeNodeFlags_SpanAvailWidth;

	if (!hasVisibleChild)
	{
		flags |= ImGuiTreeNodeFlags_Leaf;
	}

	if (selection.IsSelected(&gameObject))
	{
		flags |= ImGuiTreeNodeFlags_Selected;
	}

	// 직전 프레임에 자식을 놓은 부모면 펼쳐서 옮긴 객체가 보이게 한다.
	if (openParentID.IsValid() && openParentID == gameObject.GetObjectID())
	{
		ImGui::SetNextItemOpen(true);
		openParentID = ObjectID{};
	}

	// 검색어가 바뀐 프레임에는 보일 자식이 있는 줄을 펼친다.
	if (expandSearchResults && hasVisibleChild) { ImGui::SetNextItemOpen(true); }

	// 드러낼 선택 객체의 조상이면 펼친다. 부모가 자식보다 먼저 그려지므로 같은 프레임에 선택 객체까지 그려진다.
	const bool isRevealTarget = !revealPath.empty() && revealPath.front() == &gameObject;
	if (!isRevealTarget && std::find(revealPath.begin(), revealPath.end(), &gameObject) != revealPath.end())
	{
		ImGui::SetNextItemOpen(true);
	}

	// 줄 전체 폭을 쓰는 TreeNode 위에 이름 입력 칸을 겹쳐 놓으므로, 뒤에 그린 입력 칸이 마우스를 받게 한다.
	const bool isRenaming = renamingObjectID.IsValid() && renamingObjectID == gameObject.GetObjectID();
	if (isRenaming) { flags |= ImGuiTreeNodeFlags_AllowOverlap; }

	// 눈 버튼은 맨 왼쪽 눈 칸에 TreeNode보다 먼저 그린다. TreeNode와 자리가 겹치지 않으므로 버튼 클릭이 줄 선택이 되지 않는다.
	// 누르면 이 객체 자신의 숨김만 바꾼다. World를 바꾸지 않으므로 didModifyWorld를 세우지 않아 저장 필요 표시와 Undo 기록이 생기지 않는다.
	{
		const float rowX = ImGui::GetCursorPosX();
		const bool isHiddenSelf = visibility.IsHiddenSelf(gameObject);
		ImGui::SetCursorPosX(visibilityColumnX);
		ImGui::PushID(&gameObject);
		ImGui::PushStyleColor(ImGuiCol_Button, ImVec4(0.0f, 0.0f, 0.0f, 0.0f));
		if (ImGui::SmallButton(isHiddenSelf ? EyeSlashIcon : EyeIcon)) { visibility.SetHidden(gameObject, !isHiddenSelf); }
		ImGui::PopStyleColor();
		ImGui::SetItemTooltip(isHiddenSelf ? "에디터 뷰포트에 다시 보이기" : "에디터 뷰포트에서 숨기기 (저장되지 않음)");
		ImGui::PopID();
		ImGui::SameLine();
		ImGui::SetCursorPosX(rowX);
	}

	// 자신이나 조상이 숨겨졌거나 꺼진 줄과 검색에 걸리지 않은 조상 줄은 흐리게 그린다.
	const bool isDimmed = visibility.IsHidden(gameObject) || !gameObject.IsActiveInHierarchy() || (IsSearching() && !searchMatches.contains(&gameObject));
	if (isDimmed) { ImGui::PushStyleColor(ImGuiCol_Text, ImGui::GetStyleColorVec4(ImGuiCol_TextDisabled)); }

	// 이름과 별개로 객체 주소를 ID에 사용해 같은 이름의 객체를 구분한다. 이름을 고치는 줄은 이름 자리에 입력 칸을 그린다.
	const bool isOpen = isRenaming
		? ImGui::TreeNodeEx(&gameObject, flags, "%s", GameObjectIcon)
		: ImGui::TreeNodeEx(&gameObject, flags, "%s %s", GameObjectIcon, gameObject.GetName().c_str());

	if (isDimmed) { ImGui::PopStyleColor(); }

	// 드러낼 선택 객체가 창 밖에 있으면 그 줄이 창 가운데 오도록 스크롤한다.
	if (isRevealTarget && !ImGui::IsItemVisible())
	{
		ImGui::SetScrollHereY(0.5f);
	}

	// Shift면 범위 선택을 순회 뒤로 미룬다. Ctrl이면 선택에 추가하거나 빼고, 아니면 이 객체 하나만 선택한다.
	if (ImGui::IsItemClicked(ImGuiMouseButton_Left))
	{
		const ImGuiIO& io = ImGui::GetIO();
		if (io.KeyShift) { rangeSelectEnd = VisibleRow{ &gameObject, {} }; }
		else
		{
			if (io.KeyCtrl) { selection.ToggleSelection(&gameObject); }
			else { selection.Select(&gameObject); }
			rangeAnchorID = gameObject.GetObjectID();
			rangeAnchorFolderPath.clear();
		}
	}

	// 끌면 객체 ID를 싣고, 다른 노드 위에 놓으면 그 노드의 자식으로 요청한다. 적용은 Draw의 순회가 끝난 뒤에 한다.
	if (ImGui::BeginDragDropSource())
	{
		const ObjectID draggedID = gameObject.GetObjectID();
		ImGui::SetDragDropPayload(GameObjectDragPayloadType, &draggedID, sizeof(draggedID));
		ImGui::TextUnformatted(gameObject.GetName().c_str());
		ImGui::EndDragDropSource();
	}
	if (ImGui::BeginDragDropTarget())
	{
		if (const ImGuiPayload* payload = ImGui::AcceptDragDropPayload(GameObjectDragPayloadType))
		{
			reparentRequest = ReparentRequest{ ReadDraggedObjectID(*payload), gameObject.GetObjectID() };
		}
		ImGui::EndDragDropTarget();
	}

	if (ImGui::BeginPopupContextItem())
	{
		// 삭제 예정으로만 표시한다. 실제 삭제는 호출자가 목록 순회를 마친 뒤 DestroyPendingGameObjects로 한다.
		// 선택된 객체를 우클릭했으면 선택 전체를, 아니면 우클릭한 객체만 지운다.
		if (ImGui::MenuItem("삭제"))
		{
			if (selection.IsSelected(&gameObject))
			{
				// 선택된 폴더도 함께 지우므로 순회가 끝난 뒤 처리한다.
				deleteSelectionRequested = true;
			}
			else if (gameObject.Destroy()) { didModifyWorld = true; }
			else { Log::Write(LogLevel::Warning, "Editor", std::format("Could not delete {}", gameObject.GetName())); }
		}

		// 새 폴더는 객체가 지금 있는 폴더 안에 만든다. 자식은 부모를 따라가므로 비활성으로 두고 이유를 툴팁으로 알린다.
		const bool isRoot = gameObject.GetParent() == nullptr;
		if (ImGui::MenuItem("새 폴더로 이동...", nullptr, false, isRoot))
		{
			folderNamePopup = FolderNamePopup{ FolderNamePopupMode::MoveToNewFolder, gameObject.GetObjectID(), JoinFolderPath(SplitFolderPath(gameObject.GetFolderPath())), {} };
			CopyToBuffer("New Folder", folderNameBuffer);
			openFolderNamePopup = true;
		}
		if (!isRoot) { ImGui::SetItemTooltip("최상위 오브젝트만 폴더에 넣을 수 있습니다. 먼저 오브젝트를 폴더나 빈 공간에 끌어다 놓으세요."); }

		// 만들기는 이름 창만 연다. World를 통째로 바꾸므로 실제 처리는 호출자가 다음 갱신에서 한다.
		// 인스턴스 루트(Variant는 지원하지 않음)나 인스턴스 안쪽은 거절되므로 비활성으로 두고 이유를 툴팁으로 알린다.
		// 바깥 참조는 자손 전체를 살펴야 해서 미리 막지 않으며, 만들 때 거절되고 이유가 로그에 남는다.
		const bool isInstanceRoot = gameObject.GetComponent<PrefabInstanceComponent>() != nullptr;
		const bool isInsideInstance = IsInsidePrefabInstance(gameObject, AssetManager::Get());
		if (ImGui::MenuItem("프리팹 만들기...", nullptr, false, !isInstanceRoot && !isInsideInstance))
		{
			OpenCreatePrefabPopup(gameObject, defaultPrefabFolder);
		}
		if (isInstanceRoot) { ImGui::SetItemTooltip("이미 프리팹 인스턴스입니다. 프리팹 변형은 지원하지 않습니다."); }
		else if (isInsideInstance) { ImGui::SetItemTooltip("프리팹 인스턴스 안에 있습니다. 먼저 프리팹 연결을 해제하세요."); }

		// 풀기는 인스턴스 루트에만 보인다. 다른 인스턴스 안쪽의 루트는 바깥을 먼저 풀어야 하므로 비활성으로 두고 이유를 툴팁으로 알린다.
		// 객체 목록만 순회 중이고 컴포넌트 목록은 순회하지 않으므로 여기서 표시를 떼도 된다. 실패 이유는 UnpackPrefabInstance가 로그로 남긴다.
		if (isInstanceRoot)
		{
			constexpr const char* InsideTooltip = "다른 프리팹 인스턴스 안에 있습니다. 바깥쪽 프리팹 연결부터 해제하세요.";
			const bool canUnpack = !isInsideInstance;
			ImGui::Separator();
			if (ImGui::MenuItem("프리팹 연결 해제", nullptr, false, canUnpack))
			{
				const bool unpacked = UnpackPrefabInstance(gameObject, PrefabUnpackMode::OneLevel, AssetManager::Get());
				if (unpacked) { didModifyWorld = true; }
			}
			if (!canUnpack) { ImGui::SetItemTooltip("%s", InsideTooltip); }
			if (ImGui::MenuItem("프리팹 연결 모두 해제", nullptr, false, canUnpack))
			{
				const bool unpacked = UnpackPrefabInstance(gameObject, PrefabUnpackMode::Completely, AssetManager::Get());
				if (unpacked) { didModifyWorld = true; }
			}
			if (!canUnpack) { ImGui::SetItemTooltip("%s", InsideTooltip); }
		}
		ImGui::EndPopup();
	}

	// 위의 클릭, 드래그, 우클릭 메뉴가 TreeNode에 붙도록 입력 칸은 그 뒤에 그린다.
	if (isRenaming)
	{
		drewRenameRow = true;
		ImGui::SameLine();
		ImGui::SetNextItemWidth(-FLT_MIN);
		if (std::exchange(focusRenameInput, false)) { ImGui::SetKeyboardFocusHere(); }
		ImGui::InputText("##Rename", &renameBuffer, ImGuiInputTextFlags_AutoSelectAll);
		// Enter나 다른 곳 클릭으로 칸을 떠나면 확정한다. Esc는 ImGui가 시작할 때의 이름으로 되돌린 뒤 떠나므로 바뀐 것이 없다.
		// 이름만 바꾸고 목록 구조는 바꾸지 않으므로 순회 중에 바로 적용한다.
		if (ImGui::IsItemDeactivated())
		{
			if (!renameBuffer.empty() && renameBuffer != gameObject.GetName())
			{
				gameObject.SetName(renameBuffer);
				didModifyWorld = true;
			}
			renamingObjectID = ObjectID{};
		}
	}

	if (isOpen)
	{
		for (GameObject* child : gameObject.GetChildren())
		{
			if (IsSearching() && !searchShownObjects.contains(child)) { continue; }
			DrawGameObjectNode(*child, selection, visibility, revealPath);
		}

		ImGui::TreePop();
	}
}
