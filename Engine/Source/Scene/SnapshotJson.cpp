#include "SnapshotJson.h"

#include "AssetManager.h"
#include "Core/FileHelper.h"
#include "Core/Log.h"
#include "Core/Math/EulerAngles.h"
#include "Core/Math/Quaternion.h"
#include "Core/Math/Transform.h"
#include "Core/Math/Vector2.h"
#include "Core/Math/Vector3.h"
#include "ObjectID.h"
#include "SavedAssetReference.h"

#include "rapidjson/error/en.h"
#include "rapidjson/prettywriter.h"
#include "rapidjson/stringbuffer.h"

#include <algorithm>
#include <array>
#include <cassert>
#include <charconv>
#include <cmath>
#include <cstddef>
#include <filesystem>
#include <format>
#include <initializer_list>
#include <limits>
#include <string>
#include <string_view>
#include <typeindex>
#include <unordered_set>
#include <utility>
#include <variant>

namespace
{
	// 텍스처 참조의 "format" 값은 색 공간을 뜻한다. 색 공간을 따로 두기 전에 저장한 파일을 그대로 읽고,
	// 저장해도 파일이 바뀌지 않도록 예전 형식 이름을 그대로 쓴다. 실제 저장 형식(RGBA8, BC7)과는 관계없다.
	const char* ToTextureColorSpaceName(TextureColorSpace colorSpace)
	{
		return colorSpace == TextureColorSpace::SRGB ? "RGBA8SRGB" : "RGBA8UNorm";
	}

	/** 저장하는 색 공간 이름이면 색 공간을, 아니면 nullopt를 반환한다. */
	std::optional<TextureColorSpace> FindTextureColorSpace(std::string_view name)
	{
		if (name == "RGBA8UNorm") { return TextureColorSpace::Linear; }
		if (name == "RGBA8SRGB") { return TextureColorSpace::SRGB; }
		return std::nullopt;
	}

	/** text를 문서 할당기에 복사한 JSON 문자열을 만든다. */
	rapidjson::Value MakeString(std::string_view text, rapidjson::Document::AllocatorType& allocator)
	{
		return rapidjson::Value(text.data(), static_cast<rapidjson::SizeType>(text.size()), allocator);
	}

	rapidjson::Value MakeFloatArray(std::initializer_list<float> values, rapidjson::Document::AllocatorType& allocator)
	{
		rapidjson::Value array(rapidjson::kArrayType);
		for (const float value : values)
		{
			array.PushBack(ToJsonNumber(value), allocator);
		}
		return array;
	}

	/** Transform을 {"position", "rotation", "scale"} 객체로 만든다. 회전은 쿼터니언 x, y, z, w 순서다. */
	rapidjson::Value MakeTransformJson(const Transform& transform, rapidjson::Document::AllocatorType& allocator)
	{
		rapidjson::Value json(rapidjson::kObjectType);
		json.AddMember("position", MakeFloatArray({ transform.position.x, transform.position.y, transform.position.z }, allocator), allocator);
		json.AddMember("rotation", MakeFloatArray({ transform.rotation.x, transform.rotation.y, transform.rotation.z, transform.rotation.w }, allocator), allocator);
		json.AddMember("scale", MakeFloatArray({ transform.scale.x, transform.scale.y, transform.scale.z }, allocator), allocator);
		return json;
	}

	/** 목록이 아닌 값 하나를 쓴다. Variant는 FieldValue나 FieldScalar다. 에셋 참조를 저장할 수 없으면 false다. */
	template <typename Variant>
	bool WriteScalar(const Variant& value, AssetManager& assets, rapidjson::Document::AllocatorType& allocator, rapidjson::Value& out, std::string_view context)
	{
		if (const bool* v = std::get_if<bool>(&value))
		{
			out.SetBool(*v);
			return true;
		}
		if (const int* v = std::get_if<int>(&value))
		{
			out.SetInt(*v);
			return true;
		}
		if (const float* v = std::get_if<float>(&value))
		{
			out.SetDouble(ToJsonNumber(*v));
			return true;
		}
		if (const Vector2* v = std::get_if<Vector2>(&value))
		{
			out = MakeFloatArray({ v->x, v->y }, allocator);
			return true;
		}
		if (const Vector3* v = std::get_if<Vector3>(&value))
		{
			out = MakeFloatArray({ v->x, v->y, v->z }, allocator);
			return true;
		}
		if (const EulerAngles* v = std::get_if<EulerAngles>(&value))
		{
			out = MakeFloatArray({ v->pitch, v->yaw, v->roll }, allocator);
			return true;
		}
		if (const Quaternion* v = std::get_if<Quaternion>(&value))
		{
			out = MakeFloatArray({ v->x, v->y, v->z, v->w }, allocator);
			return true;
		}
		if (const Transform* v = std::get_if<Transform>(&value))
		{
			out = MakeTransformJson(*v, allocator);
			return true;
		}
		if (const Margin* v = std::get_if<Margin>(&value))
		{
			out = MakeFloatArray({ v->left, v->top, v->right, v->bottom }, allocator);
			return true;
		}
		if (const std::string* v = std::get_if<std::string>(&value))
		{
			out = MakeString(*v, allocator);
			return true;
		}
		if (const ComponentReference* v = std::get_if<ComponentReference>(&value))
		{
			// 컴포넌트 타입은 읽을 때 견본이 알려 주므로 대상 객체 ID만 적는다.
			if (v->objectID.IsValid())
			{
				out = MakeString(v->objectID.ToString(), allocator);
			}
			else
			{
				out.SetNull();
			}
			return true;
		}

		// 남은 종류는 에셋 참조다. 경로로 같은 에셋을 다시 얻을 수 있을 때만 성공한다.
		const std::optional<SavedAssetReference> saved = SaveAssetReference(std::get<AssetReference>(value), assets, context);
		if (!saved.has_value()) { return false; }
		if (saved->path.empty())
		{
			out.SetNull();
			return true;
		}
		out.SetObject();
		out.AddMember("path", MakeString(saved->path, allocator), allocator);
		// format은 텍스처만 쓴다.
		if (saved->textureColorSpace.has_value())
		{
			out.AddMember("format", rapidjson::StringRef(ToTextureColorSpaceName(*saved->textureColorSpace)), allocator);
		}
		return true;
	}

	/** 유한하고 float 범위 안의 수면 out에 담는다. */
	bool ReadFloat(const rapidjson::Value& json, float& out)
	{
		if (!json.IsNumber()) { return false; }
		const double value = json.GetDouble();
		if (!std::isfinite(value) || std::abs(value) > static_cast<double>(std::numeric_limits<float>::max())) { return false; }
		out = static_cast<float>(value);
		return true;
	}

	/** 수 Count개의 배열이면 out에 담는다. */
	template <std::size_t Count>
	bool ReadFloatArray(const rapidjson::Value& json, std::array<float, Count>& out)
	{
		if (!json.IsArray() || json.Size() != Count) { return false; }
		for (rapidjson::SizeType i = 0; i < Count; ++i)
		{
			if (!ReadFloat(json[i], out[i])) { return false; }
		}
		return true;
	}

	/** object의 name 멤버를 Count개의 수 배열로 읽는다. 멤버가 없거나 모양이 다르면 false다. */
	template <std::size_t Count>
	bool ReadFloatArrayMember(const rapidjson::Value& object, const char* name, std::array<float, Count>& out)
	{
		const auto member = object.FindMember(name);
		return member != object.MemberEnd() && ReadFloatArray(member->value, out);
	}

	/** {"position", "rotation", "scale"} 세 항목만 가진 객체를 Transform으로 읽는다. 모양이 다르면 nullopt다. */
	std::optional<Transform> ReadTransformJson(const rapidjson::Value& json)
	{
		std::array<float, 3> position{};
		std::array<float, 4> rotation{};
		std::array<float, 3> scale{};
		if (!json.IsObject() || json.MemberCount() != 3) { return std::nullopt; }
		if (!ReadFloatArrayMember(json, "position", position) || !ReadFloatArrayMember(json, "rotation", rotation) || !ReadFloatArrayMember(json, "scale", scale)) { return std::nullopt; }
		Transform transform;
		transform.position = Vector3{ position[0], position[1], position[2] };
		transform.rotation = Quaternion{ rotation[0], rotation[1], rotation[2], rotation[3] };
		transform.scale = Vector3{ scale[0], scale[1], scale[2] };
		return transform;
	}

	/** 에셋 참조 객체를 읽는다. path는 필수이고 format은 선택이며, 그 밖의 항목이 있으면 실패한다. */
	std::optional<AssetReference> ReadAssetReference(const rapidjson::Value& json, std::type_index assetType, AssetManager& assets, std::string_view context)
	{
		if (json.IsNull()) { return AssetReference(assetType); }
		if (!json.IsObject()) { return std::nullopt; }

		SavedAssetReference saved;
		saved.type = std::string(GetSavedAssetTypeName(assetType));
		bool hasPath = false;
		for (const auto& member : json.GetObject())
		{
			const std::string_view key(member.name.GetString(), member.name.GetStringLength());
			if (!member.value.IsString()) { return std::nullopt; }
			const std::string_view text(member.value.GetString(), member.value.GetStringLength());
			if (key == "path")
			{
				saved.path = text;
				hasPath = true;
			}
			else if (key == "format")
			{
				const std::optional<TextureColorSpace> colorSpace = FindTextureColorSpace(text);
				if (!colorSpace.has_value()) { return std::nullopt; }
				saved.textureColorSpace = *colorSpace;
			}
			else
			{
				return std::nullopt;
			}
		}
		// 빈 경로는 null로 적으므로 객체 안의 path는 비어 있으면 안 된다.
		if (!hasPath || saved.path.empty()) { return std::nullopt; }
		return LoadAssetReference(saved, assets, context);
	}

	/** json을 prototype과 같은 종류의 값 하나로 읽는다. 종류가 맞지 않으면 nullopt다. 에셋을 얻지 못한 이유는 LoadAssetReference가 로그로 남긴다. */
	template <typename Variant>
	std::optional<Variant> ReadScalar(const rapidjson::Value& json, const Variant& prototype, AssetManager& assets, std::string_view context)
	{
		if (std::holds_alternative<bool>(prototype))
		{
			if (!json.IsBool()) { return std::nullopt; }
			return Variant(json.GetBool());
		}
		if (std::holds_alternative<int>(prototype))
		{
			if (!json.IsInt()) { return std::nullopt; }
			return Variant(json.GetInt());
		}
		if (std::holds_alternative<float>(prototype))
		{
			float value = 0.0f;
			if (!ReadFloat(json, value)) { return std::nullopt; }
			return Variant(value);
		}
		if (std::holds_alternative<Vector2>(prototype))
		{
			std::array<float, 2> a{};
			if (!ReadFloatArray(json, a)) { return std::nullopt; }
			return Variant(Vector2{ a[0], a[1] });
		}
		if (std::holds_alternative<Vector3>(prototype))
		{
			std::array<float, 3> a{};
			if (!ReadFloatArray(json, a)) { return std::nullopt; }
			return Variant(Vector3{ a[0], a[1], a[2] });
		}
		if (std::holds_alternative<EulerAngles>(prototype))
		{
			std::array<float, 3> a{};
			if (!ReadFloatArray(json, a)) { return std::nullopt; }
			return Variant(EulerAngles{ a[0], a[1], a[2] });
		}
		if (std::holds_alternative<Quaternion>(prototype))
		{
			std::array<float, 4> a{};
			if (!ReadFloatArray(json, a)) { return std::nullopt; }
			return Variant(Quaternion{ a[0], a[1], a[2], a[3] });
		}
		if (std::holds_alternative<Transform>(prototype))
		{
			std::optional<Transform> transform = ReadTransformJson(json);
			if (!transform.has_value()) { return std::nullopt; }
			return Variant(*transform);
		}
		if (std::holds_alternative<Margin>(prototype))
		{
			std::array<float, 4> a{};
			if (!ReadFloatArray(json, a)) { return std::nullopt; }
			return Variant(Margin{ a[0], a[1], a[2], a[3] });
		}
		if (std::holds_alternative<std::string>(prototype))
		{
			if (!json.IsString()) { return std::nullopt; }
			return Variant(std::string(json.GetString(), json.GetStringLength()));
		}
		if (const ComponentReference* reference = std::get_if<ComponentReference>(&prototype))
		{
			// 가리키는 컴포넌트 타입은 견본에서 가져온다.
			if (json.IsNull()) { return Variant(ComponentReference{ ObjectID{}, reference->componentType }); }
			if (!json.IsString()) { return std::nullopt; }
			const std::optional<ObjectID> objectID = ObjectID::Parse(std::string_view(json.GetString(), json.GetStringLength()));
			if (!objectID.has_value()) { return std::nullopt; }
			return Variant(ComponentReference{ *objectID, reference->componentType });
		}

		// 남은 종류는 에셋 참조다. 에셋 타입은 견본에서 가져온다.
		std::optional<AssetReference> asset = ReadAssetReference(json, std::get<AssetReference>(prototype).GetType(), assets, context);
		if (!asset.has_value()) { return std::nullopt; }
		return Variant(std::move(*asset));
	}

	void LogReadFailure(std::string_view context)
	{
		Log::Write(LogLevel::Error, "Snapshot", std::format("{}: value does not match the field type", context));
	}

	void LogFormatError(std::string_view context, std::string_view reason)
	{
		Log::Write(LogLevel::Error, "Snapshot", std::format("{}: {}", context, reason));
	}

	/** \n 줄바꿈을 \r\n으로 바꾼다. 저장소의 .editorconfig가 CRLF를 정한다. */
	std::string ToCrlf(std::string_view text)
	{
		std::string result;
		result.reserve(text.size() + text.size() / 16);
		for (const char character : text)
		{
			if (character == '\n')
			{
				result += '\r';
			}
			result += character;
		}
		return result;
	}

	/** object가 JSON 객체이고 names에 있는 이름의 항목만 가지면 true다. 파일 구조의 오타를 조용히 넘기지 않으려고 쓴다. */
	bool HasOnlyMembers(const rapidjson::Value& object, std::initializer_list<std::string_view> names)
	{
		if (!object.IsObject()) { return false; }
		for (const auto& member : object.GetObject())
		{
			const std::string_view key(member.name.GetString(), member.name.GetStringLength());
			if (std::find(names.begin(), names.end(), key) == names.end()) { return false; }
		}
		return true;
	}

	/** json이 유효한 ObjectID 문자열이면 out에 담는다. */
	bool ReadObjectID(const rapidjson::Value& json, ObjectID& out)
	{
		if (!json.IsString()) { return false; }
		const std::optional<ObjectID> objectID = ObjectID::Parse(std::string_view(json.GetString(), json.GetStringLength()));
		if (!objectID.has_value()) { return false; }
		out = *objectID;
		return true;
	}

	/** object의 name 항목이 문자열이면 out에 담는다. 항목이 없으면 false다. */
	bool ReadStringMember(const rapidjson::Value& object, const char* name, std::string& out)
	{
		const auto member = object.FindMember(name);
		if (member == object.MemberEnd() || !member->value.IsString()) { return false; }
		out.assign(member->value.GetString(), member->value.GetStringLength());
		return true;
	}

	/**
	 * json의 type과 fields를 읽어 outComponent에 담는다. 다른 키가 있는지는 호출자가 먼저 확인한다.
	 * 실패하면 이유를 로그로 남기고 false를 반환한다.
	 */
	bool ReadComponentTypeAndFields(const rapidjson::Value& json, AssetManager& assets, std::string_view context, ComponentSnapshot& outComponent)
	{
		std::string typeName;
		if (!ReadStringMember(json, "type", typeName))
		{
			LogFormatError(context, "component type must be a string");
			return false;
		}
		// 모르는 컴포넌트 타입은 실패한다. 건너뛰면 다시 저장할 때 객체의 일부가 조용히 사라진다.
		const TypeInfo<Component>* typeInfo = TypeRegistry<Component>::Get().FindByName(typeName);
		if (typeInfo == nullptr)
		{
			LogFormatError(context, std::format("unknown component type {}", typeName));
			return false;
		}
		// 새로 만든 컴포넌트의 값에서 시작해 파일 값을 덮는다. 파일에 없는 속성도 담겨 찍은 스냅샷(CaptureWorld)과 같은 모양이 된다.
		// 복원도 새로 만든 컴포넌트에 값을 덮으므로 없는 속성이 받는 값은 같다. 채우지 않으면 원본 Prefab과 비교할 때 그 속성이 빠진다.
		std::optional<ComponentSnapshot> defaults = MakeDefaultComponentSnapshot(*typeInfo, context);
		if (!defaults.has_value()) { return false; }
		outComponent = std::move(*defaults);

		const auto fields = json.FindMember("fields");
		if (fields == json.MemberEnd() || !fields->value.IsObject())
		{
			LogFormatError(context, std::format("{} fields must be an object", typeName));
			return false;
		}
		std::unordered_set<const FieldInfo<Component>*> readFields;
		for (const auto& member : fields->value.GetObject())
		{
			const std::string_view fieldName(member.name.GetString(), member.name.GetStringLength());
			const std::string fieldContext = std::format("{}.{}.{}", context, typeName, fieldName);
			const FieldInfo<Component>* field = TypeRegistry<Component>::FindField(*typeInfo, fieldName);
			// 모르는 속성은 경고 후 건너뛴다. 속성 이름 하나를 바꿔도 모든 파일이 열리지 않는 일을 막는다. 다시 저장하면 그 값은 사라진다.
			// 저장 제외 속성은 같은 상태가 저장되는 다른 속성에 담기므로 같은 방식으로 건너뛴다.
			if (field == nullptr || field->isTransient)
			{
				Log::Write(LogLevel::Warning, "Snapshot", std::format("{}: unknown or unsaved field is ignored", fieldContext));
				continue;
			}
			// JSON 문법은 같은 이름을 막지 않는다. 어느 값이 맞는지 알 수 없어 실패한다.
			if (!readFields.insert(field).second)
			{
				LogFormatError(fieldContext, "field appears twice");
				return false;
			}

			std::optional<FieldValue> value = ReadFieldValue(member.value, field->valuePrototype, field->elementPrototype, assets, fieldContext);
			if (!value.has_value()) { return false; }
			// 기본값은 편집 전용이 아닌 모든 속성을 담으므로 자리가 항상 있다.
			const auto slot = std::find_if(outComponent.fields.begin(), outComponent.fields.end(), [field](const std::pair<std::string, FieldValue>& entry) { return entry.first == field->name; });
			assert(slot != outComponent.fields.end() && "기본값 스냅샷에 저장 속성이 빠졌다.");
			slot->second = std::move(*value);
		}
		return true;
	}

	/** 컴포넌트 항목 하나를 읽어 outComponent에 담는다. 실패하면 이유를 로그로 남기고 false를 반환한다. */
	bool ReadComponent(const rapidjson::Value& json, AssetManager& assets, std::string_view context, ComponentSnapshot& outComponent)
	{
		if (!HasOnlyMembers(json, { "type", "fields" }))
		{
			LogFormatError(context, "component must be an object with only type and fields");
			return false;
		}
		return ReadComponentTypeAndFields(json, assets, context, outComponent);
	}

	/**
	 * 인스턴스 항목의 overrides 배열을 읽는다. 모르는 컴포넌트 타입이나 속성, 저장 제외 속성은 경고 후 그 항목만 건너뛴다.
	 * 건너뛰어도 원본 값이 남을 뿐이고, 다음 저장 때 비교로 다시 만들어지기 때문이다. 모양이 틀리거나 값을 읽지 못하면 실패한다.
	 */
	bool ReadPrefabOverrides(const rapidjson::Value& json, AssetManager& assets, std::string_view context, std::vector<PrefabOverrideSnapshot>& outOverrides)
	{
		if (!json.IsArray())
		{
			LogFormatError(context, "overrides must be an array");
			return false;
		}
		for (const rapidjson::Value& entryJson : json.GetArray())
		{
			const std::string entryContext = std::format("{}.overrides[{}]", context, outOverrides.size());
			if (!HasOnlyMembers(entryJson, { "target", "targetName", "component", "field", "value" }))
			{
				LogFormatError(entryContext, "override must be an object with only target, targetName, component, field and value");
				return false;
			}

			PrefabOverrideSnapshot entry;
			const auto target = entryJson.FindMember("target");
			if (target == entryJson.MemberEnd() || !ReadObjectID(target->value, entry.targetObjectID))
			{
				LogFormatError(entryContext, "target must be a valid ObjectID string");
				return false;
			}
			if (!ReadStringMember(entryJson, "targetName", entry.targetName) || !ReadStringMember(entryJson, "component", entry.componentType) || !ReadStringMember(entryJson, "field", entry.fieldName))
			{
				LogFormatError(entryContext, "targetName, component and field must be strings");
				return false;
			}
			const auto value = entryJson.FindMember("value");
			if (value == entryJson.MemberEnd())
			{
				LogFormatError(entryContext, "value is required");
				return false;
			}

			// 값의 종류는 등록부의 속성 견본으로 정한다. 코드에서 이름이 바뀌어 찾지 못하면 이 항목만 건너뛴다.
			const std::string fieldContext = std::format("{} {}.{}", entryContext, entry.componentType, entry.fieldName);
			const TypeInfo<Component>* typeInfo = TypeRegistry<Component>::Get().FindByName(entry.componentType);
			const FieldInfo<Component>* field = typeInfo != nullptr ? TypeRegistry<Component>::FindField(*typeInfo, entry.fieldName) : nullptr;
			if (field == nullptr || field->isTransient)
			{
				Log::Write(LogLevel::Warning, "Snapshot", std::format("{}: unknown or unsaved field override is ignored", fieldContext));
				continue;
			}
			std::optional<FieldValue> fieldValue = ReadFieldValue(value->value, field->valuePrototype, field->elementPrototype, assets, fieldContext);
			if (!fieldValue.has_value()) { return false; }
			entry.value = std::move(*fieldValue);
			outOverrides.push_back(std::move(entry));
		}
		return true;
	}

	/**
	 * 인스턴스 항목의 objectOverrides 배열을 읽는다. 항목은 target, targetName과 name, active 중 하나 이상만 가진 객체여야 하며, 모양이 틀리면 실패한다.
	 */
	bool ReadPrefabObjectOverrides(const rapidjson::Value& json, std::string_view context, std::vector<PrefabObjectOverrideSnapshot>& outObjectOverrides)
	{
		if (!json.IsArray())
		{
			LogFormatError(context, "objectOverrides must be an array");
			return false;
		}
		for (const rapidjson::Value& entryJson : json.GetArray())
		{
			const std::string entryContext = std::format("{}.objectOverrides[{}]", context, outObjectOverrides.size());
			if (!HasOnlyMembers(entryJson, { "target", "targetName", "name", "active" }))
			{
				LogFormatError(entryContext, "object override must be an object with only target, targetName, name and active");
				return false;
			}

			PrefabObjectOverrideSnapshot entry;
			const auto target = entryJson.FindMember("target");
			if (target == entryJson.MemberEnd() || !ReadObjectID(target->value, entry.targetObjectID))
			{
				LogFormatError(entryContext, "target must be a valid ObjectID string");
				return false;
			}
			if (!ReadStringMember(entryJson, "targetName", entry.targetName))
			{
				LogFormatError(entryContext, "targetName must be a string");
				return false;
			}
			if (entryJson.HasMember("name"))
			{
				std::string name;
				if (!ReadStringMember(entryJson, "name", name))
				{
					LogFormatError(entryContext, "name must be a string");
					return false;
				}
				entry.name = std::move(name);
			}
			const auto active = entryJson.FindMember("active");
			if (active != entryJson.MemberEnd())
			{
				if (!active->value.IsBool())
				{
					LogFormatError(entryContext, "active must be a bool");
					return false;
				}
				entry.isActive = active->value.GetBool();
			}
			// 바뀐 값이 하나도 없는 항목은 쓰지 않으므로, 있으면 손상된 파일로 본다.
			if (!entry.name.has_value() && !entry.isActive.has_value())
			{
				LogFormatError(entryContext, "object override must have name or active");
				return false;
			}
			outObjectOverrides.push_back(std::move(entry));
		}
		return true;
	}

	/** 인스턴스 항목의 removedObjects 배열을 읽는다. 항목은 target과 targetName만 가진 객체여야 하며, 모양이 틀리면 실패한다. */
	bool ReadPrefabRemovedObjects(const rapidjson::Value& json, std::string_view context, std::vector<PrefabRemovedObjectSnapshot>& outRemovedObjects)
	{
		if (!json.IsArray())
		{
			LogFormatError(context, "removedObjects must be an array");
			return false;
		}
		for (const rapidjson::Value& entryJson : json.GetArray())
		{
			const std::string entryContext = std::format("{}.removedObjects[{}]", context, outRemovedObjects.size());
			if (!HasOnlyMembers(entryJson, { "target", "targetName" }))
			{
				LogFormatError(entryContext, "removed object must be an object with only target and targetName");
				return false;
			}

			PrefabRemovedObjectSnapshot entry;
			const auto target = entryJson.FindMember("target");
			if (target == entryJson.MemberEnd() || !ReadObjectID(target->value, entry.targetObjectID))
			{
				LogFormatError(entryContext, "target must be a valid ObjectID string");
				return false;
			}
			if (!ReadStringMember(entryJson, "targetName", entry.targetName))
			{
				LogFormatError(entryContext, "targetName must be a string");
				return false;
			}
			outRemovedObjects.push_back(std::move(entry));
		}
		return true;
	}

	/**
	 * 인스턴스 항목의 removedComponents 배열을 읽는다. 항목은 target, targetName, type만 가진 객체여야 하며, 모양이 틀리면 실패한다.
	 * 타입 이름은 등록부에서 확인하지 않는다. 원본에 그 타입이 없으면 펼칠 때 경고 후 건너뛴다.
	 */
	bool ReadPrefabRemovedComponents(const rapidjson::Value& json, std::string_view context, std::vector<PrefabRemovedComponentSnapshot>& outRemovedComponents)
	{
		if (!json.IsArray())
		{
			LogFormatError(context, "removedComponents must be an array");
			return false;
		}
		for (const rapidjson::Value& entryJson : json.GetArray())
		{
			const std::string entryContext = std::format("{}.removedComponents[{}]", context, outRemovedComponents.size());
			if (!HasOnlyMembers(entryJson, { "target", "targetName", "type" }))
			{
				LogFormatError(entryContext, "removed component must be an object with only target, targetName and type");
				return false;
			}

			PrefabRemovedComponentSnapshot entry;
			const auto target = entryJson.FindMember("target");
			if (target == entryJson.MemberEnd() || !ReadObjectID(target->value, entry.targetObjectID))
			{
				LogFormatError(entryContext, "target must be a valid ObjectID string");
				return false;
			}
			if (!ReadStringMember(entryJson, "targetName", entry.targetName) || !ReadStringMember(entryJson, "type", entry.componentType))
			{
				LogFormatError(entryContext, "targetName and type must be strings");
				return false;
			}
			outRemovedComponents.push_back(std::move(entry));
		}
		return true;
	}

	/** 인스턴스 항목의 addedObjects 배열을 읽는다. 항목은 target, targetName, children만 가진 객체여야 하며, 모양이 틀리면 실패한다. */
	bool ReadPrefabAddedObjects(const rapidjson::Value& json, std::string_view context, std::vector<PrefabAddedObjectsSnapshot>& outAddedObjects)
	{
		if (!json.IsArray())
		{
			LogFormatError(context, "addedObjects must be an array");
			return false;
		}
		for (const rapidjson::Value& entryJson : json.GetArray())
		{
			const std::string entryContext = std::format("{}.addedObjects[{}]", context, outAddedObjects.size());
			if (!HasOnlyMembers(entryJson, { "target", "targetName", "children" }))
			{
				LogFormatError(entryContext, "added objects must be an object with only target, targetName and children");
				return false;
			}

			PrefabAddedObjectsSnapshot entry;
			const auto target = entryJson.FindMember("target");
			if (target == entryJson.MemberEnd() || !ReadObjectID(target->value, entry.targetObjectID))
			{
				LogFormatError(entryContext, "target must be a valid ObjectID string");
				return false;
			}
			if (!ReadStringMember(entryJson, "targetName", entry.targetName))
			{
				LogFormatError(entryContext, "targetName must be a string");
				return false;
			}
			const auto children = entryJson.FindMember("children");
			if (children == entryJson.MemberEnd() || !children->value.IsArray() || children->value.Empty())
			{
				LogFormatError(entryContext, "children must be a non-empty array");
				return false;
			}
			for (const rapidjson::Value& childJson : children->value.GetArray())
			{
				ObjectID childObjectID;
				if (!ReadObjectID(childJson, childObjectID))
				{
					LogFormatError(entryContext, "children must contain valid ObjectID strings");
					return false;
				}
				entry.childObjectIDs.push_back(childObjectID);
			}
			outAddedObjects.push_back(std::move(entry));
		}
		return true;
	}

	/**
	 * 인스턴스 항목의 addedComponents 배열을 읽는다. 항목은 일반 컴포넌트 항목(type, fields)에 target과 targetName을 더한 모양이다.
	 * 모르는 컴포넌트 타입은 일반 컴포넌트와 같이 실패한다. 건너뛰면 다시 저장할 때 그 컴포넌트가 조용히 사라지기 때문이다.
	 */
	bool ReadPrefabAddedComponents(const rapidjson::Value& json, AssetManager& assets, std::string_view context, std::vector<PrefabAddedComponentSnapshot>& outAddedComponents)
	{
		if (!json.IsArray())
		{
			LogFormatError(context, "addedComponents must be an array");
			return false;
		}
		for (const rapidjson::Value& entryJson : json.GetArray())
		{
			const std::string entryContext = std::format("{}.addedComponents[{}]", context, outAddedComponents.size());
			if (!HasOnlyMembers(entryJson, { "target", "targetName", "type", "fields" }))
			{
				LogFormatError(entryContext, "added component must be an object with only target, targetName, type and fields");
				return false;
			}

			PrefabAddedComponentSnapshot entry;
			const auto target = entryJson.FindMember("target");
			if (target == entryJson.MemberEnd() || !ReadObjectID(target->value, entry.targetObjectID))
			{
				LogFormatError(entryContext, "target must be a valid ObjectID string");
				return false;
			}
			if (!ReadStringMember(entryJson, "targetName", entry.targetName))
			{
				LogFormatError(entryContext, "targetName must be a string");
				return false;
			}
			if (!ReadComponentTypeAndFields(entryJson, assets, entryContext, entry.component)) { return false; }
			outAddedComponents.push_back(std::move(entry));
		}
		return true;
	}

	/**
	 * component의 type과 fields를 객체 JSON인 outJson에 더한다. context는 "파일: 객체 이름"처럼 실패 로그의 앞부분이다.
	 * 값을 쓰지 못하면 이유를 로그로 남기고 false를 반환한다.
	 */
	bool WriteComponentTypeAndFields(const ComponentSnapshot& component, AssetManager& assets, rapidjson::Document::AllocatorType& allocator, rapidjson::Value& outJson, std::string_view context)
	{
		rapidjson::Value fields(rapidjson::kObjectType);
		for (const auto& [fieldName, value] : component.fields)
		{
			rapidjson::Value valueJson;
			const std::string fieldContext = std::format("{}.{}.{}", context, component.typeName, fieldName);
			if (!WriteFieldValue(value, assets, allocator, valueJson, fieldContext)) { return false; }
			fields.AddMember(MakeString(fieldName, allocator), valueJson, allocator);
		}
		// 속성을 fields 안에 따로 두어, type이라는 이름의 속성이 생겨도 겹치지 않게 한다.
		outJson.AddMember("type", MakeString(component.typeName, allocator), allocator);
		outJson.AddMember("fields", fields, allocator);
		return true;
	}
}

bool WriteFieldValue(const FieldValue& value, AssetManager& assets, rapidjson::Document::AllocatorType& allocator, rapidjson::Value& outJson, std::string_view context)
{
	const FieldList* list = std::get_if<FieldList>(&value);
	if (list == nullptr) { return WriteScalar(value, assets, allocator, outJson, context); }

	outJson.SetArray();
	for (const FieldScalar& element : list->elements)
	{
		rapidjson::Value elementJson;
		if (!WriteScalar(element, assets, allocator, elementJson, context)) { return false; }
		outJson.PushBack(elementJson, allocator);
	}
	return true;
}

std::optional<FieldValue> ReadFieldValue(const rapidjson::Value& json, const FieldValue& valuePrototype, const std::optional<FieldScalar>& elementPrototype, AssetManager& assets, std::string_view context)
{
	if (!std::holds_alternative<FieldList>(valuePrototype))
	{
		std::optional<FieldValue> value = ReadScalar(json, valuePrototype, assets, context);
		if (!value.has_value())
		{
			LogReadFailure(context);
		}
		return value;
	}

	// 목록이면 원소마다 원소 견본으로 읽는다. 목록 속성은 등록할 때 원소 견본이 항상 채워진다.
	if (!json.IsArray() || !elementPrototype.has_value())
	{
		LogReadFailure(context);
		return std::nullopt;
	}
	FieldList list;
	list.elements.reserve(json.Size());
	for (const rapidjson::Value& elementJson : json.GetArray())
	{
		std::optional<FieldScalar> element = ReadScalar(elementJson, *elementPrototype, assets, context);
		if (!element.has_value())
		{
			LogReadFailure(context);
			return std::nullopt;
		}
		list.elements.push_back(std::move(*element));
	}
	return FieldValue(std::move(list));
}

bool WriteGameObjects(const std::vector<GameObjectSnapshot>& objects, AssetManager& assets, rapidjson::Document::AllocatorType& allocator, rapidjson::Value& outJson, std::string_view context)
{
	outJson.SetArray();
	for (const GameObjectSnapshot& object : objects)
	{
		rapidjson::Value objectJson(rapidjson::kObjectType);
		objectJson.AddMember("id", MakeString(object.objectID.ToString(), allocator), allocator);
		objectJson.AddMember("name", MakeString(object.name, allocator), allocator);
		// 폴더가 없으면 적지 않는다. 폴더를 쓰지 않는 파일은 이 기능 전과 같은 모양이다.
		if (!object.folderPath.empty())
		{
			objectJson.AddMember("folder", MakeString(object.folderPath, allocator), allocator);
		}
		// 꺼진 객체만 적는다. 켜진 객체는 이 기능 전과 같은 모양이다.
		if (!object.isActive)
		{
			objectJson.AddMember("active", false, allocator);
		}
		// 자식이 없으면 적지 않아 파일을 짧게 한다.
		if (!object.childObjectIDs.empty())
		{
			rapidjson::Value children(rapidjson::kArrayType);
			for (const ObjectID& child : object.childObjectIDs)
			{
				children.PushBack(MakeString(child.ToString(), allocator), allocator);
			}
			objectJson.AddMember("children", children, allocator);
		}

		if (object.prefabInstance.has_value())
		{
			// 인스턴스는 원본 경로와 배치, 그리고 원본과 다른 값의 목록만 적는다. 안쪽 객체는 원본 Prefab에서 가져온다.
			objectJson.AddMember("prefab", MakeString(object.prefabInstance->prefabPath, allocator), allocator);
			objectJson.AddMember("transform", MakeTransformJson(object.prefabInstance->transform, allocator), allocator);
			// 원본과 다른 값이 있을 때만 쓴다. Override가 없는 인스턴스는 지금 파일 모양 그대로다.
			if (!object.prefabInstance->overrides.empty())
			{
				rapidjson::Value overrides(rapidjson::kArrayType);
				for (const PrefabOverrideSnapshot& entry : object.prefabInstance->overrides)
				{
					rapidjson::Value entryJson(rapidjson::kObjectType);
					entryJson.AddMember("target", MakeString(entry.targetObjectID.ToString(), allocator), allocator);
					entryJson.AddMember("targetName", MakeString(entry.targetName, allocator), allocator);
					entryJson.AddMember("component", MakeString(entry.componentType, allocator), allocator);
					entryJson.AddMember("field", MakeString(entry.fieldName, allocator), allocator);
					rapidjson::Value valueJson;
					const std::string valueContext = std::format("{}: {} override {}.{}", context, object.name, entry.componentType, entry.fieldName);
					if (!WriteFieldValue(entry.value, assets, allocator, valueJson, valueContext)) { return false; }
					entryJson.AddMember("value", valueJson, allocator);
					overrides.PushBack(entryJson, allocator);
				}
				objectJson.AddMember("overrides", overrides, allocator);
			}
			// 안쪽 객체의 이름이나 활성 값이 원본과 다를 때만 쓴다. 항목 안에서도 바뀐 값만 적는다.
			if (!object.prefabInstance->objectOverrides.empty())
			{
				rapidjson::Value objectOverrides(rapidjson::kArrayType);
				for (const PrefabObjectOverrideSnapshot& entry : object.prefabInstance->objectOverrides)
				{
					rapidjson::Value entryJson(rapidjson::kObjectType);
					entryJson.AddMember("target", MakeString(entry.targetObjectID.ToString(), allocator), allocator);
					entryJson.AddMember("targetName", MakeString(entry.targetName, allocator), allocator);
					if (entry.name.has_value()) { entryJson.AddMember("name", MakeString(*entry.name, allocator), allocator); }
					if (entry.isActive.has_value()) { entryJson.AddMember("active", *entry.isActive, allocator); }
					objectOverrides.PushBack(entryJson, allocator);
				}
				objectJson.AddMember("objectOverrides", objectOverrides, allocator);
			}
			// 지운 원본 객체가 있을 때만 쓴다.
			if (!object.prefabInstance->removedObjects.empty())
			{
				rapidjson::Value removedObjects(rapidjson::kArrayType);
				for (const PrefabRemovedObjectSnapshot& entry : object.prefabInstance->removedObjects)
				{
					rapidjson::Value entryJson(rapidjson::kObjectType);
					entryJson.AddMember("target", MakeString(entry.targetObjectID.ToString(), allocator), allocator);
					entryJson.AddMember("targetName", MakeString(entry.targetName, allocator), allocator);
					removedObjects.PushBack(entryJson, allocator);
				}
				objectJson.AddMember("removedObjects", removedObjects, allocator);
			}
			// 남아 있는 원본 객체에서 뗀 원본 컴포넌트가 있을 때만 쓴다.
			if (!object.prefabInstance->removedComponents.empty())
			{
				rapidjson::Value removedComponents(rapidjson::kArrayType);
				for (const PrefabRemovedComponentSnapshot& entry : object.prefabInstance->removedComponents)
				{
					rapidjson::Value entryJson(rapidjson::kObjectType);
					entryJson.AddMember("target", MakeString(entry.targetObjectID.ToString(), allocator), allocator);
					entryJson.AddMember("targetName", MakeString(entry.targetName, allocator), allocator);
					entryJson.AddMember("type", MakeString(entry.componentType, allocator), allocator);
					removedComponents.PushBack(entryJson, allocator);
				}
				objectJson.AddMember("removedComponents", removedComponents, allocator);
			}
			// 원본에 없던 컴포넌트가 있을 때만 쓴다. 일반 컴포넌트 항목에 대상(target, targetName)을 더한 모양이다.
			if (!object.prefabInstance->addedComponents.empty())
			{
				rapidjson::Value addedComponents(rapidjson::kArrayType);
				for (const PrefabAddedComponentSnapshot& entry : object.prefabInstance->addedComponents)
				{
					rapidjson::Value entryJson(rapidjson::kObjectType);
					entryJson.AddMember("target", MakeString(entry.targetObjectID.ToString(), allocator), allocator);
					entryJson.AddMember("targetName", MakeString(entry.targetName, allocator), allocator);
					const std::string entryContext = std::format("{}: {} added component on {}", context, object.name, entry.targetName);
					if (!WriteComponentTypeAndFields(entry.component, assets, allocator, entryJson, entryContext)) { return false; }
					addedComponents.PushBack(entryJson, allocator);
				}
				objectJson.AddMember("addedComponents", addedComponents, allocator);
			}
			// 안쪽 객체 아래에 붙인 객체가 있을 때만 쓴다. 붙인 객체 자체는 목록에 일반 객체로 따로 쓰인다.
			if (!object.prefabInstance->addedObjects.empty())
			{
				rapidjson::Value addedObjects(rapidjson::kArrayType);
				for (const PrefabAddedObjectsSnapshot& entry : object.prefabInstance->addedObjects)
				{
					rapidjson::Value entryJson(rapidjson::kObjectType);
					entryJson.AddMember("target", MakeString(entry.targetObjectID.ToString(), allocator), allocator);
					entryJson.AddMember("targetName", MakeString(entry.targetName, allocator), allocator);
					rapidjson::Value children(rapidjson::kArrayType);
					for (const ObjectID& child : entry.childObjectIDs)
					{
						children.PushBack(MakeString(child.ToString(), allocator), allocator);
					}
					entryJson.AddMember("children", children, allocator);
					addedObjects.PushBack(entryJson, allocator);
				}
				objectJson.AddMember("addedObjects", addedObjects, allocator);
			}
			outJson.PushBack(objectJson, allocator);
			continue;
		}

		rapidjson::Value components(rapidjson::kArrayType);
		for (const ComponentSnapshot& component : object.components)
		{
			rapidjson::Value componentJson(rapidjson::kObjectType);
			if (!WriteComponentTypeAndFields(component, assets, allocator, componentJson, std::format("{}: {}", context, object.name))) { return false; }
			components.PushBack(componentJson, allocator);
		}
		objectJson.AddMember("components", components, allocator);
		outJson.PushBack(objectJson, allocator);
	}
	return true;
}

std::optional<std::vector<GameObjectSnapshot>> ReadGameObjects(const rapidjson::Value& json, AssetManager& assets, std::string_view context)
{
	if (!json.IsArray())
	{
		LogFormatError(context, "objects must be an array");
		return std::nullopt;
	}

	std::vector<GameObjectSnapshot> objects;
	objects.reserve(json.Size());
	// 지금까지 읽은 객체 ID다. ID 중복을 찾는 데 쓴다.
	std::unordered_set<ObjectID> objectIDs;
	for (const rapidjson::Value& objectJson : json.GetArray())
	{
		const std::string objectContext = std::format("{}: objects[{}]", context, objects.size());
		GameObjectSnapshot& object = objects.emplace_back();
		// prefab이 있으면 인스턴스 항목이다. 인스턴스는 id, name, folder, active, children, prefab, transform, overrides, objectOverrides, removedObjects, removedComponents, addedComponents, addedObjects만,
		// 일반 객체는 id, name, folder, active, children, components만 받는다. 오타를 조용히 넘기지 않으려고 그 밖의 항목은 실패한다.
		const bool isInstance = objectJson.IsObject() && objectJson.HasMember("prefab");
		const bool hasKnownMembers = isInstance ? HasOnlyMembers(objectJson, { "id", "name", "folder", "active", "children", "prefab", "transform", "overrides", "objectOverrides", "removedObjects", "removedComponents", "addedComponents", "addedObjects" }) : HasOnlyMembers(objectJson, { "id", "name", "folder", "active", "children", "components" });
		if (!hasKnownMembers)
		{
			LogFormatError(objectContext, isInstance ? "prefab instance must be an object with only id, name, folder, active, children, prefab, transform, overrides, objectOverrides, removedObjects, removedComponents, addedComponents and addedObjects" : "object must be an object with only id, name, folder, active, children and components");
			return std::nullopt;
		}
		const auto id = objectJson.FindMember("id");
		if (id == objectJson.MemberEnd() || !ReadObjectID(id->value, object.objectID))
		{
			LogFormatError(objectContext, "id must be a valid ObjectID string");
			return std::nullopt;
		}
		// 같은 ID가 두 번이면 실패한다. 놓을 때 ID를 새로 뽑으면 두 객체가 다른 ID를 받아 등록 검사에 걸리지 않고,
		// 그 ID를 가리키던 자식과 참조가 조용히 첫 객체에 연결되기 때문이다.
		if (!objectIDs.insert(object.objectID).second)
		{
			LogFormatError(objectContext, std::format("id {} appears twice", object.objectID.ToString()));
			return std::nullopt;
		}
		if (!ReadStringMember(objectJson, "name", object.name))
		{
			LogFormatError(objectContext, "name must be a string");
			return std::nullopt;
		}
		// folder는 생략할 수 있다. 생략하면 폴더가 없다.
		if (objectJson.HasMember("folder") && !ReadStringMember(objectJson, "folder", object.folderPath))
		{
			LogFormatError(objectContext, "folder must be a string");
			return std::nullopt;
		}
		// active는 생략할 수 있다. 생략하면 켜진 객체다.
		const auto active = objectJson.FindMember("active");
		if (active != objectJson.MemberEnd())
		{
			if (!active->value.IsBool())
			{
				LogFormatError(objectContext, "active must be a bool");
				return std::nullopt;
			}
			object.isActive = active->value.GetBool();
		}

		// children은 생략할 수 있다. 생략하면 자식이 없다.
		const auto children = objectJson.FindMember("children");
		if (children != objectJson.MemberEnd())
		{
			if (!children->value.IsArray())
			{
				LogFormatError(objectContext, "children must be an array");
				return std::nullopt;
			}
			for (const rapidjson::Value& childJson : children->value.GetArray())
			{
				ObjectID childObjectID;
				if (!ReadObjectID(childJson, childObjectID))
				{
					LogFormatError(objectContext, "children must contain valid ObjectID strings");
					return std::nullopt;
				}
				object.childObjectIDs.push_back(childObjectID);
			}
		}

		if (isInstance)
		{
			// prefab은 비어 있지 않은 경로, transform은 position, rotation, scale만 가진 객체여야 한다.
			PrefabInstanceSnapshot& instance = object.prefabInstance.emplace();
			if (!ReadStringMember(objectJson, "prefab", instance.prefabPath) || instance.prefabPath.empty())
			{
				LogFormatError(objectContext, "prefab must be a non-empty string");
				return std::nullopt;
			}
			const auto transform = objectJson.FindMember("transform");
			const std::optional<Transform> placement = transform != objectJson.MemberEnd() ? ReadTransformJson(transform->value) : std::nullopt;
			if (!placement.has_value())
			{
				LogFormatError(objectContext, "transform must be an object with position, rotation and scale");
				return std::nullopt;
			}
			instance.transform = *placement;
			// overrides는 생략할 수 있다. 생략하면 원본 그대로다.
			const auto overrides = objectJson.FindMember("overrides");
			if (overrides != objectJson.MemberEnd() && !ReadPrefabOverrides(overrides->value, assets, objectContext, instance.overrides)) { return std::nullopt; }
			// objectOverrides는 생략할 수 있다. 생략하면 안쪽 객체의 이름과 활성 값이 원본 그대로다.
			const auto objectOverrides = objectJson.FindMember("objectOverrides");
			if (objectOverrides != objectJson.MemberEnd() && !ReadPrefabObjectOverrides(objectOverrides->value, objectContext, instance.objectOverrides)) { return std::nullopt; }
			// removedObjects는 생략할 수 있다. 생략하면 원본 객체를 모두 만든다.
			const auto removedObjects = objectJson.FindMember("removedObjects");
			if (removedObjects != objectJson.MemberEnd() && !ReadPrefabRemovedObjects(removedObjects->value, objectContext, instance.removedObjects)) { return std::nullopt; }
			// removedComponents는 생략할 수 있다. 생략하면 원본 컴포넌트를 모두 둔다.
			const auto removedComponents = objectJson.FindMember("removedComponents");
			if (removedComponents != objectJson.MemberEnd() && !ReadPrefabRemovedComponents(removedComponents->value, objectContext, instance.removedComponents)) { return std::nullopt; }
			// addedComponents는 생략할 수 있다. 생략하면 원본 컴포넌트만 있다.
			const auto addedComponents = objectJson.FindMember("addedComponents");
			if (addedComponents != objectJson.MemberEnd() && !ReadPrefabAddedComponents(addedComponents->value, assets, objectContext, instance.addedComponents)) { return std::nullopt; }
			// addedObjects는 생략할 수 있다. 생략하면 안쪽 객체 아래에 붙인 객체가 없다.
			const auto addedObjects = objectJson.FindMember("addedObjects");
			if (addedObjects != objectJson.MemberEnd() && !ReadPrefabAddedObjects(addedObjects->value, objectContext, instance.addedObjects)) { return std::nullopt; }
			continue;
		}

		const auto components = objectJson.FindMember("components");
		if (components == objectJson.MemberEnd() || !components->value.IsArray())
		{
			LogFormatError(objectContext, "components must be an array");
			return std::nullopt;
		}
		const std::string componentContext = std::format("{} {}", objectContext, object.name);
		for (const rapidjson::Value& componentJson : components->value.GetArray())
		{
			ComponentSnapshot component;
			if (!ReadComponent(componentJson, assets, componentContext, component)) { return std::nullopt; }
			// 한 객체에 같은 타입 컴포넌트가 둘이면 실패한다. Capture와 같은 규칙이며, 복원은 이미 붙은 같은 타입에 쓰므로 두 컴포넌트가 조용히 합쳐진다.
			const bool isDuplicateType = std::any_of(object.components.begin(), object.components.end(), [&component](const ComponentSnapshot& existing) { return existing.typeName == component.typeName; });
			if (isDuplicateType)
			{
				LogFormatError(componentContext, std::format("component {} appears twice", component.typeName));
				return std::nullopt;
			}
			object.components.push_back(std::move(component));
		}
	}
	return objects;
}

std::string PathToText(const std::filesystem::path& path)
{
	const std::u8string text = path.generic_u8string();
	return std::string(text.begin(), text.end());
}

double ToJsonNumber(float value)
{
	// float를 되돌릴 수 있는 가장 짧은 10진수를 거쳐 바꾼다. 이 double을 다시 float로 바꾸면 원래 값과 같다.
	std::array<char, 32> text{};
	const std::to_chars_result written = std::to_chars(text.data(), text.data() + text.size(), value);
	double result = value;
	std::from_chars(text.data(), written.ptr, result);
	return result;
}

bool WriteJsonFile(const std::filesystem::path& path, const rapidjson::Document& document, std::string_view context)
{
	// 트리를 들여쓴 글자로 바꾼다. 기존 JSON 파일처럼 탭 하나로 들여쓴다.
	rapidjson::StringBuffer buffer;
	rapidjson::PrettyWriter<rapidjson::StringBuffer> writer(buffer);
	writer.SetIndent('\t', 1);
	// 배열 원소 사이의 줄바꿈만 없앤다. [0.0, 0.0, 0.0] 같은 수 배열이 한 줄이 되고, 배열 안 객체의 속성은 그대로 줄을 나눠 쓴다.
	writer.SetFormatOptions(rapidjson::kFormatSingleLineArray);
	document.Accept(writer);

	// PrettyWriter는 \n으로 줄을 바꾸므로 CRLF로 바꾸고, .editorconfig대로 끝에 줄바꿈을 하나 둔다.
	std::string text = ToCrlf(std::string_view(buffer.GetString(), buffer.GetSize()));
	text += "\r\n";
	if (!FileHelper::WriteAllText(path, text))
	{
		LogFormatError(context, "could not write the file");
		return false;
	}
	return true;
}

bool ReadJsonFile(const std::filesystem::path& path, rapidjson::Document& outDocument, std::string_view context)
{
	std::vector<std::byte> bytes;
	if (!FileHelper::ReadAllBytes(path, bytes))
	{
		LogFormatError(context, "could not read the file");
		return false;
	}

	// RapidJSON이 원시 NUL 바이트를 입력 끝으로 처리할 수 있어 빈 파일과 NUL이 든 파일을 먼저 거절한다.
	if (bytes.empty() || std::find(bytes.begin(), bytes.end(), std::byte{ 0 }) != bytes.end())
	{
		LogFormatError(context, "file is empty or contains a raw NUL byte");
		return false;
	}

	// UTF-8이 아닌 글자가 있으면 파싱을 실패시킨다.
	outDocument.Parse<rapidjson::kParseValidateEncodingFlag>(reinterpret_cast<const char*>(bytes.data()), bytes.size());
	if (outDocument.HasParseError())
	{
		LogFormatError(context, std::format("invalid JSON at byte {}: {}", outDocument.GetErrorOffset(), rapidjson::GetParseError_En(outDocument.GetParseError())));
		return false;
	}
	return true;
}
