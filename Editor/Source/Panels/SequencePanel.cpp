#include "SequencePanel.h"

#include "Animation/AnimationClip.h"
#include "Animation/Sequence.h"
#include "AssetManager.h"
#include "Component/AnimationComponent.h"
#include "Component/CameraComponent.h"
#include "Component/ComponentFloatField.h"
#include "Component/SequencePlayerComponent.h"
#include "Component/TransformComponent.h"
#include "Core/Log.h"
#include "EditorAssetDragDrop.h"
#include "EditorSelection.h"
#include "FieldEditor.h"
#include "GameObject.h"
#include "Paths.h"
#include "World.h"

#include <imgui.h>

#include <algorithm>
#include <cstddef>
#include <cstdint>
#include <format>
#include <memory>
#include <optional>
#include <string>
#include <string_view>
#include <unordered_map>
#include <utility>
#include <vector>

namespace
{
	/** parts를 separator로 이어 한 문자열로 만든다. */
	std::string JoinTexts(const std::vector<std::string>& parts, std::string_view separator)
	{
		std::string result;
		for (const std::string& part : parts)
		{
			if (!result.empty()) { result += separator; }
			result += part;
		}
		return result;
	}

	// LoadEditorFont가 합친 Font Awesome 7 Free Solid의 글자를 UTF-8로 적은 것이다.
	constexpr const char* BoundIcon = "\xEF\x80\x8C";   // U+F00C check
	constexpr const char* ProblemIcon = "\xEF\x81\xB1"; // U+F071 triangle-exclamation
	constexpr const char* EmptyIcon = "\xEF\x84\x91";   // U+F111 circle
	constexpr ImVec4 BoundColor{ 0.40f, 0.80f, 0.40f, 1.0f };
	constexpr ImVec4 ProblemColor{ 1.0f, 0.75f, 0.25f, 1.0f };
	constexpr ImVec4 ErrorTextColor{ 1.0f, 0.4f, 0.4f, 1.0f };

	/** 트랙 한 줄에 보여 줄 값이다. 시각은 시퀀스 시작 기준 초다. */
	struct TrackRow
	{
		std::string label;
		float start = 0.0f;
		float end = 0.0f;
		// 연결 객체가 이 트랙을 받을 수 없는 이유다. 연결이 없거나 문제가 없으면 비어 있다.
		std::string problem;
	};

	/** start와 end가 같으면 "0.00초", 다르면 "0.00 ~ 7.77초"로 적는다. */
	std::string FormatTimeRange(float start, float end)
	{
		if (start == end) { return std::format("{:.2f}초", start); }
		return std::format("{:.2f} ~ {:.2f}초", start, end);
	}

	/**
	 * binding의 트랙을 Transform, 실수 필드, Active, 애니메이션 구간, 카메라 컷 순서로 한 줄씩 만든다.
	 * target이 있으면 그 객체가 각 트랙을 받을 수 없는 이유도 채운다.
	 */
	std::vector<TrackRow> MakeTrackRows(const SequenceBinding& binding, const std::vector<SequenceCameraCut>& cameraCuts, GameObject* target)
	{
		std::vector<TrackRow> rows;
		if (binding.transform.has_value())
		{
			const std::vector<float>& times = binding.transform->times;
			TrackRow& row = rows.emplace_back(TrackRow{ "Transform (위치, 회전, 크기)", times.front(), times.back() });
			// 절대 키는 부모 기준 값이라 부모가 있으면 시퀀스와 다른 자리로 간다. 상대 키는 객체의 처음 값에 더하므로 부모가 있어도 된다.
			if (binding.transformBlend == SequenceTransformBlend::Absolute && target != nullptr && target->GetParent() != nullptr) { row.problem = "부모가 있음(키는 부모 기준)"; }
		}
		for (const SequenceFloatTrack& track : binding.floats)
		{
			TrackRow& row = rows.emplace_back(TrackRow{ {}, track.curve.keys.front().x, track.curve.keys.back().x });
			ComponentFloatField field;
			if (FindComponentFloatField(track.targetComponent, track.targetField, field) != ComponentFloatFieldError::None)
			{
				row.label = track.targetComponent + "." + track.targetField;
				if (target != nullptr) { row.problem = "등록 안 된 필드"; }
				continue;
			}
			// Inspector와 같은 이름으로 보여 준다.
			const std::string& displayName = field.field->display.displayName;
			row.label = track.targetComponent + " > " + (displayName.empty() ? MakeFieldDisplayName(field.field->name) : displayName);
			if (target != nullptr && FindComponentOfType(*target, *field.type, nullptr) == nullptr)
			{
				row.problem = track.targetComponent + " 없음";
			}
		}
		if (!binding.activeKeys.empty())
		{
			rows.push_back(TrackRow{ "Active (켜고 끄기)", binding.activeKeys.front().time, binding.activeKeys.back().time });
		}
		if (!binding.visibleKeys.empty())
		{
			rows.push_back(TrackRow{ "Visible (보이기)", binding.visibleKeys.front().time, binding.visibleKeys.back().time });
		}
		const AnimationComponent* animation = target != nullptr ? SequencePlayerComponent::FindAnimationTarget(*target) : nullptr;
		for (const SequenceAnimationSection& section : binding.animationSections)
		{
			// 경로 전체는 길어서 파일 안 하위 이름만 보여 준다. 노드 이름이 맞는지는 재생할 때 AnimationComponent가 경고한다.
			const std::optional<std::pair<std::string_view, std::string_view>> clipParts = Paths::SplitSubAssetPath(section.clip);
			const std::string clipLabel = clipParts.has_value() ? std::string(clipParts->second) : section.clip;
			TrackRow& row = rows.emplace_back(TrackRow{ "애니메이션 " + clipLabel, section.start, section.end });
			if (section.clipAsset == nullptr) { row.problem = "클립 없음"; }
			if (target == nullptr) { continue; }
			if (animation == nullptr) { row.problem = "AnimationComponent 없음"; }
		}
		for (const SequenceCameraCut& cut : cameraCuts)
		{
			if (cut.slot != binding.slot) { continue; }

			TrackRow& row = rows.emplace_back(TrackRow{ "카메라 컷", cut.start, cut.end });
			if (target != nullptr && target->GetComponent<CameraComponent>() == nullptr) { row.problem = "CameraComponent 없음"; }
		}
		return rows;
	}
}

void SequencePanel::Draw(EditorSelection& selection, bool& isOpen)
{
	didModifyWorld = false;
	if (!isOpen) { return; }

	// Begin이 false를 반환해도(접힘, 가려짐) End는 불러야 한다.
	if (ImGui::Begin(WindowName, &isOpen)) { DrawContents(selection); }
	ImGui::End();
}

void SequencePanel::DrawContents(EditorSelection& selection)
{
	GameObject* selected = selection.GetSelectedGameObject();
	SequencePlayerComponent* player = (selected != nullptr && !selected->IsPendingDestroy()) ? selected->GetComponent<SequencePlayerComponent>() : nullptr;
	if (player == nullptr)
	{
		ImGui::TextDisabled("SequencePlayerComponent가 붙은 객체를 선택한다.");
		return;
	}

	const std::shared_ptr<const Sequence>& sequence = player->GetSequence();
	if (!IsAssetUsable(sequence))
	{
		if (sequence != nullptr) { ImGui::TextDisabled("Missing: %s", sequence->GetPath().c_str()); }
		else { ImGui::TextDisabled("Inspector의 Sequence 칸에서 시퀀스를 고른다."); }
		return;
	}

	const SequenceData& data = sequence->data;
	std::vector<TransformComponent*> bindings = player->GetBindings();
	// 생성 슬롯은 재생할 때 객체를 만들므로 연결 수와 따로 센다.
	int boundCount = 0;
	int spawnCount = 0;
	for (std::size_t slot = 0; slot < bindings.size() && slot < data.bindings.size(); ++slot)
	{
		if (!data.bindings[slot].spawn.empty()) { ++spawnCount; }
		else if (bindings[slot] != nullptr) { ++boundCount; }
	}
	ImGui::Text("%s   길이 %.2f초   연결 %d / %d, 생성 %d", sequence->GetName().c_str(), data.duration, boundCount, static_cast<int>(data.bindings.size()) - spawnCount, spawnCount);
	ImGui::SameLine();
	if (ImGui::Button("이름으로 연결") && BindSlotsByName(*player, selected->GetWorld()) > 0)
	{
		didModifyWorld = true;
		// 표는 아래에서 새 연결로 그린다.
		bindings = player->GetBindings();
	}
	ImGui::TextDisabled("Hierarchy의 객체를 \"연결 객체\" 칸에 끌어 놓으면 연결된다.");

	// 바뀐 칸은 표를 다 그린 뒤 한 번에 쓴다. 표를 그리는 동안 bindings를 바꾸지 않기 위해서다.
	std::optional<std::pair<std::size_t, TransformComponent*>> change;
	constexpr ImGuiTableFlags tableFlags = ImGuiTableFlags_RowBg | ImGuiTableFlags_BordersInnerV | ImGuiTableFlags_Resizable | ImGuiTableFlags_ScrollY;
	if (ImGui::BeginTable("SequenceSlots", 3, tableFlags))
	{
		ImGui::TableSetupScrollFreeze(0, 1);
		ImGui::TableSetupColumn("슬롯 / 트랙", ImGuiTableColumnFlags_WidthStretch, 0.45f);
		ImGui::TableSetupColumn("연결 객체", ImGuiTableColumnFlags_WidthStretch, 0.35f);
		ImGui::TableSetupColumn("시간", ImGuiTableColumnFlags_WidthStretch, 0.2f);
		ImGui::TableHeadersRow();

		for (std::size_t slot = 0; slot < bindings.size() && slot < data.bindings.size(); ++slot)
		{
			const SequenceBinding& binding = data.bindings[slot];
			const bool isSpawnSlot = !binding.spawn.empty();
			// 생성 슬롯의 연결 칸은 재생기가 쓰지 않으므로 보지 않는다. 만든 객체는 Play 월드에만 있어 트랙 문제도 미리 보지 않는다.
			TransformComponent* target = isSpawnSlot ? nullptr : bindings[slot];
			GameObject* targetObject = target != nullptr ? target->GetGameObject() : nullptr;
			const std::vector<TrackRow> rows = MakeTrackRows(binding, data.cameraCuts, targetObject);

			std::vector<std::string> problems;
			float slotStart = data.duration;
			float slotEnd = 0.0f;
			for (const TrackRow& row : rows)
			{
				if (!row.problem.empty()) { problems.push_back(row.problem); }
				slotStart = std::min(slotStart, row.start);
				slotEnd = std::max(slotEnd, row.end);
			}

			ImGui::PushID(static_cast<int>(slot));
			ImGui::TableNextRow();

			// 상태 아이콘: 비어 있음, 연결됨, 연결됐지만 문제 있음(마우스를 올리면 목록). 그 옆에 슬롯 이름을 접을 수 있게 둔다.
			ImGui::TableSetColumnIndex(0);
			if (isSpawnSlot) { ImGui::TextColored(BoundColor, "%s", BoundIcon); }
			else if (targetObject == nullptr) { ImGui::TextDisabled("%s", EmptyIcon); }
			else if (problems.empty()) { ImGui::TextColored(BoundColor, "%s", BoundIcon); }
			else
			{
				ImGui::TextColored(ProblemColor, "%s", ProblemIcon);
				if (ImGui::IsItemHovered()) { ImGui::SetTooltip("%s", JoinTexts(problems, "\n").c_str()); }
			}
			ImGui::SameLine();
			const bool isOpen = ImGui::TreeNodeEx("Slot", ImGuiTreeNodeFlags_SpanAvailWidth, "%s", binding.slot.c_str());

			// 생성 슬롯은 파일 이름(마우스를 올리면 전체 경로)을 보여 주고 연결을 받지 않는다.
			// 그 밖에는 객체 이름(없으면 None)에 Hierarchy 객체를 놓으면 연결한다. 여러 개를 끌면 첫 객체만 쓴다.
			ImGui::TableSetColumnIndex(1);
			if (isSpawnSlot)
			{
				const std::size_t nameStart = binding.spawn.find_last_of('/');
				ImGui::TextDisabled("생성: %s", binding.spawn.c_str() + (nameStart == std::string::npos ? 0 : nameStart + 1));
				if (ImGui::IsItemHovered()) { ImGui::SetTooltip("재생할 때 만들고 멈출 때 지운다.\n%s", binding.spawn.c_str()); }
			}
			else
			{
				ImGui::TextDisabled("%s", targetObject != nullptr ? targetObject->GetName().c_str() : "None");
			}
			if (!isSpawnSlot && ImGui::BeginDragDropTarget())
			{
				if (const ImGuiPayload* payload = ImGui::AcceptDragDropPayload(GameObjectDragPayloadType))
				{
					const std::vector<ObjectID> ids = ReadDraggedObjectIDs(*payload);
					GameObject* dropped = ids.empty() ? nullptr : selected->GetWorld().FindGameObject(ids.front());
					if (dropped != nullptr) { change = std::make_pair(slot, dropped->GetComponent<TransformComponent>()); }
				}
				ImGui::EndDragDropTarget();
			}
			if (target != nullptr)
			{
				ImGui::SameLine();
				if (ImGui::SmallButton("X")) { change = std::make_pair(slot, nullptr); }
			}

			ImGui::TableSetColumnIndex(2);
			if (!rows.empty()) { ImGui::TextUnformatted(FormatTimeRange(slotStart, slotEnd).c_str()); }

			// 펼치면 트랙마다 이름, 문제(있으면 빨간 글자), 키가 있는 시간 범위를 한 줄씩 보여 준다.
			if (isOpen)
			{
				for (std::size_t index = 0; index < rows.size(); ++index)
				{
					const TrackRow& row = rows[index];
					ImGui::TableNextRow();
					ImGui::TableSetColumnIndex(0);
					constexpr ImGuiTreeNodeFlags leafFlags = ImGuiTreeNodeFlags_Leaf | ImGuiTreeNodeFlags_NoTreePushOnOpen | ImGuiTreeNodeFlags_SpanAvailWidth;
					ImGui::TreeNodeEx(reinterpret_cast<void*>(static_cast<std::intptr_t>(index)), leafFlags, "%s", row.label.c_str());
					ImGui::TableSetColumnIndex(1);
					if (!row.problem.empty()) { ImGui::TextColored(ErrorTextColor, "%s", row.problem.c_str()); }
					ImGui::TableSetColumnIndex(2);
					ImGui::TextUnformatted(FormatTimeRange(row.start, row.end).c_str());
				}
				ImGui::TreePop();
			}
			ImGui::PopID();
		}
		ImGui::EndTable();
	}

	if (change.has_value())
	{
		bindings[change->first] = change->second;
		if (player->SetBindings(std::move(bindings))) { didModifyWorld = true; }
	}
}

int SequencePanel::BindSlotsByName(SequencePlayerComponent& player, World& world)
{
	// 이름별 객체 수와 그 이름의 객체를 센다. 삭제 예정 객체는 뺀다.
	std::unordered_map<std::string_view, std::pair<int, GameObject*>> objectsByName;
	for (const std::unique_ptr<GameObject>& gameObject : world.GetGameObjects())
	{
		if (gameObject->IsPendingDestroy()) { continue; }
		std::pair<int, GameObject*>& entry = objectsByName[gameObject->GetName()];
		++entry.first;
		entry.second = gameObject.get();
	}

	const SequenceData& data = player.GetSequence()->data;
	std::vector<TransformComponent*> bindings = player.GetBindings();
	int bound = 0;
	std::vector<std::string> ambiguous;
	for (std::size_t slot = 0; slot < bindings.size() && slot < data.bindings.size(); ++slot)
	{
		if (bindings[slot] != nullptr || !data.bindings[slot].spawn.empty()) { continue; }
		const auto found = objectsByName.find(data.bindings[slot].slot);
		if (found == objectsByName.end()) { continue; }
		if (found->second.first > 1)
		{
			ambiguous.push_back(data.bindings[slot].slot);
			continue;
		}
		bindings[slot] = found->second.second->GetComponent<TransformComponent>();
		++bound;
	}

	if (!ambiguous.empty()) { Log::Write(LogLevel::Warning, "SequencePanel", "이름이 같은 객체가 여러 개라 건너뛴 슬롯: " + JoinTexts(ambiguous, ", ")); }
	if (bound > 0 && !player.SetBindings(std::move(bindings))) { return 0; }
	return bound;
}
