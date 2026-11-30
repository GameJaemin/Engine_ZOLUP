#include "HierarchyPanel.h"

#include "AssetManager.h"
#include "Component/PrefabInstanceComponent.h"
#include "Core/Log.h"
#include "Core/Math/Transform.h"
#include "EditorSelection.h"
#include "GameObject.h"
#include "Paths.h"
#include "Prefab/Prefab.h"
#include "World.h"

#include <imgui.h>

#include <algorithm>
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

	// 이름에 문제가 있으면 창에 보일 이유를, 없으면 nullptr를 돌려준다.
	const char* FindPrefabNameProblem(std::string_view name, const std::string& prefabPath)
	{
		if (name.empty()) { return "Enter a name."; }

		// '/'와 '\\'를 막아 다른 폴더에 쓰는 일도 막는다. 제어 문자도 Windows 파일 이름에 쓸 수 없다.
		constexpr std::string_view InvalidCharacters = "<>:\"/\\|?*";
		for (const char character : name)
		{
			if (static_cast<unsigned char>(character) < 0x20 || InvalidCharacters.find(character) != std::string_view::npos)
			{
				return "Names cannot contain < > : \" / \\ | ? * or control characters.";
			}
		}

		// Windows는 앞뒤 공백이나 끝의 점을 조용히 다르게 저장하므로 막는다.
		if (name.front() == ' ' || name.back() == ' ' || name.back() == '.')
		{
			return "Names cannot start or end with a space or end with a period.";
		}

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

		DrawCreatePrefabPopup();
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

	// 이름과 별개로 객체 주소를 ID에 사용해 같은 이름의 객체를 구분한다.
	const bool isOpen = ImGui::TreeNodeEx(&gameObject, flags, "%s", gameObject.GetName().c_str());

	if (ImGui::IsItemClicked(ImGuiMouseButton_Left))
	{
		selection.Select(&gameObject);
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
