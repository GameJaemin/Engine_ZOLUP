#pragma once

#include "EditorAssetPicker.h"
#include "Reflection/FieldValue.h"
#include "Reflection/TypeRegistry.h"

#include <imgui.h>
#include <imgui_stdlib.h>

#include <algorithm>
#include <cfloat>
#include <optional>
#include <string>
#include <string_view>
#include <type_traits>
#include <variant>
#include <vector>

class Component;

// 등록부 필드를 이름과 값 칸으로 그리는 에디터 공용 함수다. Inspector(컴포넌트)와 위젯 디자이너(위젯, 슬롯)가 같이 쓴다.

namespace FieldEditorInternal
{
	// if constexpr 마지막 분기에서 처리하지 않은 타입을 빌드 오류로 만들기 위한 항상 거짓인 값이다.
	template <typename>
	inline constexpr bool AlwaysFalse = false;
}

/** camelCase 속성 이름을 화면 표시용으로 바꾼다. 첫 글자를 대문자로 하고 대문자 앞에 공백을 넣는다. 예: verticalFovDegrees -> Vertical Fov Degrees */
std::string MakeFieldDisplayName(std::string_view fieldName);

/**
 * edited가 가리키는 객체 이름을 보여 주고, 그 칸에 Hierarchy 객체를 놓으면 그 객체를 가리키게 바꾸고 true를 반환한다.
 * 여러 개를 끌면 첫 객체만 쓴다. 가리킬 수 있는 객체인지는 필드의 setter가 판단한다.
 */
bool PickComponentReference(const Component* owner, ComponentReference& edited);

/**
 * 값 하나를 종류에 맞는 입력 칸으로 그리고 바뀌면 true를 반환한다. 칸 폭은 부르는 쪽이 정한다. 목록은 다루지 않는다.
 * owner는 ComponentReference 이름 표시에만 쓰며, 컴포넌트가 아닌 대상(위젯, 슬롯)은 nullptr을 넘긴다.
 */
template <typename Value>
bool EditValue(const FieldDisplay& display, const Component* owner, Value& edited)
{
	// 직접 입력한 값도 범위로 맞춘다. AlwaysClamp는 범위가 0~0인 칸도 0에 묶으므로(ClampZeroRange 포함) 쓰지 않는다.
	constexpr ImGuiSliderFlags dragFlags = ImGuiSliderFlags_ClampOnInput;

	if constexpr (std::is_same_v<Value, bool>)
	{
		return ImGui::Checkbox("##Value", &edited);
	}
	else if constexpr (std::is_same_v<Value, int>)
	{
		if (display.enumNames.empty())
		{
			return ImGui::InputInt("##Value", &edited);
		}

		// 값이 이름 목록 밖이면 숫자 그대로 보여 준다.
		bool changed = false;
		const int nameCount = static_cast<int>(display.enumNames.size());
		const std::string preview = (edited >= 0 && edited < nameCount) ? display.enumNames[edited] : std::to_string(edited);
		if (ImGui::BeginCombo("##Value", preview.c_str()))
		{
			for (int index = 0; index < nameCount; ++index)
			{
				const bool isSelected = index == edited;
				if (ImGui::Selectable(display.enumNames[index].c_str(), isSelected))
				{
					edited = index;
					changed = true;
				}
				if (isSelected) { ImGui::SetItemDefaultFocus(); }
			}
			ImGui::EndCombo();
		}
		return changed;
	}
	else if constexpr (std::is_same_v<Value, float>)
	{
		return ImGui::DragFloat("##Value", &edited, display.dragSpeed, display.minValue, display.maxValue, "%.3f", dragFlags);
	}
	else if constexpr (std::is_same_v<Value, Vector2>)
	{
		float values[2] = { edited.x, edited.y };
		const bool changed = ImGui::DragFloat2("##Value", values, display.dragSpeed, display.minValue, display.maxValue, "%.3f", dragFlags);
		edited = Vector2{ values[0], values[1] };
		return changed;
	}
	else if constexpr (std::is_same_v<Value, Vector3>)
	{
		float values[3] = { edited.x, edited.y, edited.z };
		const bool changed = display.isColor
			? ImGui::ColorEdit3("##Value", values, ImGuiColorEditFlags_Float | ImGuiColorEditFlags_HDR)
			: ImGui::DragFloat3("##Value", values, display.dragSpeed, display.minValue, display.maxValue, "%.3f", dragFlags);
		edited = Vector3{ values[0], values[1], values[2] };
		return changed;
	}
	else if constexpr (std::is_same_v<Value, EulerAngles>)
	{
		float values[3] = { edited.pitch, edited.yaw, edited.roll };
		const bool changed = ImGui::DragFloat3("##Value", values, display.dragSpeed, display.minValue, display.maxValue, "%.3f", dragFlags);
		edited = EulerAngles{ values[0], values[1], values[2] };
		return changed;
	}
	else if constexpr (std::is_same_v<Value, Quaternion>)
	{
		// 쿼터니언은 저장용 숨김 속성으로 쓰고 편집은 오일러 각 속성으로 한다. 숨기지 않았을 때를 위해 값만 읽기 전용으로 보여 준다.
		ImGui::TextDisabled("%.4f, %.4f, %.4f, %.4f", edited.x, edited.y, edited.z, edited.w);
		return false;
	}
	else if constexpr (std::is_same_v<Value, Transform>)
	{
		// Transform 하나짜리 속성은 아직 없다. 생기면 위치, 회전, 크기 편집 칸으로 바꾼다.
		ImGui::TextDisabled("position %.1f, %.1f, %.1f", edited.position.x, edited.position.y, edited.position.z);
		return false;
	}
	else if constexpr (std::is_same_v<Value, Margin>)
	{
		// 칸 순서는 left, top, right, bottom이다. 각 값의 뜻은 등록할 때 표시 이름에 적는다.
		float values[4] = { edited.left, edited.top, edited.right, edited.bottom };
		const bool changed = ImGui::DragFloat4("##Value", values, display.dragSpeed, display.minValue, display.maxValue, "%.3f", dragFlags);
		edited = Margin{ values[0], values[1], values[2], values[3] };
		return changed;
	}
	else if constexpr (std::is_same_v<Value, AssetReference>)
	{
		return PickAsset(edited);
	}
	else if constexpr (std::is_same_v<Value, ComponentReference>)
	{
		return PickComponentReference(owner, edited);
	}
	else if constexpr (std::is_same_v<Value, std::string>)
	{
		// 경로를 반쯤 입력한 값이 setter로 가지 않게 Enter를 눌렀을 때만 적용한다.
		return ImGui::InputText("##Value", &edited, ImGuiInputTextFlags_EnterReturnsTrue);
	}
	else { static_assert(FieldEditorInternal::AlwaysFalse<Value>, "Unhandled FieldScalar type."); }
}

/**
 * 목록이면 접어서 개수를 보여 주고 펼치면 원소마다, 아니면 값 하나를 값 열의 남은 폭으로 그린다. 바뀌면 true를 반환한다.
 * 목록은 display.canResize이고 elementPrototype이 있으면 원소 추가와 삭제 버튼도 그린다.
 */
bool EditFieldValue(const FieldDisplay& display, const std::optional<FieldScalar>& elementPrototype, const Component* owner, FieldValue& value);

/**
 * field의 현재 값을 그리고, 바뀌면 set으로 쓴다. setter가 거부하면 다음 프레임에 원래 값이 보인다.
 * 바뀐 값을 set이 받아들여 object에 썼으면 true를 반환한다.
 */
template <typename Base>
bool EditField(const FieldInfo<Base>& field, Base& object, const Component* owner)
{
	const std::optional<FieldValue> value = field.get(object);
	if (!value.has_value())
	{
		// 다른 World나 등록되지 않은 객체의 컴포넌트를 가리키는 참조다. 빈 참조(None)와 구분해 보여 주고 편집하지 않는다.
		ImGui::TextDisabled("Invalid");
		return false;
	}

	FieldValue edited = *value;
	if (!EditFieldValue(field.display, field.elementPrototype, owner, edited)) { return false; }
	// setter가 거부하면 값이 그대로이므로 썼다고 보지 않는다.
	return field.set(object, edited);
}

/**
 * field의 display.visibleWhen이 없거나, 조건 속성의 지금 값이 values 중 하나면 true를 반환한다.
 * 조건 속성은 fields 안에서 이름으로 찾으며, 찾지 못하거나 읽지 못하면 숨기지 않는다.
 */
template <typename Base>
bool IsFieldConditionMet(const std::vector<const FieldInfo<Base>*>& fields, const Base& object, const FieldInfo<Base>& field)
{
	if (!field.display.visibleWhen.has_value()) { return true; }

	const FieldCondition& condition = *field.display.visibleWhen;
	const auto found = std::ranges::find_if(fields, [&condition](const FieldInfo<Base>* candidate) { return candidate->name == condition.field; });
	const std::optional<FieldValue> value = found != fields.end() ? (*found)->get(object) : std::nullopt;
	if (!value.has_value()) { return true; }

	int current = 0;
	if (const int* number = std::get_if<int>(&*value)) { current = *number; }
	else if (const bool* flag = std::get_if<bool>(&*value)) { current = *flag ? 1 : 0; }
	else { return true; }
	return std::ranges::find(condition.values, current) != condition.values.end();
}

namespace FieldEditorInternal
{
	/**
	 * fields 중 display.category가 category와 같은 것을 이름과 값의 2열 표로 그린다. 해당하는 속성이 없으면 표를 열지 않는다.
	 * ReadOnly는 흐리게 그리고 입력을 막으며, 바꾼 값을 set이 받아들이면 onFieldSet(field)를 부른다. 표를 닫기 전에 drawExtraRows(category)를 부른다.
	 */
	template <typename Base, typename OnFieldSet, typename DrawExtraRows>
	void DrawFieldRows(const char* tableID, const std::vector<const FieldInfo<Base>*>& fields, std::string_view category, Base& object, const Component* owner, OnFieldSet& onFieldSet, DrawExtraRows& drawExtraRows)
	{
		const auto isInCategory = [category](const FieldInfo<Base>* field) { return field->display.category == category; };
		if (std::ranges::none_of(fields, isInCategory)) { return; }

		// 표가 보이지 않아 그릴 필요가 없으면 false이며, 이때는 EndTable을 부르지 않는다.
		if (!ImGui::BeginTable(tableID, 2, ImGuiTableFlags_SizingStretchProp)) { return; }

		ImGui::TableSetupColumn("Name", ImGuiTableColumnFlags_WidthStretch, 0.4f);
		ImGui::TableSetupColumn("Value", ImGuiTableColumnFlags_WidthStretch, 0.6f);

		for (const FieldInfo<Base>* field : fields)
		{
			if (!isInCategory(field)) { continue; }

			// 행마다 입력 칸의 ID가 섞이지 않게 속성 이름으로 구분한다.
			ImGui::PushID(field->name.c_str());
			ImGui::TableNextRow();
			ImGui::TableSetColumnIndex(0);
			const std::string displayName = field->display.displayName.empty() ? MakeFieldDisplayName(field->name) : field->display.displayName;
			ImGui::TextUnformatted(displayName.c_str());
			ImGui::TableSetColumnIndex(1);

			const bool readOnly = field->display.visibility == FieldVisibility::ReadOnly;
			if (readOnly) { ImGui::BeginDisabled(); }
			const bool written = EditField(*field, object, owner);
			if (readOnly) { ImGui::EndDisabled(); }
			if (written) { onFieldSet(*field); }

			ImGui::PopID();
		}

		drawExtraRows(category);
		ImGui::EndTable();
	}
}

/**
 * fields 중 Hidden이 아니고 visibleWhen을 만족하는 속성을 이름과 값의 2열 표로 그린다. ReadOnly는 흐리게 그리고 입력을 막는다.
 * fields는 그리는 순서이며 조건 속성도 들어 있어야 한다(숨김 속성 포함). 묶음 없는 속성을 먼저 그리고, 묶음은 처음 나온 순서대로 접을 수 있는 제목 아래에 그린다.
 * 바꾼 값을 set이 받아들이면 onFieldSet(field)를 부른다. drawExtraRows(category)는 속성이 하나 이상 그려진 묶음의 표 끝에서 불러,
 * 속성 값으로 나타낼 수 없는 행을 같은 표에 더하게 한다. tableID는 같은 창 안의 다른 표와 겹치지 않아야 한다.
 */
template <typename Base, typename OnFieldSet, typename DrawExtraRows>
void EditFieldList(const char* tableID, const std::vector<const FieldInfo<Base>*>& fields, Base& object, const Component* owner, OnFieldSet&& onFieldSet, DrawExtraRows&& drawExtraRows)
{
	// 조건은 이번 프레임을 그리기 전의 값으로 판단한다.
	std::vector<const FieldInfo<Base>*> visibleFields;
	for (const FieldInfo<Base>* field : fields)
	{
		if (field->display.visibility == FieldVisibility::Hidden || !IsFieldConditionMet(fields, object, *field)) { continue; }
		visibleFields.push_back(field);
	}

	FieldEditorInternal::DrawFieldRows(tableID, visibleFields, std::string_view(), object, owner, onFieldSet, drawExtraRows);

	std::vector<std::string_view> categories;
	for (const FieldInfo<Base>* field : visibleFields)
	{
		const std::string& category = field->display.category;
		if (!category.empty() && std::ranges::find(categories, category) == categories.end()) { categories.push_back(category); }
	}
	for (const std::string_view category : categories)
	{
		const std::string label(category);
		// 같은 tableID를 묶음마다 다시 써도 표가 섞이지 않게 묶음 이름으로 구분한다.
		ImGui::PushID(label.c_str());
		if (ImGui::TreeNodeEx(label.c_str(), ImGuiTreeNodeFlags_DefaultOpen | ImGuiTreeNodeFlags_SpanAvailWidth))
		{
			FieldEditorInternal::DrawFieldRows(tableID, visibleFields, category, object, owner, onFieldSet, drawExtraRows);
			ImGui::TreePop();
		}
		ImGui::PopID();
	}
}

/**
 * typeInfo의 속성(부모 속성 포함)을 부모부터 등록 순서대로 EditFieldList로 그린다. 더 그릴 행은 없다.
 * 바꾼 값을 set이 받아들이면 onFieldSet(field)를 부른다. tableID는 같은 창 안의 다른 표와 겹치지 않아야 한다.
 */
template <typename Base, typename OnFieldSet>
void EditFieldTable(const char* tableID, const TypeInfo<Base>& typeInfo, Base& object, const Component* owner, OnFieldSet&& onFieldSet)
{
	// 조건 속성이 숨김일 수 있으므로 숨김 속성도 모은다. 숨김은 EditFieldList가 거른다.
	std::vector<const FieldInfo<Base>*> fields;
	TypeRegistry<Base>::ForEachField(typeInfo, [&fields](const FieldInfo<Base>& field) { fields.push_back(&field); });
	EditFieldList(tableID, fields, object, owner, onFieldSet, [](std::string_view) {});
}
