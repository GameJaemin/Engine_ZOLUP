#include "Animation/SequenceFile.h"

#include "Animation/Sequence.h"
#include "Core/Log.h"
#include "Scene/SnapshotJson.h"

#include "rapidjson/document.h"

#include <algorithm>
#include <array>
#include <cmath>
#include <cstddef>
#include <format>
#include <initializer_list>
#include <string>
#include <string_view>
#include <unordered_set>
#include <utility>
#include <vector>

namespace
{
	/** 파일 하나를 읽는 동안 쓰는 검사 함수들이다. 실패하면 파일 경로와 위치(예: bindings[2].transform.times)를 로그로 남긴다. */
	class SequenceFileReader
	{
	public:
		explicit SequenceFileReader(std::string newPathText)
			: pathText(std::move(newPathText))
		{
		}

	public:
		/** 실패 이유를 남기고 false를 반환한다. */
		bool Fail(std::string_view where, std::string_view reason) const
		{
			Log::Write(LogLevel::Error, "Sequence", std::format("{}: {}: {}", pathText, where, reason));
			return false;
		}

		/** object가 객체이고, 반복된 항목과 allowed에 없는 항목이 없고, required가 모두 있으면 true다. */
		bool CheckMembers(const rapidjson::Value& object, std::string_view where, std::initializer_list<std::string_view> allowed, std::initializer_list<std::string_view> required) const
		{
			if (!object.IsObject()) { return Fail(where, "must be an object"); }

			// 사람이 고칠 수도 있는 파일이라 오타를 조용히 넘기지 않도록 모르는 항목과 반복은 실패로 둔다.
			std::unordered_set<std::string_view> seenNames;
			for (const auto& member : object.GetObject())
			{
				const std::string_view name(member.name.GetString(), member.name.GetStringLength());
				if (!seenNames.insert(name).second) { return Fail(where, std::format("'{}' appears more than once", name)); }
				if (std::ranges::find(allowed, name) == allowed.end()) { return Fail(where, std::format("unknown member '{}'", name)); }
			}
			for (const std::string_view name : required)
			{
				if (!seenNames.contains(name)) { return Fail(where, std::format("'{}' is missing", name)); }
			}
			return true;
		}

		/** 유한한 수를 읽는다. */
		bool ReadNumber(const rapidjson::Value& value, std::string_view where, float& outNumber) const
		{
			if (!value.IsNumber()) { return Fail(where, "must be a number"); }
			const float number = static_cast<float>(value.GetDouble());
			if (!std::isfinite(number)) { return Fail(where, "must be a finite number"); }
			outNumber = number;
			return true;
		}

		/** 비어 있지 않은 문자열을 읽는다. */
		bool ReadText(const rapidjson::Value& value, std::string_view where, std::string& outText) const
		{
			if (!value.IsString() || value.GetStringLength() == 0) { return Fail(where, "must be a non-empty string"); }
			outText.assign(value.GetString(), value.GetStringLength());
			return true;
		}

		/** "Step" 또는 "Linear"를 읽는다. */
		bool ReadInterpolation(const rapidjson::Value& value, std::string_view where, KeyInterpolation& outInterpolation) const
		{
			std::string text;
			if (!ReadText(value, where, text)) { return false; }
			if (text == "Step")
			{
				outInterpolation = KeyInterpolation::Step;
				return true;
			}
			if (text == "Linear")
			{
				outInterpolation = KeyInterpolation::Linear;
				return true;
			}
			return Fail(where, "must be \"Step\" or \"Linear\"");
		}

		/** 수 Count개짜리 배열을 읽는다. */
		template <std::size_t Count>
		bool ReadNumberArray(const rapidjson::Value& value, std::string_view where, std::array<float, Count>& outNumbers) const
		{
			if (!value.IsArray() || value.Size() != Count) { return Fail(where, std::format("must be an array of {} numbers", Count)); }
			std::array<float, Count> numbers{};
			for (rapidjson::SizeType index = 0; index < value.Size(); ++index)
			{
				if (!ReadNumber(value[index], std::format("{}[{}]", where, index), numbers[index])) { return false; }
			}
			outNumbers = numbers;
			return true;
		}

		/** 원소가 하나 이상인 배열인지 본다. */
		bool CheckNonEmptyArray(const rapidjson::Value& value, std::string_view where) const
		{
			if (!value.IsArray() || value.Empty()) { return Fail(where, "must be a non-empty array"); }
			return true;
		}

		/** "Absolute" 또는 "Relative"를 읽는다. */
		bool ReadTransformBlend(const rapidjson::Value& value, std::string_view where, SequenceTransformBlend& outBlend) const
		{
			std::string text;
			if (!ReadText(value, where, text)) { return false; }
			if (text == "Absolute")
			{
				outBlend = SequenceTransformBlend::Absolute;
				return true;
			}
			if (text == "Relative")
			{
				outBlend = SequenceTransformBlend::Relative;
				return true;
			}
			return Fail(where, "must be \"Absolute\" or \"Relative\"");
		}

		/** 선택 항목 blend와 interpolation, times, positions, rotations, scales를 읽는다. 회전은 단위 길이로 맞춘다. */
		bool ReadTransformTrack(const rapidjson::Value& object, std::string_view where, TransformCurve& outCurve, SequenceTransformBlend& outBlend) const
		{
			if (!CheckMembers(object, where, { "blend", "interpolation", "times", "positions", "rotations", "scales" }, { "interpolation", "times", "positions", "rotations", "scales" })) { return false; }

			SequenceTransformBlend blend = SequenceTransformBlend::Absolute;
			if (object.HasMember("blend") && !ReadTransformBlend(object["blend"], std::format("{}.blend", where), blend)) { return false; }

			TransformCurve curve;
			if (!ReadInterpolation(object["interpolation"], std::format("{}.interpolation", where), curve.interpolation)) { return false; }

			const rapidjson::Value& times = object["times"];
			if (!CheckNonEmptyArray(times, std::format("{}.times", where))) { return false; }
			const rapidjson::SizeType keyCount = times.Size();
			for (const char* name : { "positions", "rotations", "scales" })
			{
				const rapidjson::Value& list = object[name];
				if (!list.IsArray() || list.Size() != keyCount) { return Fail(std::format("{}.{}", where, name), "must be an array with as many entries as times"); }
			}

			curve.times.resize(keyCount);
			curve.values.resize(keyCount);
			for (rapidjson::SizeType key = 0; key < keyCount; ++key)
			{
				std::array<float, 3> position{};
				std::array<float, 3> scale{};
				std::array<float, 4> rotation{};
				if (!ReadNumber(times[key], std::format("{}.times[{}]", where, key), curve.times[key])) { return false; }
				if (!ReadNumberArray(object["positions"][key], std::format("{}.positions[{}]", where, key), position)) { return false; }
				if (!ReadNumberArray(object["scales"][key], std::format("{}.scales[{}]", where, key), scale)) { return false; }
				if (!ReadNumberArray(object["rotations"][key], std::format("{}.rotations[{}]", where, key), rotation)) { return false; }

				// 변환기 반올림 등으로 길이가 1에서 조금 벗어날 수 있어 맞춰 준다. 길이 0이면 방향이 없어 실패다.
				const float length = std::sqrt(rotation[0] * rotation[0] + rotation[1] * rotation[1] + rotation[2] * rotation[2] + rotation[3] * rotation[3]);
				if (!(length > 1.0e-6f) || !std::isfinite(length)) { return Fail(std::format("{}.rotations[{}]", where, key), "must not have zero length"); }

				Transform& value = curve.values[key];
				value.position = { position[0], position[1], position[2] };
				value.scale = { scale[0], scale[1], scale[2] };
				value.rotation = { rotation[0] / length, rotation[1] / length, rotation[2] / length, rotation[3] / length };
			}

			if (!curve.IsValid()) { return Fail(std::format("{}.times", where), "times must increase strictly"); }
			outCurve = std::move(curve);
			outBlend = blend;
			return true;
		}

		/** component, field, interpolation, keys([[시각, 값], ...])를 읽는다. */
		bool ReadFloatTrack(const rapidjson::Value& object, std::string_view where, SequenceFloatTrack& outTrack) const
		{
			if (!CheckMembers(object, where, { "component", "field", "interpolation", "keys" }, { "component", "field", "interpolation", "keys" })) { return false; }

			SequenceFloatTrack track;
			if (!ReadText(object["component"], std::format("{}.component", where), track.targetComponent)) { return false; }
			if (!ReadText(object["field"], std::format("{}.field", where), track.targetField)) { return false; }
			if (!ReadInterpolation(object["interpolation"], std::format("{}.interpolation", where), track.curve.interpolation)) { return false; }

			const rapidjson::Value& keys = object["keys"];
			if (!CheckNonEmptyArray(keys, std::format("{}.keys", where))) { return false; }
			track.curve.keys.resize(keys.Size());
			for (rapidjson::SizeType key = 0; key < keys.Size(); ++key)
			{
				std::array<float, 2> pair{};
				if (!ReadNumberArray(keys[key], std::format("{}.keys[{}]", where, key), pair)) { return false; }
				track.curve.keys[key] = { pair[0], pair[1] };
			}

			if (!track.curve.IsValid()) { return Fail(std::format("{}.keys", where), "key times must increase strictly"); }
			outTrack = std::move(track);
			return true;
		}

		/** [[시각, true 또는 false], ...]를 읽는다. 시각은 엄격히 커져야 한다. */
		bool ReadBoolKeys(const rapidjson::Value& list, std::string_view where, std::vector<SequenceBoolKey>& outKeys) const
		{
			if (!CheckNonEmptyArray(list, where)) { return false; }

			std::vector<SequenceBoolKey> keys(list.Size());
			for (rapidjson::SizeType index = 0; index < list.Size(); ++index)
			{
				const std::string keyWhere = std::format("{}[{}]", where, index);
				const rapidjson::Value& pair = list[index];
				if (!pair.IsArray() || pair.Size() != 2 || !pair[1].IsBool()) { return Fail(keyWhere, "must be [time, true or false]"); }
				if (!ReadNumber(pair[0], keyWhere, keys[index].time)) { return false; }
				keys[index].value = pair[1].GetBool();
				if (index > 0 && !(keys[index].time > keys[index - 1].time)) { return Fail(keyWhere, "times must increase strictly"); }
			}

			outKeys = std::move(keys);
			return true;
		}

		/** start, end, clip과 선택 항목 clipStartOffset, clipEndOffset, playRate, looping, reverse를 읽는다. */
		bool ReadAnimationSection(const rapidjson::Value& object, std::string_view where, SequenceAnimationSection& outSection) const
		{
			if (!CheckMembers(object, where, { "start", "end", "clip", "clipStartOffset", "clipEndOffset", "playRate", "looping", "reverse" }, { "start", "end", "clip" })) { return false; }

			SequenceAnimationSection section;
			if (!ReadNumber(object["start"], std::format("{}.start", where), section.start)) { return false; }
			if (!ReadNumber(object["end"], std::format("{}.end", where), section.end)) { return false; }
			if (!ReadText(object["clip"], std::format("{}.clip", where), section.clip)) { return false; }
			if (object.HasMember("clipStartOffset") && !ReadNumber(object["clipStartOffset"], std::format("{}.clipStartOffset", where), section.clipStartOffset)) { return false; }
			if (object.HasMember("clipEndOffset") && !ReadNumber(object["clipEndOffset"], std::format("{}.clipEndOffset", where), section.clipEndOffset)) { return false; }
			if (object.HasMember("playRate") && !ReadNumber(object["playRate"], std::format("{}.playRate", where), section.playRate)) { return false; }
			if (object.HasMember("looping"))
			{
				if (!object["looping"].IsBool()) { return Fail(std::format("{}.looping", where), "must be true or false"); }
				section.looping = object["looping"].GetBool();
			}
			if (object.HasMember("reverse"))
			{
				if (!object["reverse"].IsBool()) { return Fail(std::format("{}.reverse", where), "must be true or false"); }
				section.reverse = object["reverse"].GetBool();
			}

			if (!(section.start < section.end)) { return Fail(where, "start must be less than end"); }
			if (section.clipStartOffset < 0.0f || section.clipEndOffset < 0.0f) { return Fail(where, "clip offsets must not be negative"); }
			if (!(section.playRate > 0.0f)) { return Fail(where, "playRate must be greater than 0"); }
			outSection = std::move(section);
			return true;
		}

		/** slot과 선택 항목 spawn, transform, floats, active, visible, animation을 읽는다. */
		bool ReadBinding(const rapidjson::Value& object, std::string_view where, SequenceBinding& outBinding) const
		{
			if (!CheckMembers(object, where, { "slot", "spawn", "transform", "floats", "active", "visible", "animation" }, { "slot" })) { return false; }

			SequenceBinding binding;
			if (!ReadText(object["slot"], std::format("{}.slot", where), binding.slot)) { return false; }
			// 경로가 실제로 있는지는 재생할 때 확인한다.
			if (object.HasMember("spawn") && !ReadText(object["spawn"], std::format("{}.spawn", where), binding.spawn)) { return false; }

			if (object.HasMember("transform"))
			{
				TransformCurve curve;
				if (!ReadTransformTrack(object["transform"], std::format("{}.transform", where), curve, binding.transformBlend)) { return false; }
				binding.transform = std::move(curve);
			}

			if (object.HasMember("floats"))
			{
				const std::string floatsWhere = std::format("{}.floats", where);
				const rapidjson::Value& floats = object["floats"];
				if (!CheckNonEmptyArray(floats, floatsWhere)) { return false; }
				binding.floats.resize(floats.Size());
				for (rapidjson::SizeType index = 0; index < floats.Size(); ++index)
				{
					const std::string trackWhere = std::format("{}[{}]", floatsWhere, index);
					SequenceFloatTrack& track = binding.floats[index];
					if (!ReadFloatTrack(floats[index], trackWhere, track)) { return false; }

					// 같은 필드를 두 트랙이 바꾸면 뒤 트랙이 앞 트랙을 덮어써 앞 트랙이 소용없다.
					for (rapidjson::SizeType previous = 0; previous < index; ++previous)
					{
						const SequenceFloatTrack& other = binding.floats[previous];
						if (other.targetComponent == track.targetComponent && other.targetField == track.targetField) { return Fail(trackWhere, std::format("'{}.{}' is already animated by another track", track.targetComponent, track.targetField)); }
					}
				}
			}

			if (object.HasMember("active") && !ReadBoolKeys(object["active"], std::format("{}.active", where), binding.activeKeys)) { return false; }
			if (object.HasMember("visible") && !ReadBoolKeys(object["visible"], std::format("{}.visible", where), binding.visibleKeys)) { return false; }

			if (object.HasMember("animation"))
			{
				const std::string animationWhere = std::format("{}.animation", where);
				const rapidjson::Value& sections = object["animation"];
				if (!CheckNonEmptyArray(sections, animationWhere)) { return false; }
				binding.animationSections.resize(sections.Size());
				for (rapidjson::SizeType index = 0; index < sections.Size(); ++index)
				{
					const std::string sectionWhere = std::format("{}[{}]", animationWhere, index);
					if (!ReadAnimationSection(sections[index], sectionWhere, binding.animationSections[index])) { return false; }
					if (index > 0 && binding.animationSections[index].start < binding.animationSections[index - 1].end) { return Fail(sectionWhere, "sections must be in start order and must not overlap"); }
				}
			}

			outBinding = std::move(binding);
			return true;
		}

		/** start, end, slot을 읽는다. 슬롯이 bindings에 있는지는 부르는 쪽이 본다. */
		bool ReadCameraCut(const rapidjson::Value& object, std::string_view where, SequenceCameraCut& outCut) const
		{
			if (!CheckMembers(object, where, { "start", "end", "slot" }, { "start", "end", "slot" })) { return false; }

			SequenceCameraCut cut;
			if (!ReadNumber(object["start"], std::format("{}.start", where), cut.start)) { return false; }
			if (!ReadNumber(object["end"], std::format("{}.end", where), cut.end)) { return false; }
			if (!ReadText(object["slot"], std::format("{}.slot", where), cut.slot)) { return false; }
			if (!(cut.start < cut.end)) { return Fail(where, "start must be less than end"); }
			outCut = std::move(cut);
			return true;
		}

	private:
		std::string pathText;
	};
}

bool ReadSequenceFile(const std::filesystem::path& absolutePath, SequenceData& outData)
{
	// 파일 읽기, 인코딩, JSON 문법 실패는 ReadJsonFile이 이유를 남긴다.
	rapidjson::Document document;
	if (!ReadJsonFile(absolutePath, document, "Sequence")) { return false; }

	const SequenceFileReader reader(PathToText(absolutePath));
	if (!reader.CheckMembers(document, "root", { "duration", "bindings", "cameraCuts" }, { "duration", "bindings" })) { return false; }

	SequenceData data;
	if (!reader.ReadNumber(document["duration"], "duration", data.duration)) { return false; }
	if (!(data.duration > 0.0f)) { return reader.Fail("duration", "must be greater than 0"); }

	const rapidjson::Value& bindings = document["bindings"];
	if (!reader.CheckNonEmptyArray(bindings, "bindings")) { return false; }
	data.bindings.resize(bindings.Size());
	std::unordered_set<std::string> slots;
	for (rapidjson::SizeType index = 0; index < bindings.Size(); ++index)
	{
		const std::string bindingWhere = std::format("bindings[{}]", index);
		if (!reader.ReadBinding(bindings[index], bindingWhere, data.bindings[index])) { return false; }
		if (!slots.insert(data.bindings[index].slot).second) { return reader.Fail(bindingWhere, std::format("slot '{}' appears more than once", data.bindings[index].slot)); }
	}

	if (document.HasMember("cameraCuts"))
	{
		const rapidjson::Value& cuts = document["cameraCuts"];
		if (!reader.CheckNonEmptyArray(cuts, "cameraCuts")) { return false; }
		data.cameraCuts.resize(cuts.Size());
		for (rapidjson::SizeType index = 0; index < cuts.Size(); ++index)
		{
			const std::string cutWhere = std::format("cameraCuts[{}]", index);
			const SequenceCameraCut& cut = data.cameraCuts[index];
			if (!reader.ReadCameraCut(cuts[index], cutWhere, data.cameraCuts[index])) { return false; }
			if (!slots.contains(cut.slot)) { return reader.Fail(cutWhere, std::format("slot '{}' is not in bindings", cut.slot)); }
			if (index > 0 && cut.start < data.cameraCuts[index - 1].end) { return reader.Fail(cutWhere, "cuts must be in start order and must not overlap"); }
		}
	}

	outData = std::move(data);
	return true;
}
