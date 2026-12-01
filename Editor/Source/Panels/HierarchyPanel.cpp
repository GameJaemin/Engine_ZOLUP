#include "HierarchyPanel.h"

#include "AssetManager.h"
#include "Component/PrefabInstanceComponent.h"
#include "Component/RigidBodyComponent.h"
#include "Component/TransformComponent.h"
#include "Core/Log.h"
#include "Core/Math/Transform.h"
#include "EditorSelection.h"
#include "GameObject.h"
#include "Paths.h"
#include "Prefab/Prefab.h"
#include "World.h"

#include <imgui.h>

#include <algorithm>
#include <cfloat>
#include <cmath>
#include <cstring>
#include <filesystem>
#include <format>
#include <memory>
#include <string_view>
#include <system_error>
#include <utility>
#include <vector>

namespace
{
	constexpr const char* CreatePrefabPopupName = "Create Prefab";
	// 만든 Prefab 파일을 두는 저장소 기준 폴더다.
	constexpr std::string_view PrefabFolder = "Game/Content/Prefabs";
	// Hierarchy 안에서만 주고받는 드래그 데이터 종류다. 데이터는 끈 객체의 ObjectID다.
	constexpr const char* GameObjectDragPayloadType = "EDITOR_GAMEOBJECT";

	// 놓은 데이터에서 객체 ID를 꺼낸다. 크기가 다르면 무효 ID다.
	ObjectID ReadDraggedObjectID(const ImGuiPayload& payload)
	{
		ObjectID id;
		if (payload.DataSize == sizeof(id)) { std::memcpy(&id, payload.Data, sizeof(id)); }
		return id;
	}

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
		if (!Paths::GetAbsolutePath(prefabPath, absolutePath)) { return "Could not resolve the prefab path."; }
		std::error_code existsError;
		if (std::filesystem::exists(absolutePath, existsError)) { return "A prefab with this name already exists."; }
		if (existsError) { return "Could not check whether the prefab file exists."; }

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

	// 폴더 이름 한 칸에 문제가 있으면 창에 보일 이유를, 없으면 nullptr를 돌려준다. nameExists는 같은 위치에 같은 이름 폴더가 있는지다.
	const char* FindFolderNameProblem(std::string_view name, bool nameExists)
	{
		if (name.find_first_not_of(' ') == std::string_view::npos) { return "Name is empty."; }
		if (name.find('/') != std::string_view::npos) { return "Folder names cannot contain /."; }
		// 같은 이름을 허용하면 두 폴더가 말없이 합쳐지고, 되돌리기가 없어 나눌 수 없다.
		if (nameExists) { return "A folder with this name already exists here."; }
		return nullptr;
	}

	// 모드마다 제목은 다르지만 ### 뒤가 같아 ImGui는 같은 창으로 본다.
	constexpr const char* NewFolderPopupTitle = "Move to New Folder###HierarchyFolderName";
	constexpr const char* RenameFolderPopupTitle = "Rename Folder###HierarchyFolderName";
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
	for (const std::unique_ptr<GameObject>& object : world.GetGameObjects())
	{
		if (object->GetParent() != nullptr) { continue; }
		if (object->IsPendingDestroy()) { continue; }

		// 맨 위에서 출발해 경로 한 칸씩 내려간다. 없는 폴더는 이름순 자리에 만든다.
		FolderNode* current = &root;
		for (const std::string_view segment : SplitFolderPath(object->GetFolderPath()))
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
		current->objects.push_back(object.get());
	}
	return root;
}

void HierarchyPanel::DrawFolderNode(const FolderNode& folder, EditorSelection& selection, const std::vector<const GameObject*>& revealPath, const std::string& revealFolderPath)
{
	for (const FolderNode& child : folder.folders)
	{
		// 선택 객체가 이 폴더 안(더 깊은 폴더 포함)에 있으면 펼친다.
		if (!revealFolderPath.empty() && IsSameOrParentFolder(child.path, revealFolderPath))
		{
			ImGui::SetNextItemOpen(true);
		}

		// 처음에는 펼쳐 두어 객체가 접힌 폴더에 숨지 않게 한다. 아이콘이 없어 이름 뒤 /로 폴더임을 표시한다.
		const bool isOpen = ImGui::TreeNodeEx(child.name.c_str(), ImGuiTreeNodeFlags_DefaultOpen | ImGuiTreeNodeFlags_SpanAvailWidth, "%s/", child.name.c_str());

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
			if (ImGui::MenuItem("Rename..."))
			{
				folderNamePopup = FolderNamePopup{ FolderNamePopupMode::Rename, ObjectID{}, folder.path, child.path };
				CopyToBuffer(child.name, folderNameBuffer);
				openFolderNamePopup = true;
			}
			ImGui::EndPopup();
		}

		if (isOpen)
		{
			DrawFolderNode(child, selection, revealPath, revealFolderPath);
			ImGui::TreePop();
		}
	}

	for (GameObject* object : folder.objects)
	{
		DrawGameObjectNode(*object, selection, revealPath);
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
	const char* title = isRename ? RenameFolderPopupTitle : NewFolderPopupTitle;
	if (std::exchange(openFolderNamePopup, false)) { ImGui::OpenPopup(title); }
	if (!ImGui::BeginPopupModal(title, nullptr, ImGuiWindowFlags_AlwaysAutoResize)) { return; }

	if (ImGui::IsWindowAppearing()) { ImGui::SetKeyboardFocusHere(); }
	const bool enterPressed = ImGui::InputText("Name", folderNameBuffer.data(), folderNameBuffer.size(), ImGuiInputTextFlags_EnterReturnsTrue);

	const std::string name = folderNameBuffer.data();
	const std::string newPath = popup.parentPath.empty() ? name : std::format("{}/{}", popup.parentPath, name);

	// 부모 폴더가 그사이 사라졌으면(객체가 모두 빠짐) 같은 이름 폴더도 없다.
	const FolderNode* parent = FindFolder(rootFolder, popup.parentPath);
	const bool nameExists = parent != nullptr && std::any_of(parent->folders.begin(), parent->folders.end(), [&name](const FolderNode& folder) { return folder.name == name; });
	const char* problem = FindFolderNameProblem(name, nameExists);
	ImGui::TextDisabled("%s", problem != nullptr ? problem : newPath.c_str());

	ImGui::BeginDisabled(problem != nullptr);
	if (ImGui::Button(isRename ? "Rename" : "Create") || (enterPressed && problem == nullptr))
	{
		if (isRename) { folderRenameRequest = FolderRenameRequest{ popup.oldPath, newPath }; }
		else { folderMoveRequest = FolderMoveRequest{ popup.objectID, newPath }; }
		folderNamePopup.reset();
		ImGui::CloseCurrentPopup();
	}
	ImGui::EndDisabled();
	ImGui::SameLine();
	if (ImGui::Button("Cancel") || ImGui::IsKeyPressed(ImGuiKey_Escape))
	{
		folderNamePopup.reset();
		ImGui::CloseCurrentPopup();
	}

	ImGui::EndPopup();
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

	for (const std::unique_ptr<GameObject>& object : world.GetGameObjects())
	{
		if (object->GetParent() != nullptr || object->IsPendingDestroy()) { continue; }

		// 표시와 같은 규칙으로 정리한 경로로 비교한다. 예: 옛 경로 Lights, 새 경로 Light이면 Lights/Interior -> Light/Interior
		const std::string current = JoinFolderPath(SplitFolderPath(object->GetFolderPath()));
		if (!IsSameOrParentFolder(request->oldPath, current)) { continue; }

		object->SetFolderPath(request->newPath + current.substr(request->oldPath.size()));
		didModifyWorld = true;
	}
}

std::optional<HierarchyCreatePrefabRequest> HierarchyPanel::TakeCreatePrefabRequest()
{
	return std::exchange(createPrefabRequest, std::nullopt);
}

void HierarchyPanel::Draw(World& world, EditorSelection& selection)
{
	// 창이 접혀 일찍 끝나도 지난 프레임의 결과가 남지 않게 맨 앞에서 비운다.
	didModifyWorld = false;

	if (ImGui::Begin(WindowName))
	{
		if (ImGui::Button("Create Empty"))
		{
			GameObject* object = world.CreateGameObject("Empty Object", Transform{});
			if (object != nullptr)
			{
				didModifyWorld = true;
				selection.Select(object);
			}
		}

		// 선택 번호가 바뀐 뒤 창이 처음 그려질 때만 선택 객체와 조상들을 모은다. 맨 앞이 선택 객체다.
		// 가려진 탭은 여기까지 오지 않으므로 다음에 보일 때 드러난다.
		std::vector<const GameObject*> revealPath;
		if (selection.GetSelectionVersion() != revealedSelectionVersion)
		{
			for (const GameObject* object = selection.GetSelectedGameObject(); object != nullptr; object = object->GetParent())
			{
				revealPath.push_back(object);
			}
		}

		// 루트 객체를 폴더별로 먼저 모은 뒤 그린다. 등록 순서대로 바로 그리면 같은 폴더의 객체가 흩어지기 때문이다.
		const FolderNode rootFolder = BuildFolderTree(world);

		// revealPath의 마지막은 선택 객체의 루트 조상이다. 폴더는 루트에만 있으므로 그 경로로 펼칠 폴더를 정한다.
		std::string revealFolderPath;
		if (!revealPath.empty()) { revealFolderPath = JoinFolderPath(SplitFolderPath(revealPath.back()->GetFolderPath())); }

		DrawFolderNode(rootFolder, selection, revealPath, revealFolderPath);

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

		DrawCreatePrefabPopup();
		DrawFolderNamePopup(rootFolder);
		ApplyReparentRequest(world);
		ApplyFolderMoveRequest(world);
		ApplyFolderRenameRequest(world);
	}

	ImGui::End();
}

void HierarchyPanel::DrawCreatePrefabPopup()
{
	if (std::exchange(openCreatePrefabPopup, false)) { ImGui::OpenPopup(CreatePrefabPopupName); }
	if (!ImGui::BeginPopupModal(CreatePrefabPopupName, nullptr, ImGuiWindowFlags_AlwaysAutoResize)) { return; }

	if (ImGui::IsWindowAppearing()) { ImGui::SetKeyboardFocusHere(); }
	const bool enterPressed = ImGui::InputText("Name", prefabNameBuffer.data(), prefabNameBuffer.size(), ImGuiInputTextFlags_EnterReturnsTrue);

	const std::string name = prefabNameBuffer.data();
	const std::string prefabPath = std::format("{}/{}.prefab.json", PrefabFolder, name);
	// 이름이 비었거나 쓸 수 없는 글자가 있거나 파일이 이미 있으면 이유를 보여 주고 Create를 막는다. 세션도 같은 파일 검사를 한다.
	const char* problem = FindPrefabNameProblem(name, prefabPath);
	ImGui::TextDisabled("%s", problem != nullptr ? problem : prefabPath.c_str());

	ImGui::BeginDisabled(problem != nullptr);
	if (ImGui::Button("Create") || (enterPressed && problem == nullptr))
	{
		createPrefabRequest = HierarchyCreatePrefabRequest{ createPrefabRootID, prefabPath };
		ImGui::CloseCurrentPopup();
	}
	ImGui::EndDisabled();
	ImGui::SameLine();
	if (ImGui::Button("Cancel") || ImGui::IsKeyPressed(ImGuiKey_Escape)) { ImGui::CloseCurrentPopup(); }

	ImGui::EndPopup();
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

void HierarchyPanel::DrawGameObjectNode(GameObject& gameObject, EditorSelection& selection, const std::vector<const GameObject*>& revealPath)
{
	if (gameObject.IsPendingDestroy()) { return; }

	bool hasVisibleChild = false;
	for (GameObject* child : gameObject.GetChildren())
	{
		if (child->IsPendingDestroy()) { continue; }

		hasVisibleChild = true;
		break;
	}

	ImGuiTreeNodeFlags flags = ImGuiTreeNodeFlags_OpenOnArrow | ImGuiTreeNodeFlags_SpanAvailWidth;

	if (!hasVisibleChild)
	{
		flags |= ImGuiTreeNodeFlags_Leaf;
	}

	if (selection.GetSelectedGameObject() == &gameObject)
	{
		flags |= ImGuiTreeNodeFlags_Selected;
	}

	// 직전 프레임에 자식을 놓은 부모면 펼쳐서 옮긴 객체가 보이게 한다.
	if (openParentID.IsValid() && openParentID == gameObject.GetObjectID())
	{
		ImGui::SetNextItemOpen(true);
		openParentID = ObjectID{};
	}

	// 드러낼 선택 객체의 조상이면 펼친다. 부모가 자식보다 먼저 그려지므로 같은 프레임에 선택 객체까지 그려진다.
	const bool isRevealTarget = !revealPath.empty() && revealPath.front() == &gameObject;
	if (!isRevealTarget && std::find(revealPath.begin(), revealPath.end(), &gameObject) != revealPath.end())
	{
		ImGui::SetNextItemOpen(true);
	}

	// 이름과 별개로 객체 주소를 ID에 사용해 같은 이름의 객체를 구분한다.
	const bool isOpen = ImGui::TreeNodeEx(&gameObject, flags, "%s", gameObject.GetName().c_str());

	// 드러낼 선택 객체가 창 밖에 있으면 그 줄이 창 가운데 오도록 스크롤한다.
	if (isRevealTarget && !ImGui::IsItemVisible())
	{
		ImGui::SetScrollHereY(0.5f);
	}

	if (ImGui::IsItemClicked(ImGuiMouseButton_Left))
	{
		selection.Select(&gameObject);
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
		if (ImGui::MenuItem("Delete"))
		{
			const bool destroyed = gameObject.Destroy();
			if (destroyed) { didModifyWorld = true; }
			else { Log::Write(LogLevel::Warning, "Editor", std::format("Could not delete {}", gameObject.GetName())); }
		}

		// 새 폴더는 객체가 지금 있는 폴더 안에 만든다. 자식은 부모를 따라가므로 비활성으로 두고 이유를 툴팁으로 알린다.
		const bool isRoot = gameObject.GetParent() == nullptr;
		if (ImGui::MenuItem("Move to New Folder...", nullptr, false, isRoot))
		{
			folderNamePopup = FolderNamePopup{ FolderNamePopupMode::MoveToNewFolder, gameObject.GetObjectID(), JoinFolderPath(SplitFolderPath(gameObject.GetFolderPath())), {} };
			CopyToBuffer("New Folder", folderNameBuffer);
			openFolderNamePopup = true;
		}
		if (!isRoot) { ImGui::SetItemTooltip("Only root objects can be in folders. Drag it onto a folder or empty space first."); }

		// 만들기는 이름 창만 연다. World를 통째로 바꾸므로 실제 처리는 호출자가 다음 갱신에서 한다.
		// 인스턴스 루트(Variant는 지원하지 않음)나 인스턴스 안쪽은 거절되므로 비활성으로 두고 이유를 툴팁으로 알린다.
		// 바깥 참조는 자손 전체를 살펴야 해서 미리 막지 않으며, 만들 때 거절되고 이유가 로그에 남는다.
		const bool isInstanceRoot = gameObject.GetComponent<PrefabInstanceComponent>() != nullptr;
		const bool isInsideInstance = IsInsidePrefabInstance(gameObject, AssetManager::Get());
		if (ImGui::MenuItem("Create Prefab...", nullptr, false, !isInstanceRoot && !isInsideInstance))
		{
			createPrefabRootID = gameObject.GetObjectID();
			CopyToBuffer(gameObject.GetName(), prefabNameBuffer);
			openCreatePrefabPopup = true;
		}
		if (isInstanceRoot) { ImGui::SetItemTooltip("Already a prefab instance. Prefab variants are not supported."); }
		else if (isInsideInstance) { ImGui::SetItemTooltip("Inside a prefab instance. Unpack it first."); }

		// 풀기는 인스턴스 루트에만 보인다. 다른 인스턴스 안쪽의 루트는 바깥을 먼저 풀어야 하므로 비활성으로 두고 이유를 툴팁으로 알린다.
		// 객체 목록만 순회 중이고 컴포넌트 목록은 순회하지 않으므로 여기서 표시를 떼도 된다. 실패 이유는 UnpackPrefabInstance가 로그로 남긴다.
		if (isInstanceRoot)
		{
			constexpr const char* InsideTooltip = "Inside another prefab instance. Unpack the outer instance first.";
			const bool canUnpack = !isInsideInstance;
			ImGui::Separator();
			if (ImGui::MenuItem("Unpack Prefab", nullptr, false, canUnpack))
			{
				const bool unpacked = UnpackPrefabInstance(gameObject, PrefabUnpackMode::OneLevel, AssetManager::Get());
				if (unpacked) { didModifyWorld = true; }
			}
			if (!canUnpack) { ImGui::SetItemTooltip("%s", InsideTooltip); }
			if (ImGui::MenuItem("Unpack Prefab Completely", nullptr, false, canUnpack))
			{
				const bool unpacked = UnpackPrefabInstance(gameObject, PrefabUnpackMode::Completely, AssetManager::Get());
				if (unpacked) { didModifyWorld = true; }
			}
			if (!canUnpack) { ImGui::SetItemTooltip("%s", InsideTooltip); }
		}
		ImGui::EndPopup();
	}

	if (isOpen)
	{
		for (GameObject* child : gameObject.GetChildren())
		{
			DrawGameObjectNode(*child, selection, revealPath);
		}

		ImGui::TreePop();
	}
}
