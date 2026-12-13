#include "UI/WidgetTreeFile.h"

#include "AssetManager.h"
#include "Core/Log.h"
#include "Reflection/TypeRegistry.h"
#include "Scene/SnapshotJson.h"
#include "UI/PanelSlot.h"
#include "UI/Widget.h"
#include "UI/WidgetTree.h"

#include <algorithm>
#include <format>
#include <initializer_list>
#include <string>
#include <string_view>
#include <unordered_set>
#include <utility>
#include <vector>

namespace
{
	using FieldEntries = std::vector<std::pair<std::string, FieldValue>>;

	void LogFormatError(std::string_view context, std::string_view reason)
	{
		Log::Write(LogLevel::Error, "WidgetTree", std::format("{}: {}", context, reason));
	}

	rapidjson::Value MakeString(std::string_view text, rapidjson::Document::AllocatorType& allocator)
	{
		return rapidjson::Value(text.data(), static_cast<rapidjson::SizeType>(text.size()), allocator);
	}

	/** json이 객체이고 allowed에 없는 멤버가 없으면 true다. */
	bool HasOnlyMembers(const rapidjson::Value& json, std::initializer_list<std::string_view> allowed)
	{
		if (!json.IsObject()) { return false; }
		for (const auto& member : json.GetObject())
		{
			const std::string_view name(member.name.GetString(), member.name.GetStringLength());
			if (std::find(allowed.begin(), allowed.end(), name) == allowed.end()) { return false; }
		}
		return true;
	}

	/** json의 문자열 멤버 name을 out에 읽는다. 없거나 문자열이 아니면 false다. */
	bool ReadStringMember(const rapidjson::Value& json, const char* name, std::string& out)
	{
		const auto found = json.FindMember(name);
		if (found == json.MemberEnd() || !found->value.IsString()) { return false; }
		out.assign(found->value.GetString(), found->value.GetStringLength());
		return true;
	}

	/**
	 * json 객체의 필드를 type의 필드 견본으로 읽어 outFields에 담는다.
	 * 모르는 필드와 저장 제외 필드는 경고 후 건너뛰고, 같은 필드가 두 번 나오거나 값을 읽지 못하면 false다.
	 */
	template <typename Base>
	bool ReadFields(const rapidjson::Value& json, const TypeInfo<Base>& type, AssetManager& assets, std::string_view context, FieldEntries& outFields)
	{
		if (!json.IsObject())
		{
			LogFormatError(context, "fields must be an object");
			return false;
		}
		for (const auto& member : json.GetObject())
		{
			const std::string_view fieldName(member.name.GetString(), member.name.GetStringLength());
			const std::string fieldContext = std::format("{}.{}.{}", context, type.name, fieldName);
			const FieldInfo<Base>* field = TypeRegistry<Base>::FindField(type, fieldName);
			// 레벨 파일과 같이, 필드 이름 하나를 바꿔도 파일 전체가 열리지 않는 일을 막는다. 다시 저장하면 그 값은 사라진다.
			if (field == nullptr || field->isTransient)
			{
				Log::Write(LogLevel::Warning, "WidgetTree", std::format("{}: unknown or unsaved field is ignored", fieldContext));
				continue;
			}
			const bool isDuplicate = std::any_of(outFields.begin(), outFields.end(), [field](const auto& existing) { return existing.first == field->name; });
			if (isDuplicate)
			{
				LogFormatError(fieldContext, "field appears twice");
				return false;
			}

			std::optional<FieldValue> value = ReadFieldValue(member.value, field->valuePrototype, field->elementPrototype, assets, fieldContext);
			if (!value.has_value()) { return false; }
			outFields.emplace_back(field->name, std::move(*value));
		}
		return true;
	}

	/** json의 slot 객체(type, fields)를 outNode의 슬롯 타입과 필드로 읽는다. */
	bool ReadSlot(const rapidjson::Value& json, AssetManager& assets, std::string_view context, WidgetNodeData& outNode)
	{
		if (!HasOnlyMembers(json, { "type", "fields" }) || !ReadStringMember(json, "type", outNode.slotTypeName))
		{
			LogFormatError(context, "slot must be an object with type and optional fields");
			return false;
		}
		const TypeInfo<PanelSlot>* slotType = TypeRegistry<PanelSlot>::Get().FindByName(outNode.slotTypeName);
		if (slotType == nullptr)
		{
			LogFormatError(context, std::format("unknown slot type {}", outNode.slotTypeName));
			return false;
		}
		const auto fields = json.FindMember("fields");
		return fields == json.MemberEnd() || ReadFields(fields->value, *slotType, assets, context, outNode.slotFields);
	}

	/** 위젯 하나와 그 자손을 읽는다. 루트는 slot이 없어야 하고, 루트가 아니면 slot이 있어야 한다. usedNames는 이름 겹침 경고에 쓴다. */
	bool ReadNode(const rapidjson::Value& json, bool isRoot, AssetManager& assets, const std::string& context, std::unordered_set<std::string>& usedNames, WidgetNodeData& outNode)
	{
		if (!HasOnlyMembers(json, { "slot", "type", "name", "fields", "children" }) || !ReadStringMember(json, "type", outNode.typeName))
		{
			LogFormatError(context, "widget must be an object with type and optional slot, name, fields and children");
			return false;
		}
		const TypeInfo<Widget>* type = TypeRegistry<Widget>::Get().FindByName(outNode.typeName);
		if (type == nullptr || !type->create)
		{
			LogFormatError(context, std::format("unknown or abstract widget type {}", outNode.typeName));
			return false;
		}

		const auto name = json.FindMember("name");
		if (name != json.MemberEnd())
		{
			if (!name->value.IsString())
			{
				LogFormatError(context, "name must be a string");
				return false;
			}
			outNode.name.assign(name->value.GetString(), name->value.GetStringLength());
			// 유일성은 에디터가 지킨다. 겹치면 FindWidget이 앞의 위젯을 찾으므로 실패로 보지 않는다.
			if (!outNode.name.empty())
			{
				const bool firstUseOfName = usedNames.insert(outNode.name).second;
				if (!firstUseOfName)
				{
					Log::Write(LogLevel::Warning, "WidgetTree", std::format("{}: widget name '{}' is used more than once", context, outNode.name));
				}
			}
		}

		const auto slot = json.FindMember("slot");
		if (isRoot != (slot == json.MemberEnd()))
		{
			LogFormatError(context, isRoot ? "root widget must not have a slot" : "child widget must have a slot");
			return false;
		}
		if (!isRoot && !ReadSlot(slot->value, assets, context + ".slot", outNode)) { return false; }

		const auto fields = json.FindMember("fields");
		if (fields != json.MemberEnd() && !ReadFields(fields->value, *type, assets, context, outNode.fields)) { return false; }

		const auto children = json.FindMember("children");
		if (children == json.MemberEnd()) { return true; }
		if (!children->value.IsArray())
		{
			LogFormatError(context, "children must be an array");
			return false;
		}
		for (const rapidjson::Value& childJson : children->value.GetArray())
		{
			WidgetNodeData child;
			if (!ReadNode(childJson, false, assets, std::format("{}.children[{}]", context, outNode.children.size()), usedNames, child)) { return false; }
			outNode.children.push_back(std::move(child));
		}
		return true;
	}

	/** fields를 JSON 객체로 쓴다. 에셋 참조를 저장할 수 없으면 false다. */
	bool WriteFields(const FieldEntries& fields, std::string_view typeName, AssetManager& assets, rapidjson::Document::AllocatorType& allocator, std::string_view context, rapidjson::Value& outJson)
	{
		outJson.SetObject();
		for (const auto& [fieldName, value] : fields)
		{
			rapidjson::Value valueJson;
			if (!WriteFieldValue(value, assets, allocator, valueJson, std::format("{}.{}.{}", context, typeName, fieldName))) { return false; }
			outJson.AddMember(MakeString(fieldName, allocator), valueJson, allocator);
		}
		return true;
	}

	/** 위젯 하나와 그 자손을 slot, type, name, fields, children 순서로 쓴다. 이름과 자식은 있을 때만 쓴다. */
	bool WriteNode(const WidgetNodeData& node, bool isRoot, AssetManager& assets, rapidjson::Document::AllocatorType& allocator, const std::string& context, rapidjson::Value& outJson)
	{
		outJson.SetObject();
		if (!isRoot)
		{
			rapidjson::Value slot(rapidjson::kObjectType);
			rapidjson::Value slotFields;
			if (!WriteFields(node.slotFields, node.slotTypeName, assets, allocator, context + ".slot", slotFields)) { return false; }
			slot.AddMember("type", MakeString(node.slotTypeName, allocator), allocator);
			slot.AddMember("fields", slotFields, allocator);
			outJson.AddMember("slot", slot, allocator);
		}

		outJson.AddMember("type", MakeString(node.typeName, allocator), allocator);
		if (!node.name.empty()) { outJson.AddMember("name", MakeString(node.name, allocator), allocator); }

		rapidjson::Value fields;
		if (!WriteFields(node.fields, node.typeName, assets, allocator, context, fields)) { return false; }
		outJson.AddMember("fields", fields, allocator);

		if (node.children.empty()) { return true; }
		rapidjson::Value children(rapidjson::kArrayType);
		for (std::size_t index = 0; index < node.children.size(); ++index)
		{
			rapidjson::Value child;
			if (!WriteNode(node.children[index], false, assets, allocator, std::format("{}.children[{}]", context, index), child)) { return false; }
			children.PushBack(child, allocator);
		}
		outJson.AddMember("children", children, allocator);
		return true;
	}
}

bool ReadWidgetTreeFile(const std::filesystem::path& absolutePath, AssetManager& assets, WidgetNodeData& outRoot)
{
	const std::string context = PathToText(absolutePath);
	rapidjson::Document document;
	if (!ReadJsonFile(absolutePath, document, context)) { return false; }

	if (!HasOnlyMembers(document, { "root" }) || !document.HasMember("root"))
	{
		LogFormatError(context, "file must be an object with only root");
		return false;
	}

	std::unordered_set<std::string> usedNames;
	WidgetNodeData root;
	if (!ReadNode(document["root"], true, assets, context + ": root", usedNames, root)) { return false; }
	outRoot = std::move(root);
	return true;
}

bool WriteWidgetTreeFile(const std::filesystem::path& absolutePath, const WidgetNodeData& root, AssetManager& assets)
{
	const std::string context = PathToText(absolutePath);
	rapidjson::Document document(rapidjson::kObjectType);
	rapidjson::Value rootJson;
	if (!WriteNode(root, true, assets, document.GetAllocator(), context + ": root", rootJson)) { return false; }
	document.AddMember("root", rootJson, document.GetAllocator());
	return WriteJsonFile(absolutePath, document, context);
}
