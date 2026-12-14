#include "FieldEditor.h"

#include "Component/Component.h"
#include "EditorAssetDragDrop.h"
#include "GameObject.h"
#include "World.h"

#include <imgui_stdlib.h>

#include <cctype>
#include <cstddef>
#include <variant>

namespace
{
	/** 목록을 접어서 개수를 보여 주고, 펼치면 원소마다 입력 칸을 그린다. 바뀌면 true를 반환한다. */
	bool EditFieldList(const FieldDisplay& display, const std::optional<FieldScalar>& elementPrototype, const Component* owner, FieldList& list)
	{
		if (!ImGui::TreeNode("##List", "%zu elements", list.elements.size())) { return false; }

		const bool canResize = display.canResize && elementPrototype.has_value();
		bool changed = false;
		std::optional<std::size_t> removeIndex;

		for (std::size_t index = 0; index < list.elements.size(); ++index)
		{
			ImGui::PushID(static_cast<int>(index));
			ImGui::Text("[%zu]", index);
			ImGui::SameLine();

			// 삭제 버튼이 있으면 그 자리를 남긴다.
			ImGui::SetNextItemWidth(canResize ? -ImGui::GetFrameHeightWithSpacing() : -FLT_MIN);
			changed |= std::visit([&display, owner](auto& element) { return EditValue(display, owner, element); }, list.elements[index]);

			if (canResize)
			{
				ImGui::SameLine();
				if (ImGui::SmallButton("-")) { removeIndex = index; }
			}
			ImGui::PopID();
		}

		// 반복 중에 지우면 다음 원소를 건너뛰므로 반복이 끝난 뒤 지운다.
		if (removeIndex.has_value())
		{
			list.elements.erase(list.elements.begin() + static_cast<std::ptrdiff_t>(*removeIndex));
			changed = true;
		}
		if (canResize && ImGui::SmallButton("+"))
		{
			list.elements.push_back(*elementPrototype);
			changed = true;
		}

		ImGui::TreePop();
		return changed;
	}
}

std::string MakeFieldDisplayName(std::string_view fieldName)
{
	std::string displayName;
	displayName.reserve(fieldName.size() + 4);

	for (std::size_t index = 0; index < fieldName.size(); ++index)
	{
		const char character = fieldName[index];
		if (index == 0)
		{
			displayName.push_back(static_cast<char>(std::toupper(static_cast<unsigned char>(character))));
			continue;
		}
		if (std::isupper(static_cast<unsigned char>(character))) { displayName.push_back(' '); }
		displayName.push_back(character);
	}
	return displayName;
}

bool PickComponentReference(const Component* owner, ComponentReference& edited)
{
	const GameObject* ownerObject = owner != nullptr ? owner->GetGameObject() : nullptr;
	const GameObject* target = (ownerObject != nullptr && edited.objectID.IsValid()) ? ownerObject->GetWorld().FindGameObject(edited.objectID) : nullptr;
	ImGui::TextDisabled("%s", target != nullptr ? target->GetName().c_str() : "None");

	// 이름 글자는 ID가 없는 항목이지만 ImGui가 그 영역으로 놓을 자리 ID를 만든다.
	if (!ImGui::BeginDragDropTarget()) { return false; }

	bool dropped = false;
	if (const ImGuiPayload* payload = ImGui::AcceptDragDropPayload(GameObjectDragPayloadType))
	{
		const std::vector<ObjectID> droppedIDs = ReadDraggedObjectIDs(*payload);
		if (!droppedIDs.empty())
		{
			// 맞는 타입의 컴포넌트가 없는 객체면 setter가 거부해 원래 값이 남는다.
			edited.objectID = droppedIDs.front();
			dropped = true;
		}
	}
	ImGui::EndDragDropTarget();
	return dropped;
}

bool EditFieldValue(const FieldDisplay& display, const std::optional<FieldScalar>& elementPrototype, const Component* owner, FieldValue& value)
{
	return std::visit([&display, &elementPrototype, owner](auto& current)
	{
		using Value = std::decay_t<decltype(current)>;
		if constexpr (std::is_same_v<Value, FieldList>)
		{
			return EditFieldList(display, elementPrototype, owner, current);
		}
		else
		{
			// 입력 칸을 값 열의 남은 폭만큼 넓힌다. 체크박스는 폭의 영향을 받지 않는다.
			ImGui::SetNextItemWidth(-FLT_MIN);
			return EditValue(display, owner, current);
		}
	}, value);
}
