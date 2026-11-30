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
}

std::optional<HierarchyCreatePrefabRequest> HierarchyPanel::TakeCreatePrefabRequest()
{
	return std::exchange(createPrefabRequest, std::nullopt);
}

void HierarchyPanel::Draw(World& world, EditorSelection& selection)
{
	if (ImGui::Begin(WindowName))
	{
		if (ImGui::Button("Create Empty"))
		{
			GameObject* object = world.CreateGameObject("Empty Object", Transform{});
			if (object != nullptr)
			{
				selection.Select(object);
			}
		}

		for (const std::unique_ptr<GameObject>& object : world.GetGameObjects())
		{
			if (object->GetParent() != nullptr) { continue; }
			if (object->IsPendingDestroy()) { continue; }

			DrawGameObjectNode(*object, selection);
		}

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
		ApplyReparentRequest(world);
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
	if (newParent != nullptr) { openParentID = newParent->GetObjectID(); }
}

void HierarchyPanel::DrawGameObjectNode(GameObject& gameObject, EditorSelection& selection)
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

	// 이름과 별개로 객체 주소를 ID에 사용해 같은 이름의 객체를 구분한다.
	const bool isOpen = ImGui::TreeNodeEx(&gameObject, flags, "%s", gameObject.GetName().c_str());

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
		if (ImGui::MenuItem("Delete") && !gameObject.Destroy())
		{
			Log::Write(LogLevel::Warning, "Editor", std::format("Could not delete {}", gameObject.GetName()));
		}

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
				UnpackPrefabInstance(gameObject, PrefabUnpackMode::OneLevel, AssetManager::Get());
			}
			if (!canUnpack) { ImGui::SetItemTooltip("%s", InsideTooltip); }
			if (ImGui::MenuItem("Unpack Prefab Completely", nullptr, false, canUnpack))
			{
				UnpackPrefabInstance(gameObject, PrefabUnpackMode::Completely, AssetManager::Get());
			}
			if (!canUnpack) { ImGui::SetItemTooltip("%s", InsideTooltip); }
		}
		ImGui::EndPopup();
	}

	if (isOpen)
	{
		for (GameObject* child : gameObject.GetChildren())
		{
			DrawGameObjectNode(*child, selection);
		}

		ImGui::TreePop();
	}
}
